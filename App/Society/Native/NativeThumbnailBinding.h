#pragma once

#include <QtGlobal>
#include <functional>
#include <memory>
#include <string>

class NativeFilesViewModel;

namespace society::native {
#if QT_CONFIG(process)
class ThumbnailWorker;

/// Bind the desktop thumbnail queue to a view model on its owning thread.
/// The model owns the installed callbacks and thereby retains the worker.
/// Visibility and completion callbacks must independently guard any borrowed
/// view lifetime. A null worker or visibility callback leaves the model intact.
[[nodiscard]] bool bindDesktopThumbnails(NativeFilesViewModel &model,
    std::shared_ptr<ThumbnailWorker> worker,
    std::function<bool(const std::string &)> visible);
#endif
}
