#include "KeyBox.h"
#include <cassert>
#include <cstdio>

int main()
{
    // Base64 as everywhere else, so that the box is plain text in account.json.
    assert(KeyBox::Text("") == "" && KeyBox::Text("f") == "Zg==" && KeyBox::Text("fo") == "Zm8=" && KeyBox::Text("foobar") == "Zm9vYmFy");
    std::string all;
    for (int i = 0; i < 256; ++i) all += char(i);
    for (size_t n = 0; n <= all.size(); ++n) assert(KeyBox::Bytes(KeyBox::Text(all.substr(0, n))) == all.substr(0, n));
    for (const char* bad : {"Z", "Zg=", "Zg===", "Z===", "Zm9v!mFy", "Zg==Zg==", "=Zg=", "Zh=="}) assert(KeyBox::Bytes(bad).empty());
#ifdef _WIN32
    const std::string key = "v1.payload.signature";
    const std::string box = KeyBox::Seal(key);
    assert(!box.empty() && box.find("payload") == std::string::npos && KeyBox::Bytes(box).find(key) == std::string::npos);
    assert(KeyBox::Open(box) == key);
    assert(KeyBox::Open(box.substr(0, box.size() / 2)).empty() && KeyBox::Open("Zm9vYmFy").empty() && KeyBox::Open("").empty());
#else
    assert(KeyBox::Seal("x").empty() && KeyBox::Open("Zm9v").empty());   // Windows only
#endif
    std::puts("key box ok");
}
