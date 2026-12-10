#pragma once

#include <QString>
#include <QStringList>
#include <memory>

namespace iiPhotoLibrary { class PhotoLibrary; }
namespace society::native {
/// Prepares selected originals using a caller-owned library and container.
/// The caller runs this on a worker and owns the returned paths; no GUI API is used.
struct NativePhotoPreparation final {
    struct Result final { QStringList paths; QString error; };
    enum class Purpose { open, copy };
    static Result execute(const QString &container, const QString &id, Purpose,
                          std::shared_ptr<iiPhotoLibrary::PhotoLibrary> library);
};
}
