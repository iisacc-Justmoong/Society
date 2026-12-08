#pragma once

#include "PhotoPreviewResolver.h"
#include <iiGUI>
#include <iiPhotoLibrary/PhotoViewModel.h>
#include <memory>

namespace society::native {
/// The host constructs and destroys this bundle on its iiGUI thread. The
/// loader posts completions back to that same thread and owns no view state.
struct NativePhotoView final {
    std::shared_ptr<iiPhotoLibrary::presentation::PhotoViewModel> model;
    std::shared_ptr<PhotoPreviewResolver> previews;
    std::shared_ptr<ii::gui::NativeViewSource> source;
};
/// Builds the SDK's unchanged LVUI photo view with host-supplied I/O. Throws
/// if the packaged, version-matched localization catalog is invalid.
NativePhotoView makeNativePhotoView(PhotoPreviewResolver::Loader loader);
}
