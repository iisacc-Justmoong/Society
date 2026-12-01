#pragma once

#include "UninstallMsiSelection.h"

#if defined(_WIN32)
namespace society::uninstall {

/// Enumerates installed MSI registrations and requires exactly one Society
/// registration for the validated product root. This query changes no state.
[[nodiscard]] MsiSelectionResult findSocietyWindowsMsi(const std::filesystem::path &productRoot);

/// Starts the system Windows Installer with a verified product code. A true
/// return means the OS accepted the handoff, not that removal has completed.
[[nodiscard]] bool scheduleSocietyWindowsMsi(const std::string &productCode, std::string &error);

} // namespace society::uninstall
#endif
