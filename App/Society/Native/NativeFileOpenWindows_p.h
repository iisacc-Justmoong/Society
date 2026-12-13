#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace society::native::detail {
// Validate a UTF-8 local path before passing it to the Windows shell.
std::optional<std::wstring> windowsShellPath(std::string_view path);
}
