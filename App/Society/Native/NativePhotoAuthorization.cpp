#include "NativePhotoLibrary.h"

namespace society::native {
void authorizeNativePhotoLibrary(std::shared_ptr<iiPhotoLibrary::PhotoLibrary> library,std::function<void()> finished) {
    library->authorize(std::move(finished));
}
}
