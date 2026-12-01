#pragma once

#include <iiSDKCore>
#include <functional>
#include <string>

/// UI-thread-owned presentation ports for the Preferences update section.
/// The host injects translated copy and serializes actions; the view performs
/// no network, filesystem, account, or process operations itself.
struct NativePreferencesUpdateViewModel final {
    ii::core::Observable<std::string> title{""}, status{""}, checkText{""}, updateText{""}, cancelText{""};
    ii::core::Observable<double> width{0};
    ii::core::Observable<bool> checking{false}, available{false}, canPrepare{false}, canCancel{false};
    std::function<void()> check;
    std::function<void()> prepare;
    std::function<void()> cancel;
};
