import { afterEach, beforeAll, describe, expect, it, vi } from "vitest";
import type { Env } from "../src/env";
import { handleInteraction } from "../src/interactions";
import { countDownload, statsText } from "../src/stats";
import { readFileSync } from "node:fs";
import worker from "../src/index";
import { handleLogin, handleLauncherLogin } from "../src/oauth";
import { NOW, discordKeys, fakeFetch, json, memoryBucket, testEnv } from "./helpers";

const S = NOW / 1000, DAY = 86400;
const pc = (seen: number) => ({ id: "x".repeat(22), since: seen, seen, trust: "no" });
const person = (...seen: number[]) => JSON.stringify({ limit: 1, pcs: seen.map(pc), moves: [] });
afterEach(() => vi.restoreAllMocks());

describe("downloads", () => {
  it("counts each one and keeps only the total and the first day", async () => {
    const files: Record<string, string> = {};
    const env = testEnv({ FILES: memoryBucket(files) });
    await countDownload(env, NOW);
    await countDownload(env, NOW + 3 * DAY * 1000);
    expect(Object.keys(files)).toEqual(["stats/downloads.json"]);
    expect(JSON.parse(files["stats/downloads.json"])).toEqual({ total: 2, since: S });
  });

  it("loses none when several come at once", async () => {
    const files: Record<string, string> = {};
    const env = testEnv({ FILES: memoryBucket(files) });
    await Promise.all(Array.from({ length: 5 }, () => countDownload(env, NOW)));
    expect(JSON.parse(files["stats/downloads.json"]).total).toBe(5);
  });

  it("never throws, and never starts a damaged count again from 1", async () => {
    vi.spyOn(console, "error").mockImplementation(() => undefined);
    const files: Record<string, string> = { "stats/downloads.json": "{broken" };
    await countDownload(testEnv({ FILES: memoryBucket(files) }), NOW);
    expect(files["stats/downloads.json"]).toBe("{broken");
    const down = { ...memoryBucket(), get: async () => { throw new Error("R2 down"); } };
    await expect(countDownload(testEnv({ FILES: down }), NOW)).resolves.toBeUndefined();
  });
});

describe("a download from the site", () => {
  const fixture = (name: string) => readFileSync(new URL(`./fixtures/${name}`, import.meta.url), "utf8");
  // through the Worker's own front door, as a browser comes back from Discord
  async function comeBack(launcher: boolean, roles: string[], files: Record<string, string> = {}) {
    vi.useFakeTimers({ now: NOW, toFake: ["Date"] });
    Object.assign(files, { "stable/launcher.json": fixture("stable-launcher.json"), "stable/launcher.json.sig": fixture("stable-launcher.json.sig") }, files);
    const env = testEnv({ FILES: memoryBucket(files) }), waits: Promise<unknown>[] = [];
    const first = launcher ? await handleLauncherLogin(new Request(`https://site.example/launcher/login?port=5000&state=${"a".repeat(32)}`), env, NOW)
                           : await handleLogin(new Request("https://site.example/login"), env, NOW);
    const state = new URL(first.headers.get("location")!).searchParams.get("state")!;
    vi.stubGlobal("fetch", fakeFetch(() => json({ access_token: "t" }), () => json({ id: "42" }), () => json({ roles, user: { id: "42", username: "u" } })).fn);
    const res = await worker.fetch(new Request(`https://site.example/callback?code=c&state=${state}`, { headers: { cookie: first.headers.get("set-cookie")!.split(";")[0] } }),
      env, { waitUntil: (p) => void waits.push(p) });
    await Promise.all(waits);
    return { files, to: res.headers.get("location") ?? "" };
  }
  afterEach(() => { vi.unstubAllGlobals(); vi.useRealTimers(); });

  it("is counted when the file is handed out", async () => {
    const { files, to } = await comeBack(false, ["200"]);
    expect(to).toContain("/file/");
    expect(files["stats/downloads.json"]).toBe(JSON.stringify({ total: 1, since: S }));   // nothing about who
  });
  it("is not counted without the role, nor for a login in the launcher", async () => {
    expect((await comeBack(false, [])).files["stats/downloads.json"]).toBeUndefined();
    expect((await comeBack(true, ["200"])).files["stats/downloads.json"]).toBeUndefined();
  });
  it("still hands the file out when the count is broken", async () => {
    vi.spyOn(console, "error").mockImplementation(() => undefined);
    expect((await comeBack(false, ["200"], { "stats/downloads.json": "{broken" })).to).toContain("/file/");
  });
  it("keeps the numbers away from /dl", async () => {
    const env = testEnv({ FILES: memoryBucket({ "stats/downloads.json": "{}" }) });
    for (const path of ["stats/downloads.json", "stable/../stats/downloads.json"])
      expect((await worker.fetch(new Request(`https://site.example/dl/${path}`), env, { waitUntil: () => undefined })).status).not.toBe(200);
  });
});

describe("/stats", () => {
  it("counts people who got as far as starting it, and those of the last 7 days", async () => {
    const env = testEnv({ FILES: memoryBucket({
      "stats/downloads.json": JSON.stringify({ total: 25, since: S }),
      "pcs/1.json": person(S), "pcs/2.json": person(S - 30 * DAY, S - 2 * DAY),   // two PCs: one person
      "pcs/3.json": person(S - 8 * DAY),
      "pcs/4.json": person(),                                                       // a limit was set, never started
      "capes/5.json": "{}",
    }) });
    const text = await statsText(env, NOW);
    expect(text).toContain("ダウンロード：25 回");
    expect(text).toContain("起動した人：3 人");
    expect(text).toContain("最近 7 日で使った人：2 人");
    expect(text).not.toMatch(/<@|pcs/);
  });

  it("says since when downloads are counted, also before the first one", async () => {
    expect(await statsText(testEnv({ FILES: memoryBucket() }), NOW)).toContain("ダウンロード：0 回");
    const text = await statsText(testEnv({ FILES: memoryBucket({ "stats/downloads.json": JSON.stringify({ total: 1, since: Date.UTC(2027, 0, 1, 16) / 1000 }) }) }), NOW);
    expect(text).toContain("2027/1/2 から");   // Japan's date
  });

  it("goes on when one person's record is damaged, and reads every page of a long list", async () => {
    const files: Record<string, string> = { "pcs/9.json": "{broken" };
    for (let i = 100; i < 250; i++) files[`pcs/${i}.json`] = person(S);
    const bucket = memoryBucket(files), list = bucket.list;
    bucket.list = (o) => list({ ...o, limit: 40 });
    const text = await statsText(testEnv({ FILES: bucket }), NOW);
    expect(text).toContain("起動した人：150 人");
    expect(text).toContain("読めない記録が 1 件");
  });

  it("does not read hundreds of records: Discord waits 3 seconds", async () => {
    const files: Record<string, string> = {};
    for (let i = 1000; i < 1400; i++) files[`pcs/${i}.json`] = person(S);
    const bucket = memoryBucket(files);
    expect(await statsText(testEnv({ FILES: bucket }), NOW)).toContain("起動した人：約 400 人");
    expect(bucket.gets.length).toBeLessThan(5);
  });
});

describe("who may ask", () => {
  let keys: Awaited<ReturnType<typeof discordKeys>>, env: Env;
  beforeAll(async () => { keys = await discordKeys(); env = testEnv({ PUBLIC_KEY: keys.publicKey, FILES: memoryBucket({ "pcs/1.json": person(S) }) }); });
  const ask = async (permissions: string) => {
    const body = JSON.stringify({ type: 2, data: { name: "stats" }, member: { roles: [], permissions, user: { id: "42" } } }), at = String(S);
    const res = await handleInteraction(new Request("https://site.example/discord/interactions", { method: "POST", body,
      headers: { "x-signature-ed25519": await keys.sign(at, body), "x-signature-timestamp": at } }), env, { waitUntil: () => undefined }, NOW);
    return (await res.json()) as { data: { content: string; flags: number } };
  };
  it("only an administrator, and only they see the answer", async () => {
    const yes = await ask("8"), no = await ask("0");
    expect(yes.data.flags).toBe(64);
    expect(yes.data.content).toContain("起動した人：1 人");
    expect(no.data.flags).toBe(64);
    expect(no.data.content).not.toContain("起動した人");
  });
});
