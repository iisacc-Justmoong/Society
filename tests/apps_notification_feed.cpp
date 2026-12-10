#include "Society/Notifications/AppsNotificationFeed.h"

#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    using society::notifications::AppsLicenseState;
    using society::notifications::AppsNotificationFeed;
    using society::notifications::AppsProductObservation;

    AppsNotificationFeed feed;
    std::vector<AppsProductObservation> products{{"congregation", "Congregation", "Installed", true, false},
                                                 {"dreamscapes", "Dreamscapes", "Update 0.2.1 available", true, true}};
    check(feed.observeCatalogue(products) && feed.entries().size() == 1,
          "the startup baseline reports an existing update offer but not existing installations");
    products[0].installed = false;
    check(feed.observeCatalogue(products) && feed.entries().front().message == "Congregation was removed from this device.",
          "an observed removal is reported");
    check(!feed.observeCatalogue(products), "an unchanged snapshot reports nothing");
    products[1].status = "Update 0.2.2 available";
    check(feed.observeCatalogue(products) && feed.entries().front().message == "Update 0.2.2 available.",
          "a newer offered version is reported again");

    check(!feed.observeFailure("Dreamscapes", ""), "an empty failure message is ignored");
    check(feed.observeFailure("", "Something failed.") && feed.entries().front().source == "Society",
          "a failure without a product is attributed to Society");
    check(!feed.observeFailure("", "Something failed."), "a visible identical failure is not repeated");

    check(!feed.observeAccount(false, false), "an account service that is not ready reports nothing");
    check(!feed.observeAccount(true, true), "signing in is not announced");
    check(feed.observeAccount(true, false), "signing out is announced");
    check(!feed.observeAccount(true, false), "remaining signed out is not repeated");

    check(!feed.observeLicense("Congregation", "congregation", AppsLicenseState::unknown), "unknown never notifies");
    check(feed.observeLicense("Congregation", "congregation", AppsLicenseState::unavailable) &&
          feed.entries().front().message == "The Congregation license could not be checked. Try again later.",
          "an unavailable license check is reported");
    check(feed.observeLicense("Congregation", "congregation", AppsLicenseState::licensed) &&
          feed.entries().front().message == "Your Congregation license is active.",
          "recovering a license after a problem is reported");
    check(!feed.observeLicense("Congregation", "congregation", AppsLicenseState::licensed), "an unchanged license is silent");

    std::set<std::string> ids;
    for (const auto &entry : feed.entries()) ids.insert(entry.id);
    check(ids.size() == feed.entries().size(), "every visible notification has a unique id");
    const auto first = feed.entries().front().id;
    check(feed.dismiss(first) && !feed.dismiss(first), "dismiss removes an entry exactly once");
    check(feed.clear() && feed.entries().empty() && !feed.clear(), "clear empties the list once");

    for (int index = 0; index != 60; ++index) (void)feed.observeFailure("Society", "Failure " + std::to_string(index));
    check(feed.entries().size() == AppsNotificationFeed::capacity && feed.entries().front().message == "Failure 59",
          "the list keeps the newest entries within its capacity");
}
