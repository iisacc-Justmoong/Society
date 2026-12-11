#include "ManagedProductRemoval.h"

ManagedProductRemovalResult removeManagedProduct(const ManagedProductRemovalServices &services)
{
    using Result = ManagedProductRemovalResult;
    if (!services.trustedAndUnchanged || !services.running || !services.moveToTrash ||
        !services.movedIdentityMatches || !services.restore) return Result::invalid;
    try {
        if (!services.trustedAndUnchanged()) return Result::invalid;
        if (services.running()) return Result::running;
        if (!services.trustedAndUnchanged()) return Result::invalid;
    } catch (...) { return Result::invalid; }

    std::optional<std::filesystem::path> destination;
    try {
        const auto attempt = services.moveToTrash();
        if (attempt.status == ManagedProductTrashAttempt::Status::moved) {
            destination = attempt.destination;
        } else if (attempt.status == ManagedProductTrashAttempt::Status::permissionDenied) {
            if (!services.moveToTrashWithAuthorization) return Result::failed;
            if (!services.trustedAndUnchanged()) return Result::invalid;
            if (services.running()) return Result::running;
            if (!services.trustedAndUnchanged()) return Result::invalid;
            destination = services.moveToTrashWithAuthorization();
        }
    }
    catch (...) { return Result::recoveryRequired; }
    if (!destination || destination->empty()) return Result::failed;

    Result issue = Result::invalid;
    try {
        if (services.movedIdentityMatches(*destination)) {
            if (!services.running()) return Result::removed;
            issue = Result::running;
        }
    } catch (...) { issue = Result::invalid; }
    try { return services.restore(*destination) ? issue : Result::recoveryRequired; }
    catch (...) { return Result::recoveryRequired; }
}
