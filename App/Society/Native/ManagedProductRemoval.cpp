#include "ManagedProductRemoval.h"

ManagedProductPreparationResult prepareManagedProductRemoval(const ManagedProductPreparationServices &services)
{
    using Result = ManagedProductPreparationResult;
    if (!services.trustedAndUnchanged || !services.requestStopAndWait) return Result::invalid;
    try {
        if (!services.trustedAndUnchanged()) return Result::invalid;
        if (!services.requestStopAndWait()) return Result::running;
        return services.trustedAndUnchanged() ? Result::ready : Result::invalid;
    } catch (...) { return Result::invalid; }
}

ManagedProductRemovalResult removeManagedProduct(const ManagedProductRemovalServices &services)
{
    using Result = ManagedProductRemovalResult;
    if (!services.trustedAndUnchanged || !services.running || !services.removeOwnedFiles ||
        !services.selectedPathAbsent) return Result::invalid;
    try {
        if (!services.trustedAndUnchanged()) return Result::invalid;
        if (services.running()) return Result::running;
        if (!services.trustedAndUnchanged()) return Result::invalid;
    } catch (...) { return Result::invalid; }

    try {
        const auto result = services.removeOwnedFiles();
        if (result == ManagedProductCleanupResult::failed) return Result::failed;
        if (result == ManagedProductCleanupResult::partial) return Result::recoveryRequired;
        return services.selectedPathAbsent() ? Result::removed : Result::recoveryRequired;
    } catch (...) { return Result::recoveryRequired; }
}
