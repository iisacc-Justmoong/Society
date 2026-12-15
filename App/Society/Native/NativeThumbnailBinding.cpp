#include "NativeThumbnailBinding.h"
#include "NativeFilesViewModel.h"
#include "ThumbnailWorker.h"
#include <algorithm>
#include <utility>

namespace society::native {
#if QT_CONFIG(process)
bool bindDesktopThumbnails(NativeFilesViewModel &model, std::shared_ptr<ThumbnailWorker> worker,
                           std::function<bool(const std::string &)> visible) {
    if (!worker || !visible) return false;
    model.onThumbnails = [worker, visible = std::move(visible)](auto items) {
        std::erase_if(items, [&](const auto &item) { return !visible(item.first); });
        worker->enqueue(std::move(items));
    };
    model.onCancelThumbnails = [worker] { worker->cancel(); };
    return true;
}
#endif
}
