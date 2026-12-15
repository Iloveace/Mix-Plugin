#pragma once
#include <string>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#include <windows.h>
inline std::string stem_utf8(const wchar_t* text) {
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, nullptr, 0, nullptr, nullptr);
    if (count <= 0) throw std::runtime_error("Invalid Windows command-line argument");
    std::string result(static_cast<std::size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, result.data(), count, nullptr, nullptr);
    result.pop_back();
    return result;
}
#define STEM_MAIN(entry) \
    int wmain(int argc, wchar_t** argv) { \
        std::vector<std::string> strings; \
        for (int i = 0; i < argc; ++i) strings.push_back(stem_utf8(argv[i])); \
        std::vector<char*> args; \
        for (auto& item : strings) args.push_back(item.data()); \
        args.push_back(nullptr); \
        return entry(argc, args.data()); \
    }
#else
#define STEM_MAIN(entry) int main(int argc, char** argv) { return entry(argc, argv); }
#endif
