#pragma once

#include <string>
#include <string_view>

namespace society::windows {
/// Current-user package state. The application ID is present only when the
/// operating system reports one unambiguous application in the named family.
struct StoreObservation final {
    enum class State { unavailable, absent, installed };
    State state = State::unavailable;
    std::wstring applicationId;
};

/// Query Windows without launching or changing a package. The caller owns the
/// family; an inaccessible package database is reported as unavailable.
[[nodiscard]] StoreObservation observeStorePackage(std::wstring_view family);

/// Requery a family and ask Windows to activate its sole identified application.
/// Success reports OS acceptance, not proof that the app is ready for use.
[[nodiscard]] bool activateStorePackage(std::wstring_view family);
} // namespace society::windows
