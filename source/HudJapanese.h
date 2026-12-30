#pragma once
// The HUD in Japanese (user, 2026-11-30): names, headings, buttons and choices stay English; what a row says about now
// (a state, an error) is shown in Japanese when the language setting is 日本語. There are no explanations (2026-12-17).
// Keys are the English text exactly as written in the code. Texts put together at run time use Lang::T instead.
// tests/test_menu_texts.py checks that every such text has its Japanese, and that no entry here is unused.
#include <string>
#include <string_view>

namespace HudJapanese {
struct Entry { std::wstring_view en, ja; };

inline constexpr Entry kEntries[] = {
    {L"Accepted an invite", L"招待を承認しました"},
    {L"An invite could not be read", L"読めない招待がありました"},
    {L"Applied", L"反映済み"},
    {L"Back when you leave", L"Hive を出ると戻ります"},
    {L"Both effects are off", L"どちらの効果もオフ"},
    {L"Changes cancelled", L"変更をやめました"},
    {L"Choose a file on the left", L"左からファイルを選んでください"},
    {L"Could not write the pack. Trying again", L"パックを書けませんでした。もう一度やってみます"},
    {L"Could not accept an invite", L"招待を承認できませんでした"},
    {L"Default textures", L"最初のテクスチャ"},
    {L"Empty line", L"行が空です"},
    {L"Getting ready", L"準備中"},
    {L"Hidden", L"非表示（← で表示）"},
    {L"Hold Alt on an item in your inventory or a chest", L"持ち物かチェストのアイテムの上で Alt を押す"},
    {L"Its rules forbid it. Back when you leave", L"ルールで禁止されています。サーバーを出ると使えます"},
    {L"Map save failed", L"地図を保存できませんでした"},
    {L"Minecraft's data folder was not found.", L"Minecraft のデータフォルダが見つかりません。"},
    {L"No .mcstructure files here", L"ここに .mcstructure ファイルがありません"},
    {L"No key set", L"キーが決まっていません"},
    {L"No reply (the server may ignore pings)", L"返事がありません（Ping に答えないサーバーもあります）"},
    {L"Not a .mcstructure file", L".mcstructure ファイルではありません"},
    {L"Not in a world", L"ワールドの外です"},
    {L"Not looking at a block", L"ブロックを見ていません"},
    {L"Not available on this game version yet", L"この版のマイクラではまだ使えません"},
    {L"Not on this version", L"この版では使えません"},
    {L"Not on this version of Minecraft yet", L"この版のマイクラではまだ使えません"},
    {L"Not sent", L"送れませんでした"},
    {L"Nothing with that name", L"その名前のものはありません"},
    {L"Nothing yet", L"まだありません"},
    {L"Off", L"オフ"},
    {L"Off (switch Optimization on)", L"オフ（Optimization をオンにすると動きます）"},
    {L"Off on The Hive (its rules)", L"The Hive では使えません（ルール）"},
    {L"Off on The Hive (its rules). Back when you leave", L"The Hive ではルールにより使えません。抜けると戻ります"},
    {L"Off, or no players saved", L"オフか、登録した人がいません"},
    {L"On", L"オン"},
    {L"On servers this works as Hold W", L"サーバーでは Hold W として動きます"},
    {L"Only on The Hive", L"The Hive でだけ動きます"},
    {L"Only the leader can queue", L"リーダーだけがキューに入れます"},
    {L"Paused (menu, loading or a hitch)", L"一時停止中（メニュー・読み込み・引っかかり）"},
    {L"Put .mcpack / .mcaddon / .zip files in the folder, then press Install all", L".mcpack / .mcaddon / .zip をフォルダに入れて、Install all を押してください"},
    {L"Put them in with Open folder", L"Open folder で開くフォルダーに入れてください"},
    {L"Ready", L"準備OK"},
    {L"Restart Minecraft to use this", L"使うには Minecraft を開き直してください"},
    {L"Running", L"動いています"},
    {L"Shown", L"表示中"},
    {L"Shows when you are in a world", L"ワールドに入ると表示します"},
    {L"Still sending the last line", L"前の行を送っているところです"},
    {L"Stopped after an error: restart the game to use it again", L"エラーで止まりました。ゲームを再起動してください"},
    {L"Switch Textures on first", L"先に Textures をオンにしてください"},
    {L"The file cannot be read", L"ファイルを読めません"},
    {L"The file is damaged", L"ファイルが壊れています"},
    {L"The game could not send it", L"ゲームが送れませんでした"},
    {L"The game is not connected", L"ゲームにつながっていません"},
    {L"The inbox is empty. Put .mcpack / .mcaddon / .zip files in it first", L"フォルダが空です。.mcpack / .mcaddon / .zip を入れてください"},
    {L"The list is full: delete or update a preset.", L"いっぱいです。どれかを消すか、上書きしてください。"},
    {L"This Minecraft version cannot do it", L"このバージョンの Minecraft では使えません"},
    {L"Too big (16 MB, 256 a side, 1,000,000 cells at most)", L"大きすぎます（16 MB・1 辺 256・100 万マスまで）"},
    {L"Too big to show at once: only the nearest part", L"大きすぎるので、近い部分だけ表示"},
    {L"Type a name first.", L"先に名前を入れてください。"},
    {L"Unavailable for now: Hive's stats API needs a key", L"今は使えません：Hive の戦績 API にキーが必要になりました"},
    {L"Unavailable on this PC", L"このパソコンでは使えません"},
    {L"Updated from Minecraft's settings", L"Minecraft の設定から読み直しました"},
    {L"Waiting (join a server)", L"サーバーに入ると動きます"},
    {L"Waiting (join a world)", L"ワールドに入ると動きます"},
    {L"Waiting (look at a block)", L"ブロックを見ると動きます"},
    {L"Waiting (switch to third person)", L"三人称にすると動きます"},
    {L"Waiting for an invite", L"招待を待っています"},
    {L"Waiting for the game", L"ゲームを待っています"},
    {L"You have everything", L"全部揃っています"},
};

// The Japanese text for `en`, or `en` itself when there is none.
inline std::wstring_view Find(std::wstring_view en)
{
    for (const Entry& e : kEntries)
        if (e.en == en) return e.ja;
    return en;
}
// What to show for a text: Japanese when the setting is 日本語 and it has a translation.
inline std::wstring Note(std::wstring_view en, bool japanese)
{
    return std::wstring(japanese ? Find(en) : en);
}
}  // namespace HudJapanese
