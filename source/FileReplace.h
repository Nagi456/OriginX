#pragma once
// Writing a file the game may be reading at that very moment (its pack list, the pictures of OriginX's packs): a picture it
// cannot read is drawn pink, and an empty list is a start without packs. A file that holds `data` already is left alone, and
// another one takes its place in one step: a reader sees all of the old or all of the new.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>

namespace FileReplace {
namespace fs = std::filesystem;

inline bool Same(const fs::path& path, const std::string& data)
{
    std::error_code ec;
    if (fs::file_size(path, ec) != data.size() || ec) return false;
    std::ifstream in(path, std::ios::binary);
    return in && std::string(std::istreambuf_iterator<char>(in), {}) == data;
}

inline bool Write(const fs::path& path, const std::string& data)
{
    std::error_code ec;
    if (Same(path, data)) return true;
    fs::create_directories(path.parent_path(), ec);
    fs::path part = path;
    part += ".tmp";
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    if (out) {
        // Windows refuses while the old file is open somewhere; a read of one of these takes a moment.
        for (int tries = 0; tries < 8; ++tries) {
            if (tries) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            fs::rename(part, path, ec);
            if (!ec) return true;
            if (fs::is_directory(path, ec)) break;
        }
    }
    fs::remove(part, ec);
    return false;
}

}  // namespace FileReplace
