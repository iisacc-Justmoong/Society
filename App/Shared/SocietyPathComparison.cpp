#include "SocietyPathComparison.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace society::uninstall {
namespace {
bool componentEqual(const std::filesystem::path &a, const std::filesystem::path &b) {
#if defined(_WIN32)
    const auto &left = a.native(), &right = b.native();
    return ::CompareStringOrdinal(left.c_str(), static_cast<int>(left.size()),
                                  right.c_str(), static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
#elif defined(__APPLE__)
    const auto leftBytes = a.native(), rightBytes = b.native();
    const auto left = CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, leftBytes.c_str());
    const auto right = CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, rightBytes.c_str());
    // An unrepresentable name cannot safely prove disjointness.
    if (!left || !right) { if (left) CFRelease(left); if (right) CFRelease(right); return true; }
    const bool equal = CFStringCompare(left, right, kCFCompareCaseInsensitive | kCFCompareNonliteral) == kCFCompareEqualTo;
    CFRelease(left); CFRelease(right);
    return equal;
#else
    const auto &left = a.native(), &right = b.native();
    if (left == right) return true;
    // Linux also mounts case-insensitive filesystems. When a non-ASCII name
    // cannot be folded with filesystem-specific rules, conservatively treat
    // the component as potentially equal instead of proving disjointness.
    for (const unsigned char c : left) if (c >= 0x80) return true;
    for (const unsigned char c : right) if (c >= 0x80) return true;
    if (left.size() != right.size()) return false;
    for (std::size_t i = 0; i < left.size(); ++i) {
        const auto fold = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a' - 'A')) : c; };
        if (fold(static_cast<unsigned char>(left[i])) != fold(static_cast<unsigned char>(right[i]))) return false;
    }
    return true;
#endif
}
}

bool pathPrefix(const std::filesystem::path &parent, const std::filesystem::path &child) {
    auto p = parent.begin(), c = child.begin();
    for (; p != parent.end() && c != child.end(); ++p, ++c) if (!componentEqual(*p, *c)) return false;
    return p == parent.end();
}
bool pathsOverlap(const std::filesystem::path &a, const std::filesystem::path &b) {
    return pathPrefix(a, b) || pathPrefix(b, a);
}

} // namespace society::uninstall
