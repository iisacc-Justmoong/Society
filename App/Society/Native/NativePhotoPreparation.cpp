#include "NativePhotoPreparation.h"
#include <iiPhotoLibrary/PhotoStore.h>

namespace society::native {
NativePhotoPreparation::Result NativePhotoPreparation::execute(
        const QString &container, const QString &id, Purpose purpose,
        std::shared_ptr<iiPhotoLibrary::PhotoLibrary> library) {
    if (!library || container.isEmpty() || id.isEmpty()) return {{}, QStringLiteral("The photo is unavailable.")};
    iiPhotoLibrary::PhotoStore store(container, std::move(library));
    if (!store.open()) return {{}, store.errorString()};
    QStringList paths;
    if (purpose == Purpose::open) {
        const auto path = store.originalForViewing(id);
        if (!path.isEmpty()) paths.push_back(path);
    } else {
        paths = store.originalsForSharing(id);
    }
    if (paths.isEmpty()) {
        const auto error = store.errorString();
        return {{}, error.isEmpty() ? QStringLiteral("Could not prepare the photo original.") : error};
    }
    return {std::move(paths), {}};
}
}
