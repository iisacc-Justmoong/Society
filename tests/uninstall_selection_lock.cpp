#include "Uninstaller/UninstallSelectionLock.h"

#include <QCoreApplication>
#include <QDir>

#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace society::uninstall;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        const auto root = QString::fromUtf8(SOCIETY_TEST_DIRECTORY) + "/selection-lock-" +
            QString::number(std::chrono::steady_clock::now().time_since_epoch().count());
        if (!QDir().mkpath(root)) throw std::runtime_error("Cannot create selection fixture");
        const auto path = root + "/storage.json";
        auto first = lockSharedSelection(path, 0);
        if (!first.ok) throw std::runtime_error(first.error.toStdString());
        if (lockSharedSelection(path, 0).ok) throw std::runtime_error("A concurrent selection writer was not blocked");
        first.lease.reset();
        if (!lockSharedSelection(path, 0).ok) throw std::runtime_error("Selection lock was not released");
        if (lockSharedSelection(QStringLiteral("relative.json"), 0).ok)
            throw std::runtime_error("A relative selection path was accepted");
        std::cout << "UNINSTALL_SELECTION_LOCK_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
