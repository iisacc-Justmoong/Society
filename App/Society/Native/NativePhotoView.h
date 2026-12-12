#pragma once

#include "PhotoPreviewResolver.h"
#include <iiGUI>
#include <iiPhotoLibrary/PhotoViewModel.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace society::native {
/// The host constructs and destroys this bundle on its iiGUI thread. The
/// loader posts completions back to that same thread and owns no view state.
struct NativePhotoView final {
    std::shared_ptr<iiPhotoLibrary::presentation::PhotoViewModel> model;
    std::shared_ptr<PhotoPreviewResolver> previews;
    std::shared_ptr<ii::gui::NativeViewSource> source;
};
/// Builds Society's LVUI composition around the SDK model and host-supplied I/O.
/// The optional clipboard callback is invoked only after an explicit Paste.
/// Throws if the packaged, version-matched localization catalog is invalid.
NativePhotoView makeNativePhotoView(PhotoPreviewResolver::Loader loader,
    std::function<std::vector<std::string>()> clipboardFiles = {},
    std::function<void()> openMenu = {});
}
