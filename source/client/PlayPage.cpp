// See PlayPage.h. The game hands every file its web engine (Coherent Gameface) asks for through one function, the same in
// all six versions (2026-12-28). Here the PLAY page gets our look on its way through, and our own pictures are answered.
// The files in the game's folder stay as they are; whatever goes wrong here ends in Minecraft's own page.
#include "PlayPage.h"

#include "../EarlyPack.h"
#include "GameRva.h"
#include "GameSymbols.h"
#include "Log.h"
#include "OwnHook.h"

#include "mc/external/gameface/cohtml/IAsyncResourceRequest.h"
#include "mc/external/gameface/cohtml/IAsyncResourceResponse.h"

#include "PlayAnswer.h"

#include <atomic>
#include <list>
#include <mutex>

namespace MyClientPlayPage {
namespace {
constexpr const char* AnswerSymbol = "MyClient::ResourceBroker::OnResourceRequest(request, response)";

std::mutex pagesLock;
std::list<PlayAnswer::Page> pages;   // on their way: each stays until the game has said Finish (one or two a session)
int pagesLogged = 0;
std::atomic<int> filesLogged{0};

bool HomeScreenOn() { return EarlyPack::Wanted(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA")); }

void Sweep()
{
    const std::lock_guard lock(pagesLock);
    for (auto it = pages.begin(); it != pages.end();) {
        if (!it->Done()) { ++it; continue; }
        if (++pagesLogged <= 6)
            MyClientLog::Get().info("PLAY screen (test380): the game's page was handed over {}.", it->Changed() ? "with the look in it" : "as it is (not the page we know)");
        it = pages.erase(it);
    }
}

MYCLIENT_INSTANCE_HOOK(PlayPageHook, MyClientHook::Priority::Normal, MyClientGame::Target(AnswerSymbol), void,
                       cohtml::IAsyncResourceRequest const* request, cohtml::IAsyncResourceResponse* response)
{
    cohtml::IAsyncResourceResponse* to = response;
    try {
        const char* url = request && response ? request->GetAbsoluteURL() : nullptr;
        if (url && std::strstr(url, PlayLook::kPath)) {
            const bool on = HomeScreenOn();
            if (PlayAnswer::Own(url, on, *response)) {
                if (filesLogged.fetch_add(1) < 3) MyClientLog::Get().info("PLAY screen (test380): the page asked for {} (Home Screen {}).", url, on ? "on" : "off");
                return;
            }
        } else if (url && PlayLook::IsPage(url)) {
            Sweep();
            const bool on = HomeScreenOn();
            const std::lock_guard lock(pagesLock);
            to = &pages.emplace_back(*response, on);
        }
    } catch (...) { to = response; }
    origin(request, to);
    if (to != response) Sweep();
}
} // namespace

void Install()
{
    if (const int result = PlayPageHook::hook(); result != 0)
        MyClientLog::Get().warn("PLAY screen: the game's own look stays (hook failed: {}).", result);
}
} // namespace MyClientPlayPage
