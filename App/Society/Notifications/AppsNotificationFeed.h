#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace society::notifications {

/// One visible notification. The id is unique for the lifetime of a feed so a
/// keyed list can dismiss the exact row the user selected.
struct AppsNotificationEntry final {
    std::string id, source, message;
    friend bool operator==(const AppsNotificationEntry &, const AppsNotificationEntry &) = default;
};

/// A value snapshot of one catalogue product. It carries no install authority.
struct AppsProductObservation final {
    std::string id, name, status;
    bool installed = false, updateAvailable = false;
};

/// The license result a local broker or account service reported for a product.
enum class AppsLicenseState { unknown, licensed, notOwned, unavailable };

/// Derives user-facing notifications from local Society events: installation,
/// removal, update offers, failed operations, sign-out and license changes.
/// It performs no I/O and owns no platform object; the owner serializes calls.
/// Every observe method returns true when the visible list changed.
class AppsNotificationFeed final {
public:
    static constexpr std::size_t capacity = 50;

    [[nodiscard]] const std::vector<AppsNotificationEntry> &entries() const noexcept { return entries_; }

    /// The first snapshot only establishes a baseline so that apps already on
    /// the device do not produce installation notices; an update offer that is
    /// already present is still reported once.
    bool observeCatalogue(const std::vector<AppsProductObservation> &products) {
        bool changed = false;
        std::unordered_map<std::string, Product> next;
        for (const auto &product : products) {
            if (product.id.empty()) continue;
            const auto name = product.name.empty() ? product.id : product.name;
            const auto previous = products_.find(product.id);
            const bool known = baseline_ && previous != products_.end();
            if (known && product.installed && !previous->second.installed)
                changed |= push(name, name + " was installed on this device.");
            else if (known && !product.installed && previous->second.installed)
                changed |= push(name, name + " was removed from this device.");
            if (product.updateAvailable &&
                (previous == products_.end() || !previous->second.updateAvailable || previous->second.status != product.status))
                changed |= push(name, product.status.empty() ? "An update is available." : product.status + ".");
            next[product.id] = {product.installed, product.updateAvailable, product.status};
        }
        products_ = std::move(next);
        baseline_ = true;
        return changed;
    }

    /// A failed install, update or launch. Empty messages carry no information.
    bool observeFailure(const std::string &source, const std::string &message) {
        if (message.empty()) return false;
        return push(source.empty() ? "Society" : source, message);
    }

    /// Only the transition from a signed-in session to signed-out is reported;
    /// a service that is not ready yet has no meaningful session state.
    bool observeAccount(bool ready, bool authenticated) {
        if (!ready) return false;
        const bool signedOut = authenticated_ && !authenticated;
        authenticated_ = authenticated;
        return signedOut && push("Society account", "You signed out. Sign in to Society to use licensed apps.");
    }

    /// Reports a license state once per change. Unknown never notifies.
    bool observeLicense(const std::string &source, const std::string &productId, AppsLicenseState state) {
        auto &previous = licenses_[productId];
        if (previous == state || state == AppsLicenseState::unknown) { previous = state; return false; }
        const auto before = previous;
        previous = state;
        const auto name = source.empty() ? productId : source;
        switch (state) {
        case AppsLicenseState::licensed:
            // A first successful check is the expected state, not news.
            return before != AppsLicenseState::unknown && push(name, "Your " + name + " license is active.");
        case AppsLicenseState::notOwned:
            return push(name, "This Society account has no " + name + " license.");
        case AppsLicenseState::unavailable:
            return push(name, "The " + name + " license could not be checked. Try again later.");
        case AppsLicenseState::unknown: break;
        }
        return false;
    }

    bool dismiss(const std::string &id) {
        const auto found = std::find_if(entries_.begin(), entries_.end(), [&](const auto &entry) { return entry.id == id; });
        if (found == entries_.end()) return false;
        entries_.erase(found);
        return true;
    }

    bool clear() {
        if (entries_.empty()) return false;
        entries_.clear();
        return true;
    }

private:
    struct Product final {
        bool installed = false, updateAvailable = false;
        std::string status;
    };

    // Newest first. A message that is still visible is not repeated.
    bool push(std::string source, std::string message) {
        if (std::any_of(entries_.begin(), entries_.end(), [&](const auto &entry) {
                return entry.source == source && entry.message == message; }))
            return false;
        entries_.insert(entries_.begin(), {"n" + std::to_string(++next_), std::move(source), std::move(message)});
        if (entries_.size() > capacity) entries_.resize(capacity);
        return true;
    }

    std::vector<AppsNotificationEntry> entries_;
    std::unordered_map<std::string, Product> products_;
    std::unordered_map<std::string, AppsLicenseState> licenses_;
    bool baseline_ = false, authenticated_ = false;
    unsigned long long next_ = 0;
};

} // namespace society::notifications
