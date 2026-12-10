#include "NativeFileOpen.h"
namespace society::native {
std::optional<std::string> openNativeFile(const std::string &)
{
    return "Opening files is not yet available on this platform";
}
std::optional<std::string> revealNativeFile(const std::string &)
{
    return "Showing files in the system file manager is not yet available on this platform";
}
std::optional<std::string> shareNativeFiles(const std::vector<std::string> &)
{
    return "Sharing files is not yet available on this platform";
}
}
