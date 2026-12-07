#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace ii::runtime { class EventLoop; }
namespace ii::network { class Http; }

// The caller owns the output, cancellation state and callbacks for the full
// call. Only the supplied consumer may publish received bytes; the transfer
// itself neither chooses a path nor starts the operating-system installer.
struct InstallerTransferRequest final {
    std::string url;
    std::uint64_t expectedBytes = 0;
    std::function<bool()> cancelled;
    std::function<bool(std::string_view)> consume;
    std::function<void(std::uint64_t, std::uint64_t)> progress;
};

enum class InstallerTransferError { none, cancelled, startFailed, transferFailed, writeFailed };

// An explicit transfer result never implies that a package passed its hash,
// signature or identity checks, or that an installer has been launched.
struct InstallerTransferResult final {
    InstallerTransferError error = InstallerTransferError::none;
    std::uint64_t receivedBytes = 0;
    std::string detail;
};

// The caller supplies an idle client bound to this loop and controls both
// lifetimes. Runs serially on the caller's worker thread; callbacks are not
// retained on return. An exact-size HTTP 200 is required and redirects are
// disabled. Cancellation is cooperative and checked before and during body
// delivery. URL authorization and package verification belong to the caller.
[[nodiscard]] InstallerTransferResult runInstallerTransfer(ii::runtime::EventLoop &loop,
    ii::network::Http &client, const InstallerTransferRequest &request);
