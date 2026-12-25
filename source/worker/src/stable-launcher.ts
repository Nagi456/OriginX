// Which launcher the site hands out: the build named in stable/launcher.json, and only when that list carries the
// author's signature (K1/K2, docs/signing.md). Until 2026-12-25 the site had its own copy (launcher/MyClientLauncher.exe)
// that had to be uploaded by hand next to every release and that nothing signed: it could be forgotten, or replaced by
// whoever holds the publishing key.

import type { Env } from "./env";
import { signedMessage } from "./manifest-sign";

// The public halves of K1 and K2, as in launcher/SigningKeys.h (test/stable-launcher.test.ts compares them).
export const STABLE_PUBLIC_KEYS: Record<number, string> = {
  1: "4925e7d387e93e55510ed197dd7a550557e220c1477870cf67cf7efc6d83dcc0",
  2: "172d848f5e1b47dcc9a1788ad96276d9812fde46dbf09097f17ff7680f16a93c",
};

function fromHex(text: string): Uint8Array<ArrayBuffer> {
  return Uint8Array.from(text.match(/../g) ?? [], (pair) => parseInt(pair, 16));
}

// The R2 key of the launcher to download, or null (no list, no or a wrong signature, not a launcher's list).
export async function stableLauncherKey(env: Env, keys: Record<number, string> = STABLE_PUBLIC_KEYS): Promise<string | null> {
  const [list, sig] = await Promise.all([env.FILES.get("stable/launcher.json"), env.FILES.get("stable/launcher.json.sig")]);
  if (!list || !sig) return null;
  const text = await list.text();
  try {
    const { schemaVersion, keyId, signature } = JSON.parse(await sig.text()) as Record<string, unknown>;
    if (schemaVersion !== 1 || typeof keyId !== "number" || !Object.hasOwn(keys, keyId) || typeof signature !== "string") return null;
    const key = await crypto.subtle.importKey("raw", fromHex(keys[keyId]), { name: "Ed25519" }, false, ["verify"]);
    const bytes = Uint8Array.from(atob(signature), (c) => c.charCodeAt(0));
    const message = signedMessage("launcher/stable", new TextEncoder().encode(text).buffer as ArrayBuffer);
    if (!(await crypto.subtle.verify({ name: "Ed25519" }, key, bytes, message))) return null;
    const { build } = JSON.parse(text) as Record<string, unknown>;
    return typeof build === "number" && Number.isSafeInteger(build) && build > 0 ? `stable/launcher/${build}/MyClientLauncher.exe` : null;
  } catch {
    return null;
  }
}
