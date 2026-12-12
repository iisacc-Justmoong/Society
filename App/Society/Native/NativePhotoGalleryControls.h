#pragma once

#include <iiPhotoLibrary/PhotoViewModel.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace society::native {

/// Data and effects supplied by the host for one mounted gallery. Callbacks
/// are used on the iiGUI owner thread and must not retain a window generation.
struct NativePhotoGalleryControls final {
    bool canPaste=false;
    std::function<void()> showMenu=[] {};
    std::function<void()> showInformation=[] {};
    std::function<void()> paste=[] {};

    /// The LVUI collection distributes remaining width among its columns.
    /// Return that actual cell width so the caller can use the same height.
    [[nodiscard]] double cellSize(double width,double requested) const noexcept {
        if (!std::isfinite(width) || !std::isfinite(requested) || width<=0 || requested<=0) return 1;
        const auto columns=std::max(1.0,std::floor((width+2.0)/(requested+2.0)));
        return std::max(1.0,(width-2.0*(columns-1.0))/columns);
    }
};

/// Host orchestration resolves the selection against the current SDK rows.
inline void showNativePhotoInformation(iiPhotoLibrary::presentation::PhotoViewModel &model) {
    const auto id=model.selectedId.get();
    const auto &rows=model.rows.get();
    const auto found=std::find_if(rows.begin(),rows.end(),[&](const auto &row){return row && row->id==id;});
    if (found!=rows.end()) {
        const auto row=*found;
        row->select();
    }
}

/// Clipboard paths are submitted to the SDK's existing import boundary.
inline void pasteNativePhotoFiles(iiPhotoLibrary::presentation::PhotoViewModel &model,
                                  const std::vector<std::string> &files) {
    if (files.empty()) model.status.set("The clipboard does not contain files");
    else if (!model.dropFiles(files)) model.status.set("Unable to add the clipboard files");
}

} // namespace society::native
