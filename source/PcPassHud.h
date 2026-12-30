#pragma once
// The HUD's side of "one PC per account" (PcPass.h): without a pass for this PC it does not start, and while it runs it
// asks for a new one every hour, so the 7 days always count from the last time this PC was online.
#include "HudRelease.h"
#include "Lang.h"
#include "PcPassWin.h"
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace PcPassHud {

inline std::atomic<int> stopFor{-1};   // a PcPass::Check once the HUD must close, -1 = go on

inline std::wstring Reason(PcPass::Check check)
{
    using PcPass::Check;
    switch (check) {
    case Check::ClockBack: return Lang::T(L"PC の時計が正しくありません。Windows の時刻を合わせて、OriginX のランチャーから起動してください。", L"This PC's clock is wrong. Set the Windows time and start OriginX from its launcher.");
    case Check::Channel: return Lang::T(L"この版は、この PC ではまだ使えません。先行版・テスト版は、PC の確認が終わると使えます。", L"This version cannot be used on this PC yet. Early and test versions work once the PC is approved.");
    case Check::OtherPc: return Lang::T(L"OriginX は、この PC では使えません。ランチャーから起動して確認してください。", L"OriginX cannot be used on this PC. Start it from the launcher to see why.");
    default: return Lang::T(L"この PC で使えるか確認できませんでした。インターネットにつないで、OriginX のランチャーを最新にしてから、ランチャーで起動してください。", L"Could not check that this PC may use OriginX. Connect to the internet, update the OriginX launcher and start it from there.");
    }
}
inline void Tell(PcPass::Check check)
{
    MessageBoxW(nullptr, Reason(check).c_str(), L"OriginX", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
}

inline void KeepFresh()
{
    static bool started = false;
    if (started) return;
    started = true;
    std::thread([] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::hours(1));
            PcPass::Pc pc;
            const std::string token = CapeClient::ReadToken(PcPass::EnvFolder(L"LOCALAPPDATA") / L"MyClient" / L"account.json");
            if (!token.empty() && PcPass::LoadPc(pc)) {
                const auto answer = PcPass::Ask(pc, token, "ask");
                if (PcPass::Refuses(answer.state)) { stopFor = static_cast<int>(PcPass::Check::OtherPc); return; }
            }
            const PcPass::Check check = PcPass::CheckSaved(MYCLIENT_RELEASE);
            if (check != PcPass::Check::Ok) { stopFor = static_cast<int>(check); return; }
        }
    }).detach();
}

} // namespace PcPassHud
