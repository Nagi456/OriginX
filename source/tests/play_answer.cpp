// client/PlayAnswer.h: between the game and its web engine, one request at a time.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// The engine's interface, as in the SDK (mc/external/gameface/cohtml/IAsyncResourceResponse.h, the same in all six versions).
namespace cohtml {
class DataBuffer;
class IAsyncResourceResponse {
public:
    enum class Status : int { Success = 0, Failure = 1 };
    struct UserImageData { int x; };
    virtual ~IAsyncResourceResponse() = default;
    virtual void* GetSpace(uint64_t) = 0;
    virtual void ReceiveUserImage(UserImageData const&) = 0;
    virtual void ReceiveOptimizedData(DataBuffer const*) = 0;
    virtual void SignalProgress() = 0;
    virtual void SetStatus(unsigned short) = 0;
    virtual void SetResponseURL(char const*) = 0;
    virtual void SetHeader(char const*, char const*) = 0;
    virtual void Finish(Status) = 0;
};
} // namespace cohtml
#include "../client/PlayAnswer.h"

using cohtml::IAsyncResourceResponse;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); return 1; } } while (0)

struct Engine final : IAsyncResourceResponse {   // what the engine gets
    std::string space, calls;
    bool full = false;
    int status = 0, finished = 0, result = -1;
    void* GetSpace(uint64_t n) override { calls += "G"; if (full) return nullptr; space.assign(static_cast<size_t>(n), '?'); return space.data(); }
    void ReceiveUserImage(UserImageData const&) override { calls += "U"; }
    void ReceiveOptimizedData(cohtml::DataBuffer const*) override { calls += "O"; }
    void SignalProgress() override { calls += "P"; }
    void SetStatus(unsigned short s) override { calls += "S"; status = s; }
    void SetResponseURL(char const*) override { calls += "R"; }
    void SetHeader(char const*, char const*) override { calls += "H"; }
    void Finish(Status s) override { calls += "F"; ++finished; result = static_cast<int>(s); }
};

static const std::string kPage = "<!doctype html><html><head><script defer=\"defer\" src=\"/hbui/index-1.js\"></script></head><body><div id=\"root\"></div></body></html>";
static void GameAnswers(IAsyncResourceResponse* to, const std::string& bytes, unsigned short status = 200, bool ok = true)
{
    std::memcpy(to->GetSpace(bytes.size()), bytes.data(), bytes.size());
    to->SetStatus(status);
    to->Finish(ok ? IAsyncResourceResponse::Status::Success : IAsyncResourceResponse::Status::Failure);
}

int main()
{
    {   // the page: the game's own bytes with ours in them, handed over once
        Engine engine;
        PlayAnswer::Page page(engine, true);
        CHECK(!page.Done());
        GameAnswers(&page, kPage);
        CHECK(page.Done() && page.Changed());
        CHECK(engine.space == PlayLook::Insert(kPage, true) && engine.space != kPage);
        CHECK(engine.calls == "GSF" && engine.status == 200 && engine.finished == 1 && engine.result == 0);
        page.Finish(IAsyncResourceResponse::Status::Success);   // never twice
        CHECK(engine.finished == 1);
    }
    {   // a page that is not the one we know goes through as it is
        Engine engine;
        PlayAnswer::Page page(engine, true);
        GameAnswers(&page, "<html>something else</html>");
        CHECK(engine.space == "<html>something else</html>" && !page.Changed() && engine.result == 0);
    }
    {   // a failure, an empty answer and a part of a file stay what they are
        Engine a, b, c;
        PlayAnswer::Page fails(a, true), empty(b, true), part(c, true);
        fails.Finish(IAsyncResourceResponse::Status::Failure);
        CHECK(a.calls == "F" && a.result == 1 && !fails.Changed());
        empty.SetStatus(200);
        empty.Finish(IAsyncResourceResponse::Status::Success);
        CHECK(b.calls == "SF" && b.result == 0);
        GameAnswers(&part, kPage, 206);
        CHECK(c.space == kPage && c.status == 206 && !part.Changed());
    }
    {   // no room for the longer page: the engine is told that it failed, nothing is written
        Engine engine;
        engine.full = true;
        PlayAnswer::Page page(engine, true);
        GameAnswers(&page, kPage);
        CHECK(engine.finished == 1 && engine.result == 1 && !page.Changed());
    }
    {   // everything else the game may say is passed on
        Engine engine;
        PlayAnswer::Page page(engine, false);
        page.SetHeader("a", "b"); page.SetResponseURL("x"); page.SignalProgress(); page.ReceiveOptimizedData(nullptr); page.ReceiveUserImage({});
        CHECK(engine.calls == "HRPOU");
    }
    {   // two pieces become one page
        Engine engine;
        PlayAnswer::Page page(engine, true);
        char* first = static_cast<char*>(page.GetSpace(20));
        char* second = static_cast<char*>(page.GetSpace(kPage.size() - 20));
        std::memcpy(second, kPage.data() + 20, kPage.size() - 20);
        std::memcpy(first, kPage.data(), 20);
        page.Finish(IAsyncResourceResponse::Status::Success);
        CHECK(engine.space == PlayLook::Insert(kPage, true));
    }
    {   // our own files
        Engine on, off, none, other;
        CHECK(PlayAnswer::Own("ui://./hbui/originx/play.png", true, on));
        CHECK(on.space == PlayLook::OwnFile("/hbui/originx/play.png", true)->bytes && on.calls == "GSF" && on.status == 200 && on.result == 0);
        CHECK(PlayAnswer::Own("ui://./hbui/originx/state-3.png", false, off) && off.space == PlayLook::OwnFile("/hbui/originx/state-1.png", false)->bytes);
        CHECK(PlayAnswer::Own("ui://./hbui/originx/nothing.png", true, none) && none.calls == "SF" && none.status == 404 && none.result == 1);
        CHECK(!PlayAnswer::Own("ui://./hbui/index.html", true, other) && other.calls.empty());
        CHECK(!PlayAnswer::Own(nullptr, true, other) && other.calls.empty());
    }
    std::puts("OK");
    return 0;
}
