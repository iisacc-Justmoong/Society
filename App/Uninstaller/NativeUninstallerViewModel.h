#pragma once

#include <iiSDKCore>
#include <functional>
#include <string>

/// UI-thread-owned text, state and action ports. Filesystem and lifecycle work
/// remain outside the view and are supplied by the application coordinator.
struct NativeUninstallerViewModel final {
    ii::core::Observable<std::string> title{""}, reviewText{""}, confirmText{""}, resultText{""};
    ii::core::Observable<std::string> continueText{""}, removeText{""}, cancelText{""}, closeText{""};
    ii::core::Observable<bool> review{false}, confirm{false}, result{false}, busy{false};
    std::function<void()> continueAction, removeAction, cancelAction, closeAction;
};
