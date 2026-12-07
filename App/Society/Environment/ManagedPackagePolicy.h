#pragma once

#include <QByteArray>
#include <QString>

// Inspect only an already expanded, caller-owned package directory. The caller
// must first validate the original package's size, digest, signer and product
// identity, and must retain the directory for this synchronous call. Empty
// output means the package is compatible with unattended system installation;
// a nonempty result means the host must not start the privileged operation.
// Symlinks, scripts, license screens, non-system destinations and restart
// requirements are rejected rather than silently bypassing their semantics.
[[nodiscard]] QString validateManagedPackageLayout(const QString &expandedRoot);

// Validate the bounded pkgutil payload listing against the selected product's
// one app bundle. The caller owns the bytes; paths outside that bundle,
// traversal, absolute paths and unexpected top-level AppleDouble entries fail.
// This pure check performs no filesystem or process access.
[[nodiscard]] bool validateManagedPayloadListing(const QByteArray &listing, const QString &productName);
