#pragma once

#include <QString>

namespace society::backend {
// Select a local Society daemon from an explicit application directory.
// The caller owns the path and starts the process; this function only reads
// filesystem metadata and returns an empty string when no executable exists.
// `windows` describes the target distribution and is independent of the host
// compiling a test. No network, account, or process state is accessed.
[[nodiscard]] QString serviceExecutable(const QString &applicationDirectory, bool windows);
}
