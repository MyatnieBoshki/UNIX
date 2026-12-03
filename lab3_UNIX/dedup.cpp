#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;
using Buffer = std::array<char, 65536>;

std::ifstream open_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open " + path.u8string());
    return input;
}

std::streamsize read_block(std::ifstream& input, Buffer& buffer) {
    input.read(buffer.data(), buffer.size());
    if (input.bad() || (input.fail() && !input.eof()))
        throw std::runtime_error("File read failed");
    return input.gcount();
}

std::uint64_t hash_file(const fs::path& path) {
    auto input = open_file(path);
    std::uint64_t hash = 14695981039346656037ULL; // FNV-1a, 64
    Buffer buffer;
    while (auto count = read_block(input, buffer)) {
        for (std::streamsize i = 0; i < count; ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= 1099511628211ULL;
        }
    }
    return hash;
}

bool same_contents(const fs::path& first, const fs::path& second) {
    auto a = open_file(first);
    auto b = open_file(second);
    Buffer left, right;
    for (;;) {
        auto count = read_block(a, left);
        if (count != read_block(b, right)) return false;
        if (count == 0) return true;
        if (std::memcmp(left.data(), right.data(), count) != 0) return false;
    }
}

bool replace_duplicate(const fs::path& original, const fs::path& duplicate) {
    fs::path temporary;
    std::error_code error;
    for (unsigned long long suffix = 0;; ++suffix) {
        temporary = duplicate.parent_path() / (".dedup-link-" + std::to_string(suffix));
        fs::create_hard_link(original, temporary, error);
        if (!error) break;
        if (error == std::errc::cross_device_link) return false;
        if (error != std::errc::file_exists)
            throw fs::filesystem_error("create hard link", original, temporary, error);
    }
    fs::rename(temporary, duplicate, error);
    if (error) {
        fs::remove(temporary);
        throw fs::filesystem_error("replace duplicate", duplicate, error);
    }
    return true;
}

bool should_skip(const fs::directory_entry& entry) {
#ifdef _WIN32
    auto attributes = GetFileAttributesW(entry.path().c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
        throw fs::filesystem_error("read attributes", entry.path(),
            std::error_code(GetLastError(), std::system_category()));
    return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return entry.is_symlink();
#endif
}

int run(const fs::path& root) {
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
        if (should_skip(*it)) it.disable_recursion_pending();
        else if (it->is_regular_file()) files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());

    std::map<std::uint64_t, std::vector<fs::path>> originals;
    std::size_t replaced = 0;
    bool failed = false;
    for (const auto& file : files) {
        try {
            auto hash = hash_file(file);
            std::cout << std::hex << std::setfill('0') << std::setw(16) << hash
                      << std::dec << "  " << file.u8string() << '\n';
            auto& candidates = originals[hash];
            bool matched = false;
            for (const auto& original : candidates) {
                if (fs::equivalent(original, file)) {
                    matched = true;
                    break;
                }
                if (same_contents(original, file) && replace_duplicate(original, file)) {
                    ++replaced;
                    matched = true;
                    break;
                }
            }
            if (!matched) candidates.push_back(file);
        } catch (const std::exception& e) {
            std::cerr << file.u8string() << ": " << e.what() << '\n';
            failed = true;
        }
    }
    std::cout << "Files: " << files.size() << ", replaced: " << replaced << '\n';
    return failed ? 1 : 0;
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc != 2) {
        std::cerr << "Usage: dedup DIRECTORY\n";
        return 2;
    }
    try {
        return run(argv[1]);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
