#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace society::uninstall {

/// Shared leases allow Society and its daemon to coexist. An exclusive lease
/// blocks both kinds of process and is reserved for the uninstall coordinator.
enum class GateMode { Shared, Exclusive };

/// Owns an operating-system lock and any parent handles required to keep the
/// gate path stable. It is movable, never copyable, and releases on destruction.
/// The caller must retain it across the entire operation it is protecting.
class GateLease final {
public:
    GateLease() = default;
    explicit GateLease(std::vector<std::intptr_t> handles);
    ~GateLease();
    GateLease(const GateLease &) = delete;
    GateLease &operator=(const GateLease &) = delete;
    GateLease(GateLease &&) noexcept;
    GateLease &operator=(GateLease &&) noexcept;
private:
    std::vector<std::intptr_t> handles_;
};

/// A failed acquisition never grants a lease. The error is safe for local
/// diagnostics and does not include private path contents.
struct GateResult final {
    bool ok = false;
    std::string error;
    GateLease lease;
};

/// Acquires one nonblocking, same-user lifecycle lease at an explicit path.
/// The existing parent must be private and must not traverse links or Windows
/// reparse points. No process is launched or stopped by this operation.
class LifecycleGate final {
public:
    explicit LifecycleGate(std::filesystem::path lockPath);
    [[nodiscard]] GateResult execute(GateMode) const;
private:
    std::filesystem::path lockPath_;
};

} // namespace society::uninstall
