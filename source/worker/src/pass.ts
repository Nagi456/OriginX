// One PC per Discord account (docs/superpowers/specs/2026-12-29-one-pc-pass-design.md).
// POST /launcher/pass: a PC proves its own key and gets a pass that works for 7 days on that PC only.
// GET /launcher/pass-key: the public key passes are signed with (built into the HUD and the DLL).
// What is kept per account (pcs/<Discord id>.json): a short hash of each PC's key and dates. No PC names, no hardware numbers.

import { b64url, fromB64url, hmac, hmacEqual } from "./crypto";
import { discordFetch, getMember } from "./discord";
import type { Env } from "./env";
import { hasRole } from "./capes";
import { channelAccess } from "./status";
import { readToken } from "./token";

const DAY = 86400;
export const PASS_SECONDS = 7 * DAY;
const MOVE_EVERY = 7 * DAY;
const MANY_MOVES = 3, MANY_WITHIN = 60 * DAY;
const CLOCK_SLACK = 300;
export const MAX_PCS = 5;

type Trust = "no" | "waiting" | "ok" | "refused";
interface Pc { id: string; since: number; seen: number; trust: Trust }
interface Account {
  limit: number;
  pcs: Pc[];
  moves: number[];
  blocked?: boolean;
}

const encoder = new TextEncoder();
const recordKey = (user: string) => `pcs/${user}.json`;
const USER = /^\d{1,20}$/, PC_ID = /^[A-Za-z0-9_-]{22}$/;

function answer(body: unknown, status = 200): Response {
  return Response.json(body, { status, headers: { "cache-control": "no-store" } });
}

async function readAccount(env: Env, user: string): Promise<{ account: Account; etag: string | null }> {
  const obj = await env.FILES.get(recordKey(user));
  if (!obj) return { account: { limit: 1, pcs: [], moves: [] }, etag: null };
  const a = JSON.parse(await obj.text()) as Account;   // damaged: throws, so it is never replaced by an empty one
  if (!Number.isInteger(a?.limit) || !Array.isArray(a.pcs) || !Array.isArray(a.moves) || typeof obj.etag !== "string") throw new Error("invalid PC record");
  return { account: a, etag: obj.etag };
}

// R2 checks the ETag, so of two PCs asking at the same moment only one is saved; the other sees the new record.
async function update<T>(env: Env, user: string, change: (account: Account) => T): Promise<T> {
  for (let attempt = 0; attempt < 10; attempt++) {
    const { account, etag } = await readAccount(env, user);
    const before = JSON.stringify(account);
    const result = change(account);
    const after = JSON.stringify(account);
    if (after === before) return result;
    const saved = await env.FILES.put(recordKey(user), encoder.encode(after).buffer as ArrayBuffer, {
      onlyIf: etag === null ? new Headers({ "If-None-Match": "*" }) : { etagMatches: etag },
    });
    if (saved !== null) return result;
  }
  throw new Error("PC records busy");
}

export async function pcIdOf(publicKey: string): Promise<string> {
  return b64url(new Uint8Array(await crypto.subtle.digest("SHA-256", encoder.encode(publicKey))).slice(0, 16));
}

const PKCS8 = [0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20];
// Made from SIGNING_KEY, so there is no further secret to keep. Changing SIGNING_KEY changes the key the clients know.
async function passKey(env: Env): Promise<CryptoKey> {
  const seed = fromB64url(await hmac(env.SIGNING_KEY, "originx-pass-key-v1"));
  return crypto.subtle.importKey("pkcs8", new Uint8Array([...PKCS8, ...seed]), { name: "Ed25519" }, true, ["sign"]);
}

export async function handlePassKey(env: Env): Promise<Response> {
  const jwk = (await crypto.subtle.exportKey("jwk", await passKey(env))) as { x?: string };
  return answer({ key: jwk.x });
}

interface PassClaims { sub: string; pc: string; ch: string[]; iat: number; exp: number }
export async function signPass(env: Env, claims: PassClaims): Promise<string> {
  const payload = b64url(encoder.encode(JSON.stringify(claims)));
  const sig = await crypto.subtle.sign("Ed25519", await passKey(env), encoder.encode("OriginX-pass-v1\n" + payload));
  return `p1.${payload}.${b64url(new Uint8Array(sig))}`;
}

// The channels a pass names; none when it is not ours, not this account's or too old.
export async function passChannels(env: Env, pass: string | null, user: string, now: number): Promise<string[]> {
  const [version, payload, sig, ...rest] = (pass ?? "").split(".");
  if (version !== "p1" || !payload || !sig || rest.length) return [];
  try {
    const again = await crypto.subtle.sign("Ed25519", await passKey(env), encoder.encode("OriginX-pass-v1\n" + payload));   // Ed25519 signs the same way every time
    if (!(await hmacEqual(env.SIGNING_KEY, b64url(new Uint8Array(again)), await hmac(env.SIGNING_KEY, sig)))) return [];
    const claims = JSON.parse(new TextDecoder().decode(fromB64url(payload))) as PassClaims;
    return claims.sub === user && claims.exp > now / 1000 && Array.isArray(claims.ch) ? claims.ch : [];
  } catch {
    return [];
  }
}

async function signedByPc(pc: string, text: string, sig: string): Promise<boolean> {
  try {
    const raw = fromB64url(pc), signature = fromB64url(sig);
    if (raw.length !== 32 || signature.length !== 64) return false;
    const key = await crypto.subtle.importKey("raw", raw as Uint8Array<ArrayBuffer>, { name: "Ed25519" }, false, ["verify"]);
    return await crypto.subtle.verify("Ed25519", key, signature as Uint8Array<ArrayBuffer>, encoder.encode(text));
  } catch {
    return false;
  }
}

async function post(env: Env, body: Record<string, unknown>): Promise<boolean> {
  if (!env.APPROVAL_CHANNEL_ID) {
    console.error("pass: APPROVAL_CHANNEL_ID is not set; nobody can be asked");
    return false;
  }
  try {
    const res = await discordFetch(env, `/channels/${env.APPROVAL_CHANNEL_ID}/messages`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ allowed_mentions: { parse: [] }, ...body }),
    });
    if (!res.ok) console.error("pass: the approval message was refused", res.status);
    return res.ok;
  } catch {
    console.error("pass: the approval message could not be sent");
    return false;
  }
}

function question(user: string, id: string): Record<string, unknown> {
  return {
    content: `<@${user}> さんの新しい PC で、先行版・テスト版を使えるようにしますか？`,
    components: [{ type: 1, components: [
      { type: 2, style: 3, label: "OK", custom_id: `pc:ok:${user}:${id}` },
      { type: 2, style: 4, label: "だめ", custom_id: `pc:no:${user}:${id}` },
    ] }],
  };
}

const lastMove = (a: Account) => a.moves[a.moves.length - 1] ?? 0;
const moveAt = (a: Account) => (a.moves.length ? lastMove(a) + MOVE_EVERY : 0);

// More PCs are the author's to give (/pc limit), after a ticket in the Discord server.
function otherPc(a: Account, seconds: number): Record<string, unknown> {
  const at = moveAt(a);
  return { state: "other-pc", limit: a.limit, moveAt: at > seconds ? at : 0 };
}

export async function handlePass(request: Request, env: Env, now: number): Promise<Response> {
  const auth = request.headers.get("authorization") ?? "";
  const token = auth.startsWith("Bearer ") ? auth.slice(7) : "";
  const claims = await readToken(env.SIGNING_KEY, token, now);
  if (!claims || !USER.test(claims.sub)) return answer({ error: "login" }, 401);
  const body = (await request.json().catch(() => null)) as { pc?: unknown; action?: unknown; at?: unknown; sig?: unknown } | null;
  const pc = body?.pc, action = body?.action, at = body?.at, sig = body?.sig;
  if (typeof pc !== "string" || pc.length !== 43 || typeof sig !== "string" || typeof at !== "number" || !Number.isInteger(at) ||
      (action !== "ask" && action !== "move")) return answer({ error: "bad request" }, 400);
  if (!(await signedByPc(pc, `OriginX-pc-v1\n${action}\n${at}\n${token}`, sig))) return answer({ error: "bad request" }, 400);
  const seconds = Math.floor(now / 1000);
  if (Math.abs(seconds - at) > CLOCK_SLACK) return answer({ state: "clock", now: seconds }, 409);

  const user = claims.sub;
  let roles: string[] | undefined;
  try { roles = (await getMember(env, user))?.roles; } catch { return answer({ error: "discord" }, 503); }
  if (!hasRole(roles, env.MEMBER_ROLE_ID)) return answer({ state: "not-member" });
  const access = channelAccess({ verified: true, moderator: hasRole(roles, env.MODERATOR_ROLE_ID), creator: hasRole(roles, env.CREATOR_ROLE_ID),
    partner: hasRole(roles, env.PARTNER_ROLE_ID), developer: hasRole(roles, env.DEVELOPER_ROLE_ID) });
  const preview = access.early || access.test;
  const id = await pcIdOf(pc);

  try {
    const got = await update(env, user, (a) => {
      if (a.blocked) return { reply: { state: "blocked" } as Record<string, unknown> };
      let mine = a.pcs.find((p) => p.id === id);
      let warn = false;
      if (!mine) {
        if (a.pcs.length < a.limit) mine = { id, since: seconds, seen: seconds, trust: "no" };
        else if (action === "move" && moveAt(a) <= seconds) {
          a.pcs.sort((x, y) => x.seen - y.seen).shift();
          a.moves = [...a.moves.filter((m) => m > seconds - MANY_WITHIN), seconds];
          warn = a.moves.length >= MANY_MOVES;
          mine = { id, since: seconds, seen: seconds, trust: "no" };
        } else return { reply: otherPc(a, seconds) };
        a.pcs.push(mine);
      }
      if (seconds - mine.seen >= 3600) mine.seen = seconds;
      const askTrust = preview && mine.trust === "no";
      if (askTrust) mine.trust = "waiting";
      return { trust: mine.trust, askTrust, warn };
    });

    if (got.reply) return answer(got.reply);
    if (got.warn) await post(env, { content: `⚠️ <@${user}> さんは、60 日の間に PC を ${MANY_MOVES} 回以上替えています。貸し借りかもしれません。` });
    if (got.askTrust && !(await post(env, question(user, id))))
      await update(env, user, (a) => { const p = a.pcs.find((x) => x.id === id); if (p?.trust === "waiting") p.trust = "no"; });
    const channels = ["stable"];
    if (got.trust === "ok" && access.early) channels.push("early");
    if (got.trust === "ok" && access.test) channels.push("test");
    return answer({ state: "ok", pass: await signPass(env, { sub: user, pc, ch: channels, iat: seconds, exp: seconds + PASS_SECONDS }), preview: preview ? got.trust : "none" });
  } catch (e) {
    console.error("pass: the PC records could not be used", e instanceof Error ? e.message : "");
    return answer({ error: "busy" }, 503);
  }
}

// ---- the author's side (interactions.ts checks that an administrator is asking)

export async function answerRequest(env: Env, customId: string): Promise<string | null> {
  const [, yes, user, id, ...rest] = customId.split(":");
  if (rest.length || (yes !== "ok" && yes !== "no") || !USER.test(user ?? "") || !PC_ID.test(id ?? "")) return null;
  return update(env, user, (a) => {
    const pc = a.pcs.find((p) => p.id === id);
    if (!pc) return `<@${user}> さんは、もうその PC を使っていません。`;
    pc.trust = yes === "ok" ? "ok" : "refused";
    return yes === "ok" ? `✅ <@${user}> さんの PC で、先行版・テスト版を使えるようにしました。` : `⛔ <@${user}> さんの PC では、先行版・テスト版を使えません。`;
  });
}

export async function pcCommand(env: Env, sub: string, user: string, count: number | undefined): Promise<string> {
  if (sub === "check") return (await post(env, { content: "✅ OriginX のテストです。新しい PC の確認は、ここに届きます。" }))
    ? "承認用チャンネルに届きました。" : "承認用チャンネルに送れません。チャンネルの権限で、ボットに「チャンネルを見る」と「メッセージを送信」を許可してください。";
  if (!USER.test(user)) return "その人は選べません。";
  return update(env, user, (a) => {
    if (sub === "block") a.blocked = true;
    else if (sub === "unblock") delete a.blocked;
    else if (sub === "clear") { a.pcs = []; a.moves = []; }
    else if (sub === "approve") a.pcs.forEach((p) => { p.trust = "ok"; });
    else if (sub === "limit") {
      if (!Number.isInteger(count) || count! < 1 || count! > MAX_PCS) return `台数は 1〜${MAX_PCS} で入れてください。`;
      a.limit = count!;
      a.pcs = a.pcs.sort((x, y) => x.seen - y.seen || x.since - y.since).slice(-a.limit);
    } else if (sub !== "show") return "知らないコマンドです。";
    const trusted = a.pcs.filter((p) => p.trust === "ok").length;
    return `<@${user}>：PC ${a.pcs.length} 台 / ${a.limit} 台まで、先行版・テスト版の OK ${trusted} 台、60 日の入れ替え ${a.moves.length} 回${a.blocked ? "、**停止中**" : ""}`;
  });
}
