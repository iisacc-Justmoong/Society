#include "WindowsStoreProvider.h"
#include "WindowsStoreNative.h"

WindowsStorePackage observeWindowsStorePackage(const QString &family) {
    const auto result = society::windows::observeStorePackage(family.toStdWString());
    using Native = society::windows::StoreObservation;
    using State = WindowsStorePackage::State;
    const auto state = result.state == Native::State::installed ? State::installed
        : result.state == Native::State::absent ? State::absent : State::unavailable;
    return {state, QString::fromStdWString(result.applicationId)};
}

bool activateWindowsStorePackage(const QString &family) {
    return society::windows::activateStorePackage(family.toStdWString());
}
