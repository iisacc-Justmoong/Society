#include "Society/Files/BackendServiceExecutable.h"
#include "Shared/LocalBackendPeer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <iostream>

namespace {
// These files stand in for product executables and are never launched. They
// live in CTest's isolated resources directory and disappear with the fixture.
bool executable(const QString &path) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write("fixture") != 7) return false;
    file.close();
    return file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

bool check(bool condition, const char *message) {
    if (!condition) std::cerr << message << '\n';
    return condition;
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto root = qEnvironmentVariable("SOCIETY_TEST_OUTPUT_DIR");
    if (!QDir::isAbsolutePath(root) || !QDir(root).exists()) return 1;
    QTemporaryDir fixture(QDir(root).filePath(QStringLiteral("daemon-path-XXXXXX")));
    if (!fixture.isValid()) return 1;
    using society::backend::serviceExecutable;

    const auto development = fixture.filePath("development");
    const auto colocated = QDir(development).filePath("Daemon.exe");
    if (!executable(colocated) || !check(serviceExecutable(development, true) == colocated,
                                         "The development tree daemon was not selected.")) return 1;
    const auto legacy = QDir(development).filePath("SocietyDaemon.exe");
    if (!executable(legacy) || !check(serviceExecutable(development, true) == legacy,
                                      "The colocated Society daemon must retain precedence.")) return 1;
    const auto developmentCandidates = societyBackendUiExecutableCandidates(development, true);
    if (!check(developmentCandidates == QStringList{QDir(development).filePath("Society.exe")},
               "A colocated daemon must recognize only its own Society executable.")) return 1;

    const auto windowsApp = fixture.filePath("windows/Society.exe/bin");
    const auto windowsDaemon = fixture.filePath("windows/Daemon.exe/bin/Daemon.exe");
    if (!QDir().mkpath(windowsApp) || !executable(windowsDaemon)
        || !check(serviceExecutable(windowsApp, true) == windowsDaemon,
                  "The separately packaged Windows daemon was not selected.")) return 1;
    const auto windowsCandidates = societyBackendUiExecutableCandidates(QFileInfo(windowsDaemon).absolutePath(), true);
    if (!check(windowsCandidates.size() == 2 && windowsCandidates.contains(QDir(windowsApp).filePath("Society.exe")),
               "A packaged Windows daemon must recognize its sibling Society executable.")) return 1;

    const auto unicodeApp = fixture.filePath(QString::fromUtf8("windows-한글 경로/Society.exe/bin"));
    const auto unicodeDaemon = fixture.filePath(QString::fromUtf8("windows-한글 경로/Daemon.exe/bin/Daemon.exe"));
    if (!QDir().mkpath(unicodeApp) || !executable(unicodeDaemon)
        || !check(serviceExecutable(unicodeApp, true) == unicodeDaemon,
                  "A split Windows product in a Unicode path must select its daemon.")) return 1;

    const auto linuxApp = fixture.filePath("linux/Society/bin");
    const auto linuxDaemon = fixture.filePath("linux/Daemon/bin/Daemon");
    if (!QDir().mkpath(linuxApp) || !executable(linuxDaemon)
        || !check(serviceExecutable(linuxApp, false) == linuxDaemon,
                  "The separately packaged Linux daemon was not selected.")) return 1;
    const auto linuxCandidates = societyBackendUiExecutableCandidates(QFileInfo(linuxDaemon).absolutePath(), false);
    if (!check(linuxCandidates.size() == 2 && linuxCandidates.contains(QDir(linuxApp).filePath("Society")),
               "A packaged Linux daemon must recognize its sibling Society executable.")) return 1;

    const auto unrelated = fixture.filePath("unrelated/Other/bin");
    const auto unrelatedDaemon = fixture.filePath("unrelated/Daemon.exe/bin/Daemon.exe");
    if (!QDir().mkpath(unrelated) || !executable(unrelatedDaemon)
        || !check(serviceExecutable(unrelated, true).isEmpty(),
                  "An unrelated product must not launch a neighboring daemon.")) return 1;
    const auto unrelatedCandidates = societyBackendUiExecutableCandidates(unrelated, true);
    if (!check(!unrelatedCandidates.contains(QDir(windowsApp).filePath("Society.exe")) && unrelatedCandidates.size() == 1,
               "An unrelated daemon directory must not trust a neighboring product.")) return 1;
    if (!check(societyBackendUiExecutableCandidates("relative/path", true).isEmpty(),
               "A relative daemon directory must not establish UI identity.")) return 1;
    if (!check(serviceExecutable("relative/path", true).isEmpty(), "A relative application directory was accepted.")) return 1;
    return 0;
}
