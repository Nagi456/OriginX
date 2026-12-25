import { readFileSync } from "node:fs";
import { describe, expect, it } from "vitest";
import { STABLE_PUBLIC_KEYS, stableLauncherKey } from "../src/stable-launcher";
import { signedMessage } from "../src/manifest-sign";
import { hex, memoryBucket, testEnv } from "./helpers";

// The list that was live on 2026-12-24 (launcher build 42), signed with K1 on the author's PC.
const LIST = readFileSync(new URL("./fixtures/stable-launcher.json", import.meta.url), "utf8");
const SIG = readFileSync(new URL("./fixtures/stable-launcher.json.sig", import.meta.url), "utf8");
const EXE = "stable/launcher/42/MyClientLauncher.exe";
const envWith = (files: Record<string, string>) => testEnv({ FILES: memoryBucket(files) });

async function signedWith(list: unknown, kind = "launcher/stable", id = 9) {
  const pair = (await crypto.subtle.generateKey({ name: "Ed25519" }, true, ["sign", "verify"])) as CryptoKeyPair;
  const text = JSON.stringify(list);
  const signature = await crypto.subtle.sign({ name: "Ed25519" }, pair.privateKey, signedMessage(kind, new TextEncoder().encode(text).buffer as ArrayBuffer));
  return {
    keys: { [id]: hex(await crypto.subtle.exportKey("raw", pair.publicKey)) },
    env: envWith({
      "stable/launcher.json": text,
      "stable/launcher.json.sig": JSON.stringify({ schemaVersion: 1, keyId: id, signature: Buffer.from(signature).toString("base64") }),
    }),
  };
}

describe("the launcher the site hands out", () => {
  it("is the build named in the list signed by the author", async () => {
    expect(await stableLauncherKey(envWith({ "stable/launcher.json": LIST, "stable/launcher.json.sig": SIG }))).toBe(EXE);
  });

  it("is refused when the list was changed after signing", async () => {
    const changed = LIST.replace("/launcher/42/", "/launcher/43/").replace('"build": 42', '"build": 43');
    expect(changed).not.toBe(LIST);
    expect(await stableLauncherKey(envWith({ "stable/launcher.json": changed, "stable/launcher.json.sig": SIG }))).toBeNull();
  });

  it("is refused without a signature, without a list, or with a broken one", async () => {
    expect(await stableLauncherKey(envWith({ "stable/launcher.json": LIST }))).toBeNull();
    expect(await stableLauncherKey(envWith({}))).toBeNull();
    for (const bad of ["", "{}", "null", '{"schemaVersion": 1, "keyId": 1, "signature": "AAAA"}', '{"schemaVersion": 1, "keyId": 7, "signature": "' + "A".repeat(86) + '=="}'])
      expect(await stableLauncherKey(envWith({ "stable/launcher.json": LIST, "stable/launcher.json.sig": bad }))).toBeNull();
  });

  it("takes only a stable launcher's list, never another kind signed with the same key", async () => {
    const list = { schemaVersion: 1, build: 65, url: "https://site.example/dl/stable/launcher/65/MyClientLauncher.exe" };
    const good = await signedWith(list);
    expect(await stableLauncherKey(good.env, good.keys)).toBe("stable/launcher/65/MyClientLauncher.exe");
    const other = await signedWith(list, "catalog/stable");
    expect(await stableLauncherKey(other.env, other.keys)).toBeNull();
    for (const build of [0, -1, 1.5, "65", null, "65/../../test"]) {
      const odd = await signedWith({ ...list, build });
      expect(await stableLauncherKey(odd.env, odd.keys)).toBeNull();
    }
  });

  it("trusts the same keys as the launcher itself (launcher/SigningKeys.h)", () => {
    const header = readFileSync(new URL("../../launcher/SigningKeys.h", import.meta.url), "utf8");
    const rows = [...header.matchAll(/\{(\d+), \{((?:\s*0x[0-9a-f]{2},?)+)\s*\}\}/g)].map((m) => [Number(m[1]), m[2].replace(/0x|[\s,]/g, "")] as const);
    const stable = Object.fromEntries(rows.filter(([id]) => id <= 100));
    expect(Object.keys(stable).length).toBeGreaterThanOrEqual(2);
    expect(STABLE_PUBLIC_KEYS).toEqual(stable);
  });
});
