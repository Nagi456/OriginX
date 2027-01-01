// /stats in Discord (the author only): how often the launcher was downloaded and how many people got as far as starting
// OriginX. Downloads are a bare number with its first day: nothing about who. People are counted from the PC records pass.ts
// keeps anyway (pcs/<Discord id>.json).

import type { Env } from "./env";

const DAY = 86400;
const DOWNLOADS = "stats/downloads.json";
const MOST_READ = 250;   // Discord waits 3 seconds for the answer: above this the list alone has to do
const AT_ONCE = 25;

interface Downloads { total: number; since: number }

async function readDownloads(env: Env): Promise<{ count: Downloads | null; etag?: string }> {
  const obj = await env.FILES.get(DOWNLOADS);
  if (!obj) return { count: null };
  const count = JSON.parse(await obj.text()) as Downloads;   // damaged: throws, so it is not started again from 1
  if (!Number.isSafeInteger(count?.total) || !Number.isSafeInteger(count.since) || !obj.etag) throw new Error("invalid download count");
  return { count, etag: obj.etag };
}

// Never throws: a count that fails must not get in the way of the download.
export async function countDownload(env: Env, now: number): Promise<void> {
  try {
    for (let attempt = 0; attempt < 10; attempt++) {
      const { count, etag } = await readDownloads(env);
      const next: Downloads = { total: (count?.total ?? 0) + 1, since: count?.since ?? Math.floor(now / 1000) };
      const saved = await env.FILES.put(DOWNLOADS, new TextEncoder().encode(JSON.stringify(next)).buffer as ArrayBuffer, {
        onlyIf: etag ? { etagMatches: etag } : new Headers({ "If-None-Match": "*" }),
      });
      if (saved !== null) return;
    }
    throw new Error("busy");
  } catch (e) {
    console.error("counting a download failed", e instanceof Error ? e.message : "");
  }
}

async function countPeople(env: Env, now: number) {
  const records: Array<{ key: string; uploaded: Date }> = [];
  let cursor: string | undefined;
  do {
    const page = await env.FILES.list({ prefix: "pcs/", ...(cursor ? { cursor } : {}) });
    records.push(...page.objects);
    cursor = page.truncated ? page.cursor : undefined;
  } while (cursor);
  const week = now / 1000 - 7 * DAY;
  if (records.length > MOST_READ)
    return { about: true, started: records.length, active: records.filter((r) => r.uploaded.getTime() / 1000 >= week).length, unread: 0 };
  let started = 0, active = 0, unread = 0;
  for (let i = 0; i < records.length; i += AT_ONCE)
    await Promise.all(records.slice(i, i + AT_ONCE).map(async ({ key }) => {
      try {
        const obj = await env.FILES.get(key);
        if (!obj) return;   // removed meanwhile
        const { pcs } = JSON.parse(await obj.text()) as { pcs: Array<{ seen: number }> };
        if (pcs.length) started++;
        if (pcs.some((p) => p.seen >= week)) active++;
      } catch {
        unread++;
      }
    }));
  return { about: false, started, active, unread };
}

export async function statsText(env: Env, now: number): Promise<string> {
  const [{ count }, people] = await Promise.all([readDownloads(env), countPeople(env, now)]);
  const since = count && new Date((count.since + 9 * 3600) * 1000);   // Japan's date
  const about = people.about ? "約 " : "";
  return [
    `**ダウンロード：${count?.total ?? 0} 回**${since ? `（${since.getUTCFullYear()}/${since.getUTCMonth() + 1}/${since.getUTCDate()} から）` : "（まだありません）"}`,
    `**起動した人：${about}${people.started} 人**`,
    `**最近 7 日で使った人：${about}${people.active} 人**`,
    ...(people.unread ? [`（読めない記録が ${people.unread} 件あります）`] : []),
  ].join("\n");
}
