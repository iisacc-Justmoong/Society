#pragma once

#include <memory>

class QLocalSocket;

namespace society::local {

/// Adopt an owned, connected Unix-domain stream descriptor into a QLocalSocket
/// on the calling thread. The input descriptor is consumed on success and
/// failure; the returned socket owns a separate close-on-exec descriptor.
/// Invalid, unconnected or non-local descriptors fail without granting access.
[[nodiscard]] std::unique_ptr<QLocalSocket> adoptConnectedSocket(int descriptor);

}
