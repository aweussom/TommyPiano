#include "window.hpp"
#include <cstdio>

// Generate the shared artwork for the macOS bundles.
int main() {
    Gdiplus::GdiplusStartupInput config;
    ULONG_PTR token{};
    if (Gdiplus::GdiplusStartup(&token, &config, nullptr) != Gdiplus::Ok) return 1;
    int result = 0;
    try {
        studio::png(*studio::plate(), L"build-plugins/plate.png");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        result = 1;
    }
    Gdiplus::GdiplusShutdown(token);
    return result;
}
