// Ko-fi one-off donations give the supporter role for 30 days.
//
// POST /kofi/webhook: Ko-fi sends each payment as a form field `data` holding
// JSON. We check its verification token (secret KOFI_TOKEN), add 30 days to
// the donor's time (a second donation adds to what is left), and give the
// role. Ko-fi only knows the donor's Discord id when they linked Discord on
// Ko-fi, so a donation without one is logged and skipped.
//
// The hourly cron (scheduled) takes the role back once the time is up, and
// gives it again to anyone whose role could not be added at donation time.
// Roles given by hand (no record here) are never touched. Someone who already
// had the role before their first donation is marked `keep`: their days are
// still counted, but the role stays when the days are over.

import { capeRoleFor } from "./capes";
import type { Env } from "./env";
import { addRole, getMember, removeRole } from "./discord";

export const SUPPORT_DAYS = 30;
const DAY = 24 * 60 * 60 * 1000;
export const RECORD_KEY = "supporters/records.json";
const SEEN_LIMIT = 200;

export interface SupporterRecord {
  until: number; // ms since 1970: the role goes after this
  granted: boolean; // the role was added on Discord
  name?: string;
  keep?: boolean; // had the role before donating (given by hand): never removed
}

export interface Records {
  users: Record<string, SupporterRecord>;
  seen: string[]; // recent Ko-fi transaction ids, so Ko-fi's retries count once
}

async function readRecords(env: Env): Promise<{ records: Records; etag: string | null }> {
  const obj = await env.FILES.get(RECORD_KEY);
  if (!obj) return { records: { users: {}, seen: [] }, etag: null };
  // A damaged record must never be replaced by an empty database.
  const parsed = JSON.parse(await obj.text()) as Partial<Records>;
  if (!parsed.users || typeof parsed.users !== "object" || Array.isArray(parsed.users) || !Array.isArray(parsed.seen))
    throw new Error("Invalid supporter records");
  if (typeof obj.etag !== "string") throw new Error("Supporter storage lacks conditional version");
  return { records: parsed as Records, etag: obj.etag };
}

export async function loadRecords(env: Env): Promise<Records> {
  return (await readRecords(env)).records;
}

// R2 evaluates the ETag precondition atomically. Retrying replays only the pure
// mutation against the new snapshot, never a Discord role request.
async function updateRecords<T>(env: Env, mutate: (records: Records) => { changed: boolean; result: T }): Promise<T> {
  for (let attempt = 0; attempt < 20; attempt++) {
    const { records, etag } = await readRecords(env);
    const change = mutate(records);
    if (!change.changed) return change.result;
    const bytes = new TextEncoder().encode(JSON.stringify(records));
    const saved = await env.FILES.put(RECORD_KEY, bytes.buffer as ArrayBuffer, {
      onlyIf: etag === null ? new Headers({ "If-None-Match": "*" }) : { etagMatches: etag },
    });
    if (saved !== null) return change.result;
  }
  throw new Error("Supporter storage busy");
}

function sameText(a: string, b: string): boolean {
  if (a.length !== b.length) return false;
  let diff = 0;
  for (let i = 0; i < a.length; i++) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return diff === 0;
}

interface KofiPayment {
  verification_token?: unknown;
  type?: unknown;
  kofi_transaction_id?: unknown;
  message_id?: unknown;
  from_name?: unknown;
  discord_userid?: unknown;
}

const text = (body: string, status = 200) =>
  new Response(body, { status, headers: { "content-type": "text/plain; charset=utf-8" } });

export async function handleKofi(request: Request, env: Env, now: number): Promise<Response> {
  if (!env.KOFI_TOKEN) {
    console.error("Ko-fi: the KOFI_TOKEN secret is not set");
    return text("not ready", 503);
  }
  let payment: KofiPayment;
  try {
    const form = await request.formData();
    const data = form.get("data");
    payment = JSON.parse(typeof data === "string" ? data : "") as KofiPayment;
  } catch {
    return text("bad request", 400);
  }
  if (typeof payment.verification_token !== "string" || !sameText(payment.verification_token, env.KOFI_TOKEN)) {
    return text("unauthorized", 401);
  }
  // Only one-off donations count; anything else is acknowledged and ignored.
  if (payment.type !== "Donation") return text("ignored");
  const userId = typeof payment.discord_userid === "string" && /^\d{5,25}$/.test(payment.discord_userid) ? payment.discord_userid : null;
  const name = typeof payment.from_name === "string" ? payment.from_name.slice(0, 64) : undefined;
  if (!userId) {
    console.log("Ko-fi: donation without a linked Discord account, no role given");
    return text("no discord");
  }
  const txId = String(payment.kofi_transaction_id ?? payment.message_id ?? "");

  if (!txId) return text("missing transaction", 400);
  const first = (await loadRecords(env)).users[userId];
  let keep = first?.keep === true;
  if (!first) {
    try {
      const member = await getMember(env, userId);
      keep = member?.roles.includes(env.SUPPORTER_ROLE_ID) ?? false;
    } catch {
      // Do not guess whether a manually assigned role may later be removed.
      console.error("Ko-fi: member lookup failed");
      return text("member lookup unavailable", 503);
    }
  }
  const counted = await updateRecords(env, records => {
    if (records.seen.includes(txId)) return { changed: false, result: false };
    const old = records.users[userId];
    const record: SupporterRecord = { until: Math.max(now, old?.until ?? 0) + SUPPORT_DAYS * DAY, granted: false, name };
    if (old?.keep || (!old && keep)) record.keep = true;
    records.users[userId] = record;
    records.seen = [...records.seen, txId].slice(-SEEN_LIMIT);
    return { changed: true, result: true };
  });
  if (!counted) return text("already counted");
  try {
    if (await addRole(env, userId, env.SUPPORTER_ROLE_ID)) {
      await updateRecords(env, records => {
        const record = records.users[userId];
        if (!record || record.granted) return { changed: false, result: undefined };
        record.granted = true;
        return { changed: true, result: undefined };
      });
    } else console.error("Ko-fi: supporter role was not granted");
  } catch {
    console.error("Ko-fi: supporter role grant failed, cron will retry");
  }
  // The cape role (capes.ts): founder or supporter cape by the donation day. Never taken back.
  const capeRole = capeRoleFor(env, now);
  if (capeRole) {
    try {
      if (!(await addRole(env, userId, capeRole))) console.error("Ko-fi: could not give the cape role (not in the server, or the bot's role is too low)");
    } catch {
      console.error("Ko-fi: giving the cape role failed");
    }
  }
  console.log("Ko-fi: donation counted");
  return text("ok");
}

// The hourly job: take back roles whose time is up, retry roles not yet given.
export async function expireSupporters(env: Env, now: number): Promise<{ removed: number; granted: number }> {
  const records = await loadRecords(env);
  let removed = 0;
  let granted = 0;
  for (const [userId, record] of Object.entries(records.users)) {
    try {
      // Compare against the snapshot before each external operation: an intervening
      // donation must not be overwritten by the cron's old copy.
      const current = (await loadRecords(env)).users[userId];
      if (!current || current.until !== record.until) continue;
      if (record.until <= now) {
        if (!record.keep) await removeRole(env, userId, env.SUPPORTER_ROLE_ID);
        const deleted = await updateRecords(env, latest => {
          if (latest.users[userId]?.until !== record.until) return { changed: false, result: false };
          delete latest.users[userId];
          return { changed: true, result: true };
        });
        if (!deleted && !record.keep) {
          // A donation arrived while Discord processed the removal. Restore it;
          // its persisted granted=false also makes a failed restore retryable.
          await addRole(env, userId, env.SUPPORTER_ROLE_ID);
        }
        if (deleted && !record.keep) removed++;
      } else if (!record.granted && await addRole(env, userId, env.SUPPORTER_ROLE_ID)) {
        await updateRecords(env, latest => {
          const live = latest.users[userId];
          if (!live || live.until !== record.until || live.granted) return { changed: false, result: undefined };
          live.granted = true;
          return { changed: true, result: undefined };
        });
        granted++;
      }
    } catch {
      console.error("Ko-fi: supporter role update failed, next hour tries again");
    }
  }
  return { removed, granted };
}
