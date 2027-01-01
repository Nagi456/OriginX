// POST /discord/interactions: Discord sends slash commands and button presses
// here. /setup-verify posts the verify button; the button gives the member role.

import type { Ctx, Env } from "./env";
import { verifyDiscord } from "./crypto";
import { DiscordError, addRole, registerCommands } from "./discord";
import { answerRequest, pcCommand } from "./pass";
import { statsText } from "./stats";

const PING = 1;
const COMMAND = 2;
const BUTTON = 3;
const PONG = 1;
const MESSAGE = 4;
const UPDATE_MESSAGE = 7;
const ONLY_YOU = 64;
const ADMINISTRATOR = 1n << 3n;

interface Interaction {
  type: number;
  channel_id?: string;
  data?: { name?: string; custom_id?: string; options?: Array<{ name: string; options?: Array<{ name: string; value?: unknown }> }> };
  member?: { roles?: string[]; permissions?: string; user?: { id: string } };
}

function reply(data: Record<string, unknown>): Response {
  return Response.json({ type: MESSAGE, data });
}

function privateReply(content: string): Response {
  return reply({ content, flags: ONLY_YOU });
}

function isAdmin(permissions: string | undefined): boolean {
  try {
    return (BigInt(permissions ?? "0") & ADMINISTRATOR) !== 0n;
  } catch {
    return false;
  }
}

async function verify(env: Env, interaction: Interaction): Promise<Response> {
  const download = `${env.SITE_URL}/download/`;
  const userId = interaction.member?.user?.id;
  if (!userId) return privateReply("この中のサーバーで押してください。/ Please use this inside the server.");
  if (interaction.member?.roles?.includes(env.MEMBER_ROLE_ID)) {
    return privateReply(`もう認証済みです。/ You are already verified.\n${download}`);
  }
  let added = false;
  try {
    added = await addRole(env, userId, env.MEMBER_ROLE_ID, false);
  } catch (e) {
    console.error("verify: adding the role failed", userId, e);
  }
  if (!added) {
    console.error("verify: the bot could not give the member role to", userId);
    return privateReply("認証できませんでした。サーバーの管理者に連絡してください。/ Verification failed. Please contact a server admin.");
  }
  return privateReply(`認証しました。サイトからダウンロードできます。/ Verified. You can now download OriginX.\n${download}`);
}

export async function handleInteraction(request: Request, env: Env, ctx: Ctx, now: number): Promise<Response> {
  const body = await request.text();
  const ok = await verifyDiscord(
    env.PUBLIC_KEY,
    request.headers.get("x-signature-ed25519"),
    request.headers.get("x-signature-timestamp"),
    body,
    now,
  );
  if (!ok) return new Response("invalid request signature", { status: 401 });

  let interaction: Interaction;
  try {
    interaction = JSON.parse(body);
  } catch {
    return new Response("bad request", { status: 400 });
  }

  if (interaction.type === PING) {
    // Discord pings when the Interactions Endpoint URL is saved; that is when
    // the /setup-verify command gets registered.
    ctx.waitUntil(registerCommands(env).catch((e: DiscordError) => console.error("registering commands failed", e)));
    return Response.json({ type: PONG });
  }

  if (interaction.type === COMMAND && interaction.data?.name === "setup-verify") {
    if (!isAdmin(interaction.member?.permissions)) {
      return privateReply("管理者だけが使えます。/ Only administrators can use this.");
    }
    return reply({
      content: "OriginX を使うには、下のボタンで認証してください。\nPress the button below to verify and use OriginX.",
      components: [{ type: 1, components: [{ type: 2, style: 3, custom_id: "originx-verify", label: "認証する / Verify" }] }],
    });
  }

  if (interaction.type === COMMAND && interaction.data?.name === "stats") {
    if (!isAdmin(interaction.member?.permissions)) return privateReply("管理者だけが使えます。/ Only administrators can use this.");
    try {
      return privateReply(await statsText(env, now));
    } catch (e) {
      console.error("/stats failed", e instanceof Error ? e.message : "");
      return privateReply("記録を読めませんでした。少し待ってからもう一度お試しください。");
    }
  }

  // New PCs (pass.ts): the author's buttons in the approval channel, and /pc.
  if (interaction.type === COMMAND && interaction.data?.name === "pc") {
    if (!isAdmin(interaction.member?.permissions)) return privateReply("管理者だけが使えます。/ Only administrators can use this.");
    const sub = interaction.data.options?.[0];
    const value = (name: string) => sub?.options?.find((o) => o.name === name)?.value;
    try {
      return privateReply(await pcCommand(env, sub?.name ?? "", String(value("user") ?? ""), value("count") as number | undefined));
    } catch (e) {
      console.error("/pc failed", e instanceof Error ? e.message : "");
      return privateReply("記録を読めませんでした。少し待ってからもう一度お試しください。");
    }
  }
  if (interaction.type === BUTTON && interaction.data?.custom_id?.startsWith("pc:")) {
    if (!isAdmin(interaction.member?.permissions) || !env.APPROVAL_CHANNEL_ID || interaction.channel_id !== env.APPROVAL_CHANNEL_ID)
      return privateReply("管理者だけが使えます。/ Only administrators can use this.");
    try {
      const done = await answerRequest(env, interaction.data.custom_id);
      if (done) return Response.json({ type: UPDATE_MESSAGE, data: { content: done, components: [], allowed_mentions: { parse: [] } } });
    } catch (e) {
      console.error("approval failed", e instanceof Error ? e.message : "");
      return privateReply("記録できませんでした。もう一度押してください。");
    }
  }

  if (interaction.type === BUTTON && interaction.data?.custom_id === "originx-verify") {
    return verify(env, interaction);
  }

  return new Response("unknown interaction", { status: 400 });
}
