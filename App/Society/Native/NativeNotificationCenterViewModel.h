#pragma once

#include <LVUI/IconCatalog.h>
#include <LVUI/Button.h>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/// Immutable presentation snapshot of an entry. The owner supplies a stable,
/// unique id and retains authority over the underlying notification history.
struct NativeNotificationEntry final {
    std::string id;
    std::string source;
    std::string message;
    std::string dismissName;
    friend bool operator==(const NativeNotificationEntry &, const NativeNotificationEntry &) = default;
};

/// UI-thread-only input and action ports for the notification-center view.
/// The host owns the model and serializes updates and callbacks; this object
/// owns no application data and performs no system-resource access.
struct NativeNotificationCenterViewModel final {
    NativeNotificationCenterViewModel() = default;
    ii::core::Observable<std::vector<NativeNotificationEntry>> entries;
    ii::core::Observable<bool> hasEntries{false};
    // The host supplies localized copy; the LVUI view never resolves resources.
    ii::core::Observable<std::string> title{""}, clearLabel{""}, emptyLabel{""};
    ii::core::Observable<double> popupWidth{0}, popupHeight{0};
    ii::core::Observable<double> contentWidth{0}, contentHeight{0};
    ii::core::Observable<double> dismissExtent{lvui::icon_button_defaults::extent};
    // A revision distinguishes repeated reveal requests for the same entry.
    ii::core::Observable<std::string> revealKey{""};
    ii::core::Observable<int> revealRevision{0};
    std::shared_ptr<const lvui::IconSource> iconSource;
    std::function<void()> clear;
    std::function<std::function<void()>(const std::string &)> dismiss;
};
