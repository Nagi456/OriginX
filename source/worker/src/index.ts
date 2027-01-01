// The OriginX Worker: the API paths below run here; every other path is the
// static site (wrangler.jsonc sends only these paths to the Worker first).

import { handleCapeLookup, handleCapeRegister } from "./capes";
import type { Ctx, Env } from "./env";
import { registerCommands } from "./discord";
import { handleFile } from "./files";
import { handleInteraction } from "./interactions";
import { expireSupporters, handleKofi } from "./kofi";
import { handleDownload, handlePublish, handlePublishRead } from "./publish";
import { handlePromote } from "./promote";
import { handleCallback, handleLauncherLogin, handleLogin } from "./oauth";
import { handleStatus } from "./status";
import { handlePass, handlePassKey } from "./pass";

// The secrets live in the dashboard. Until all three are there (and the
// signing key is long enough to be a key), the API stays closed instead of
// signing with an empty or guessable key.
function secretsReady(env: Env): boolean {
  return !!env.BOT_TOKEN && !!env.CLIENT_SECRET && typeof env.SIGNING_KEY === "string" && env.SIGNING_KEY.length >= 32;
}

const API_PATHS = /^\/(discord\/|login$|launcher\/|callback$|file\/|capes\/)/;

// What the static pages get from source/site/_headers, for the answers made here.
function guarded(response: Response): Response {
  response.headers.set("x-content-type-options", "nosniff");
  response.headers.set("referrer-policy", "strict-origin-when-cross-origin");
  response.headers.set("x-frame-options", "DENY");
  return response;
}

// Null: not one of ours, the static site answers.
async function route(request: Request, env: Env, ctx: Ctx): Promise<Response | null> {
  const { pathname } = new URL(request.url);
  const get = request.method === "GET" || request.method === "HEAD";
  // Release files work without the Discord secrets (publishing has its own key).
  if (get && pathname.startsWith("/dl/")) return handleDownload(request, env);
  if (request.method === "PUT" && pathname.startsWith("/publish/")) return handlePublish(request, env);
  if (request.method === "POST" && pathname === "/publish/promote") return handlePromote(request, env);
  if (get && pathname.startsWith("/publish/")) return handlePublishRead(request, env);
  // Ko-fi needs only the bot token and its own KOFI_TOKEN (checked inside).
  if (request.method === "POST" && pathname === "/kofi/webhook") {
    if (!env.BOT_TOKEN) return new Response("not ready", { status: 503 });
    return handleKofi(request, env, Date.now());
  }
  if (API_PATHS.test(pathname) && !secretsReady(env)) {
    console.error("the Worker's secrets are not set (BOT_TOKEN, CLIENT_SECRET, SIGNING_KEY of 32+ characters)");
    return new Response("OriginX のサーバーは準備中です。/ OriginX is not ready yet.", {
      status: 503,
      headers: { "content-type": "text/plain; charset=utf-8" },
    });
  }
  const now = Date.now();
  if (request.method === "POST" && pathname === "/discord/interactions") return handleInteraction(request, env, ctx, now);
  if (get && pathname === "/login") return handleLogin(request, env, now);
  if (get && pathname === "/launcher/login") return handleLauncherLogin(request, env, now);
  if (get && pathname === "/callback") return handleCallback(request, env, now, ctx);
  if (get && pathname === "/launcher/status") return handleStatus(request, env, now);
  if (request.method === "POST" && pathname === "/launcher/pass") return handlePass(request, env, now);
  if (get && pathname === "/launcher/pass-key") return handlePassKey(env);
  if (request.method === "POST" && pathname === "/capes/register") return handleCapeRegister(request, env, now);
  if (request.method === "POST" && pathname === "/capes/lookup") return handleCapeLookup(request, env, now);
  if (get && pathname.startsWith("/file/")) return handleFile(request, env, now);
  return null;
}

export default {
  async fetch(request: Request, env: Env, ctx: Ctx): Promise<Response> {
    try {
      const answer = await route(request, env, ctx);
      return answer ? guarded(answer) : await env.ASSETS.fetch(request);
    } catch (e) {
      console.error("unhandled error", new URL(request.url).pathname, e);
      return guarded(new Response("Something went wrong. / エラーが起きました。", {
        status: 500,
        headers: { "content-type": "text/plain; charset=utf-8" },
      }));
    }
  },

  // Hourly (wrangler.jsonc triggers): Ko-fi supporter days that ran out.
  async scheduled(_event: unknown, env: Env, ctx: Ctx): Promise<void> {
    if (!env.BOT_TOKEN) return;
    ctx.waitUntil(expireSupporters(env, Date.now()).then(() => undefined));
    // The slash commands, so a new one appears without saving the bot's address in Discord again.
    ctx.waitUntil(registerCommands(env).catch((e) => console.error("registering commands failed", e instanceof Error ? e.message : "")));
  },
};
