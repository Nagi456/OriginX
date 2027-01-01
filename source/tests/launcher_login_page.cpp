// The browser page after the Discord login: whole, in the launcher's language, and asking no other site for anything.
#undef NDEBUG
#include "../launcher/LoginPage.h"
#include <cassert>
#include <cstdio>
#include <fstream>
int main(int argc, char** argv)
{
    using MyClientLauncher::LoginPage;
    for (const auto id : {Lang::Id::Ja, Lang::Id::En})
        for (const bool done : {true, false})
        {
            Lang::Current() = id;
            const std::string page = LoginPage(done), name = std::string(id == Lang::Id::Ja ? "ja" : "en") + (done ? "-ok" : "-no");
            assert(page.find("http:") == std::string::npos && page.find("https:") == std::string::npos);
            assert(page.find("history.replaceState") != std::string::npos);   // the key is in the address the browser came with
            assert(page.find("data:image/png;base64,iVBOR") != std::string::npos);
            assert((page.find("ランチャー") != std::string::npos) == (id == Lang::Id::Ja));
            if (argc > 1) std::ofstream(std::string(argv[1]) + "/" + name + ".html") << page;
        }
    std::puts("ok launcher_login_page");
}
