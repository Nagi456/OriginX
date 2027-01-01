import { afterEach, beforeAll, describe, expect, it, vi } from "vitest";
import { b64url, fromB64url } from "../src/crypto";
import type { Env } from "../src/env";
import { handleInteraction } from "../src/interactions";
import { handlePass, handlePassKey, pcIdOf } from "../src/pass";
import { makeToken } from "../src/token";
import worker from "../src/index";
import { NOW, discordKeys, json, memoryBucket, testEnv } from "./helpers";

const DAY = 86400_000;
const MEMBER = ["200"], TESTER = ["200", "500"];
let keys: Awaited<ReturnType<typeof discordKeys>>;
beforeAll(async () => { keys = await discordKeys(); });
afterEach(() => vi.unstubAllGlobals());

async function newPc() {
  const pair = (await crypto.subtle.generateKey({ name: "Ed25519" }, true, ["sign", "verify"])) as CryptoKeyPair;
  const pc = b64url(new Uint8Array(await crypto.subtle.exportKey("raw", pair.publicKey) as ArrayBuffer));
  return { pc, sign: async (text: string) => b64url(new Uint8Array(await crypto.subtle.sign("Ed25519", pair.privateKey, new TextEncoder().encode(text)))) };
}
type Pc = Awaited<ReturnType<typeof newPc>>;

function world(roles: string[] = MEMBER, over: Partial<Env> = {}) {
  const files: Record<string, string> = {};
  const env = testEnv({ PUBLIC_KEY: keys.publicKey, APPROVAL_CHANNEL_ID: "900", FILES: memoryBucket(files), ...over });
  const posts: any[] = [];
  const state = { roles, postStatus: 200, memberStatus: 200 };
  vi.stubGlobal("fetch", async (input: RequestInfo | URL, init?: RequestInit) => {
    const req = new Request(input, init);
    if (req.url.includes("/members/")) return state.memberStatus === 200 ? json({ roles: state.roles, user: { username: "nagi" } }) : json({}, state.memberStatus);
    if (req.url.endsWith("/channels/900/messages")) { if (state.postStatus === 200) posts.push(JSON.parse(await req.text())); return json({ id: "1" }, state.postStatus); }
    return json([]);
  });
  async function call(pc: Pc, action = "ask", now = NOW, o: { user?: string; at?: number; token?: string; sig?: string } = {}) {
    const token = o.token ?? await makeToken(env.SIGNING_KEY, o.user ?? "42", now);
    const at = Math.floor((o.at ?? now) / 1000);
    const sig = o.sig ?? await pc.sign(`OriginX-pc-v1\n${action}\n${at}\n${token}`);
    const res = await handlePass(new Request("https://site.example/launcher/pass", {
      method: "POST", headers: { authorization: `Bearer ${token}` }, body: JSON.stringify({ pc: pc.pc, action, at, sig }),
    }), env, now);
    return { status: res.status, body: (await res.json()) as any };
  }
  async function discord(body: unknown, now = NOW) {
    const text = JSON.stringify(body), ts = String(now / 1000);
    const res = await handleInteraction(new Request("https://site.example/discord/interactions", {
      method: "POST", headers: { "x-signature-ed25519": await keys.sign(ts, text), "x-signature-timestamp": ts }, body: text,
    }), env, { waitUntil: () => {} }, now);
    return (await res.json()) as any;
  }
  const press = (custom_id: string, permissions = "8", channel_id = "900", now = NOW) =>
    discord({ type: 3, channel_id, data: { custom_id }, member: { roles: [], permissions, user: { id: "1" } } }, now);
  const pcCommand = (sub: string, options: Record<string, unknown> = {}, permissions = "8", now = NOW) =>
    discord({ type: 2, channel_id: "900", data: { name: "pc", options: [{ name: sub, type: 1, options: Object.entries({ user: "42", ...options }).map(([name, value]) => ({ name, value })) }] }, member: { permissions, user: { id: "1" } } }, now);
  const button = (n: number, which: 0 | 1) => posts[n].components[0].components[which].custom_id as string;
  return { env, files, posts, state, call, press, pcCommand, button };
}
const claims = (pass: string) => JSON.parse(new TextDecoder().decode(fromB64url(pass.split(".")[1])));

describe("the pass", () => {
  it("goes to a member's first PC, names that PC and is signed with the key the client knows", async () => {
    const w = world(), a = await newPc();
    const { status, body } = await w.call(a);
    expect(status).toBe(200);
    expect(body.state).toBe("ok");
    expect(claims(body.pass)).toEqual({ sub: "42", pc: a.pc, ch: ["stable"], iat: NOW / 1000, exp: NOW / 1000 + 7 * 86400 });
    const { key } = (await (await handlePassKey(w.env)).json()) as { key: string };
    const pub = await crypto.subtle.importKey("raw", fromB64url(key) as Uint8Array<ArrayBuffer>, { name: "Ed25519" }, false, ["verify"]);
    const [v, payload, sig] = body.pass.split(".");
    expect(v).toBe("p1");
    expect(await crypto.subtle.verify("Ed25519", pub, fromB64url(sig) as Uint8Array<ArrayBuffer>, new TextEncoder().encode("OriginX-pass-v1\n" + payload))).toBe(true);
  });
  it("is refused without a login, without the member role, and while Discord cannot be asked", async () => {
    const w = world(), a = await newPc();
    expect((await w.call(a, "ask", NOW, { token: "v1.x.y" })).status).toBe(401);
    w.state.roles = [];
    expect((await w.call(a)).body).toEqual({ state: "not-member" });
    w.state.memberStatus = 500;
    expect((await w.call(a)).status).toBe(503);
    expect(Object.keys(w.files)).toEqual([]);
  });
  it("needs the PC's own signature over this request", async () => {
    const w = world(), a = await newPc(), b = await newPc();
    const token = await makeToken(w.env.SIGNING_KEY, "42", NOW);
    const text = `OriginX-pc-v1\nask\n${NOW / 1000}\n${token}`;
    expect((await w.call(a, "ask", NOW, { token, sig: await b.sign(text) })).status).toBe(400);
    expect((await w.call(a, "move", NOW, { token, sig: await a.sign(text) })).status).toBe(400);
    expect((await w.call({ ...a, pc: "short" })).status).toBe(400);
    expect((await w.call(a, "steal")).status).toBe(400);
  });
  it("tells a PC with a wrong clock the time instead of failing for good", async () => {
    const w = world(), a = await newPc();
    expect(await w.call(a, "ask", NOW, { at: NOW - DAY })).toEqual({ status: 409, body: { state: "clock", now: NOW / 1000 } });
  });
  it("lets two Discord accounts use one PC", async () => {
    const w = world(), a = await newPc();
    expect((await w.call(a)).body.state).toBe("ok");
    expect((await w.call(a, "ask", NOW, { user: "43" })).body.state).toBe("ok");
  });
});

describe("a second PC", () => {
  it("gets no pass, and moving takes the pass away from the first", async () => {
    const w = world(), a = await newPc(), b = await newPc();
    await w.call(a);
    expect((await w.call(b)).body).toEqual({ state: "other-pc", limit: 1, moveAt: 0 });
    expect((await w.call(b, "move")).body.state).toBe("ok");
    expect((await w.call(a)).body).toMatchObject({ state: "other-pc", moveAt: NOW / 1000 + 7 * 86400 });
  });
  it("can be moved to once in 7 days", async () => {
    const w = world(), a = await newPc(), b = await newPc();
    await w.call(a);
    await w.call(b, "move");
    expect((await w.call(a, "move", NOW + 7 * DAY - 1000)).body.state).toBe("other-pc");
    expect((await w.call(a, "move", NOW + 7 * DAY)).body.state).toBe("ok");
  });
  it("tells the author about the third move in 60 days", async () => {
    const w = world(), p = [await newPc(), await newPc()];
    await w.call(p[0]);
    for (let i = 1; i <= 3; i++) await w.call(p[i % 2], "move", NOW + i * 7 * DAY);
    expect(w.posts.length).toBe(1);
    expect(w.posts[0].content).toContain("<@42>");
    expect(w.posts[0].allowed_mentions).toEqual({ parse: [] });
  });
  it("only one of two PCs asking at once becomes the first", async () => {
    const w = world(), a = await newPc(), b = await newPc();
    const states = (await Promise.all([w.call(a), w.call(b)])).map((r) => r.body.state).sort();
    expect(states).toEqual(["ok", "other-pc"]);
  });
  it("cannot ask for more PCs by itself (tickets are for that)", async () => {
    const w = world(), a = await newPc(), b = await newPc();
    await w.call(a);
    expect((await w.call(b, "more")).status).toBe(400);
    expect(w.posts).toEqual([]);
  });
});

describe("early and test", () => {
  it("wait for the author on every PC; the general version works meanwhile", async () => {
    const w = world(TESTER), a = await newPc(), b = await newPc();
    let { body } = await w.call(a);
    expect(body).toMatchObject({ state: "ok", preview: "waiting" });
    expect(claims(body.pass).ch).toEqual(["stable"]);
    await w.call(a);
    expect(w.posts.length).toBe(1);
    await w.press(w.button(0, 0));
    body = (await w.call(a)).body;
    expect(body.preview).toBe("ok");
    expect(claims(body.pass).ch).toEqual(["stable", "early", "test"]);
    body = (await w.call(b, "move")).body;   // a new PC starts over
    expect(claims(body.pass).ch).toEqual(["stable"]);
    expect(w.posts.length).toBe(2);
  });
  it("a no stays no, a lost role takes them away, and a member without the role never asks", async () => {
    const w = world(TESTER), a = await newPc();
    await w.call(a);
    await w.press(w.button(0, 1));
    expect((await w.call(a)).body.preview).toBe("refused");
    await w.press(w.button(0, 0));
    w.state.roles = MEMBER;
    const { body } = await w.call(a);
    expect(body.preview).toBe("none");
    expect(claims(body.pass).ch).toEqual(["stable"]);
    expect(w.posts.length).toBe(1);
  });
  it("without the approval channel nothing opens and the general version still works", async () => {
    const w = world(TESTER, { APPROVAL_CHANNEL_ID: "" }), a = await newPc();
    const { body } = await w.call(a);
    expect(body).toMatchObject({ state: "ok", preview: "waiting" });
    expect(claims(body.pass).ch).toEqual(["stable"]);
  });
});

describe("the author's controls", () => {
  it("only an administrator in the approval channel can answer", async () => {
    const w = world(TESTER), a = await newPc();
    await w.call(a);
    await w.press(w.button(0, 0), "0");
    await w.press(w.button(0, 0), "8", "901");
    expect((await w.call(a)).body.preview).toBe("waiting");
    expect((await w.pcCommand("block", {}, "0")).data.flags).toBe(64);
    expect((await w.call(a)).body.state).toBe("ok");
  });
  it("/pc block, unblock, limit and clear", async () => {
    const w = world(), a = await newPc(), b = await newPc();
    await w.call(a);
    await w.pcCommand("block");
    expect((await w.call(a)).body).toEqual({ state: "blocked" });
    expect((await w.call(b, "move")).body).toEqual({ state: "blocked" });
    await w.pcCommand("unblock");
    expect((await w.call(a)).body.state).toBe("ok");
    await w.pcCommand("limit", { count: 2 });
    expect((await w.call(b)).body.state).toBe("ok");
    await w.pcCommand("limit", { count: 1 });   // the one used last stays
    expect((await w.call(b)).body.state).toBe("ok");
    expect((await w.call(a)).body.state).toBe("other-pc");
    await w.pcCommand("clear");
    expect((await w.call(a)).body.state).toBe("ok");
    expect((await w.pcCommand("show")).data.content).toContain("1");
    expect(w.posts).toEqual([]);
  });
  it("/pc approve opens early and test when no message arrived, and /pc check says whether messages arrive", async () => {
    const w = world(TESTER), a = await newPc();
    w.state.postStatus = 403;
    expect((await w.call(a)).body.preview).toBe("waiting");
    expect((await w.pcCommand("check")).data.content).toContain("送れません");
    await w.pcCommand("approve");
    expect((await w.call(a)).body.preview).toBe("ok");
    w.state.postStatus = 200;
    expect((await w.pcCommand("check")).data.content).toContain("届きました");
    expect(w.posts.length).toBe(1);
  });
  it("custom ids fit Discord's 100 characters", async () => {
    const w = world(TESTER), a = await newPc();
    await w.call(a, "ask", NOW, { user: "99999999999999999999" });
    expect(w.button(0, 0).length).toBeLessThanOrEqual(100);
    expect((await pcIdOf(a.pc)).length).toBe(22);
  });
  it("a damaged record is an error, never an empty one", async () => {
    const w = world(), a = await newPc();
    await w.call(a);
    w.files["pcs/42.json"] = "{";
    expect((await w.call(await newPc())).status).toBe(503);
    expect(w.files["pcs/42.json"]).toBe("{");
  });
});

describe("the routes", () => {
  it("reach the pass and its key", async () => {
    const env = testEnv(), ctx = { waitUntil: () => {} };
    const key = await worker.fetch(new Request("https://site.example/launcher/pass-key"), env, ctx);
    expect(((await key.json()) as { key: string }).key).toMatch(/^[A-Za-z0-9_-]{43}$/);
    expect((await worker.fetch(new Request("https://site.example/launcher/pass", { method: "POST", body: "{}" }), env, ctx)).status).toBe(401);
  });
  it("register /pc with the hourly run", async () => {
    const w = world(), waits: Promise<unknown>[] = [], sent: string[] = [];
    vi.stubGlobal("fetch", async (input: RequestInfo | URL, init?: RequestInit) => { const r = new Request(input, init); if (r.url.endsWith("/commands")) sent.push(await r.text()); return json([]); });
    await worker.scheduled({}, w.env, { waitUntil: (p) => { waits.push(p); } });
    await Promise.all(waits);
    expect(JSON.parse(sent[0]).map((c: { name: string }) => c.name)).toEqual(["setup-verify", "stats", "pc"]);
  });
});
