// This fixture is compiled against the real iPhoneOS Qt headers. It verifies
// that the thumbnail decoder and packaging controller remain usable without
// exposing a desktop-only process API to an iOS consumer. It performs no I/O.
#include "../App/Society/Native/ThumbnailWorker.h"
#include "../App/Society/Native/NativeThumbnailBinding.h"
#include "../App/Society/Tools/ModelPackagingController.h"

#if !defined(Q_OS_IOS) || QT_CONFIG(process)
#error This fixture requires an iOS Qt build without process support.
#endif

void compileIosProcesslessSurface(ModelPackagingController &controller, const QString &path)
{
    (void)society::native::decodeThumbnailPng(path);
    (void)controller.choosing();
}
