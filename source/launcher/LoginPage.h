// The page the browser shows after the Discord login (author, 2027-01-01: the plain text one was on the list to fix).
// It is served once from this PC and asks nobody for anything: the logo is inside it, and the login key leaves the address bar.
#pragma once
#include "../Lang.h"
#include <string>

namespace MyClientLauncher {
// site/assets/logo-mark.png, 128 pixels, 64 colours
inline constexpr const char* LoginPageLogo =
    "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";

inline std::string LoginPage(bool done)
{
    const std::string title = done ? Lang::T("ログインできました", "You are logged in") : Lang::T("ログインできませんでした", "The login did not work");
    const std::string text = done ? Lang::T("このタブを閉じて、ランチャーに戻ってください。", "Close this tab and go back to the launcher.")
                                  : Lang::T("このタブを閉じて、ランチャーからもう一度ログインしてください。", "Close this tab and log in again from the launcher.");
    return std::string("<!doctype html><html lang=") + Lang::T("ja", "en") + "><meta charset=utf-8><meta name=viewport content=\"width=device-width\"><title>OriginX</title>"
        "<style>html{height:100%;background:#05070d}body{min-height:100%;margin:0;box-sizing:border-box;padding:24px;display:grid;place-content:center;"
        "justify-items:center;text-align:center;color:#eef3ff;font-family:'Yu Gothic UI','Hiragino Sans','Segoe UI',sans-serif}"
        "img{width:84px;margin-bottom:30px}h1{font-size:30px;margin:0 0 12px;line-height:1.4}p{font-size:17px;margin:0;color:#a9b6d3;line-height:1.7}</style>"
        "<img alt=OriginX src=\"data:image/png;base64," + LoginPageLogo + "\"><h1>" + title + "</h1><p>" + text + "</p>"
        "<script>history.replaceState(null,'','/')</script></html>";
}
}
