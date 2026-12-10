#pragma once

#include <QString>

/// A read-only observation of one caller-selected application bundle. Empty
/// version means that its path, identity or semantic version was not trusted.
struct NativeInstalledProduct final { QString version; bool running = false; };

/// Inspect the named macOS bundle and its running applications without opening
/// or terminating them. The caller owns the absolute path and expected ID.
[[nodiscard]] NativeInstalledProduct inspectNativeInstalledProduct(const QString &path, const QString &bundleId);
