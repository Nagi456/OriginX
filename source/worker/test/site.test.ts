import { readFileSync } from "node:fs";
import { runInNewContext } from "node:vm";
import { expect, it } from "vitest";

it.each(["ja", "en"])("clears stale supported versions when every release is unavailable (%s)", async lang => {
  const versions = { textContent: "26.51.1", hasAttribute: () => false, getAttribute: () => null };
  const latest = { ...versions, hasAttribute: () => true };
  const count = { textContent: "1" };
  const document = {
    readyState: "complete", documentElement: { lang },
    querySelectorAll: (q: string) => q === "[data-game-versions]" ? [versions, latest] : q === "[data-game-versions-count]" ? [count] : [],
    querySelector: () => null, getElementById: () => null,
  };
  const fetch = async () => ({ ok: true, json: async () => ({ versions: [{ id: "26.51.1", available: false }] }) });
  runInNewContext(readFileSync(new URL("../../site/assets/site.js", import.meta.url), "utf8"), {
    document, window: { fetch }, fetch,
    location: { pathname: "/en/", search: "", hash: "" }, navigator: { language: lang },
  });
  await new Promise(resolve => setImmediate(resolve));
  expect(count.textContent).toBe("0");
  expect(versions.textContent).toBe(lang === "en" ? "Currently unavailable" : "現在利用できません");
  expect(latest.textContent).toBe(versions.textContent);
});
