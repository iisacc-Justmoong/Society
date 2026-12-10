#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <dlfcn.h>
#include <cstdio>

// Verify native view libraries, fonts and the embedded catalogue using the
// bundle's Qt and a clean child-process environment.
int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc != 2) return 2;
    const auto bundle = QFileInfo(QString::fromLocal8Bit(argv[1])).canonicalFilePath();
    Dl_info core{};
    if (!dladdr(reinterpret_cast<const void *>(&qVersion), &core)
        || !QFileInfo(QString::fromLocal8Bit(core.dli_fname)).canonicalFilePath()
                .startsWith(bundle + "/Contents/Frameworks/")) {
        std::fprintf(stderr, "Resource verification must use the bundled Qt Core.\n");
        return 3;
    }
    for (const auto *name : {"libLVUI.dylib", "libLVUINative.dylib"}) {
        const auto library = QFile::encodeName(bundle + "/Contents/Frameworks/" + name);
        if (!dlopen(library.constData(), RTLD_NOW | RTLD_GLOBAL)) {
            std::fprintf(stderr, "%s\n", dlerror());
            return 4;
        }
    }
    for (const auto *name : {"Inter-Regular.ttf", "Pretendard-Regular.ttf"}) {
        const QFileInfo asset(bundle + "/Contents/Resources/" + name);
        if (!asset.isFile() || asset.size() <= 0) {
            std::fprintf(stderr, "Missing native font: %s\n", qPrintable(asset.filePath()));
            return 5;
        }
    }
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const auto *name : {"DYLD_LIBRARY_PATH", "DYLD_FRAMEWORK_PATH", "DYLD_FALLBACK_LIBRARY_PATH",
                             "QML_IMPORT_PATH", "QML2_IMPORT_PATH", "QT_QML_IMPORT_PATH"})
        environment.remove(QString::fromLatin1(name));
    QProcess app;
    app.setProcessEnvironment(environment);
    app.start(bundle + "/Contents/MacOS/Society", {"--list-apps"});
    if (!app.waitForStarted(30000) || !app.waitForFinished(60000) || app.exitCode() != 0) {
        std::fprintf(stderr, "Cannot read the bundled catalogue: %s\n", app.readAllStandardError().constData());
        return 6;
    }
    const auto catalogue = QJsonDocument::fromJson(app.readAllStandardOutput()).object();
    if (!catalogue.value("ok").toBool() || catalogue.value("apps").toArray().isEmpty()) {
        std::fprintf(stderr, "The embedded app catalogue is missing or empty.\n");
        return 7;
    }
    const auto output = QJsonDocument(QJsonObject{{"bundledQtCore", true}, {"bundledLvui", true},
        {"bundledFonts", 2}, {"catalogueEntries", catalogue.value("apps").toArray().size()}})
        .toJson(QJsonDocument::Compact);
    std::printf("%s\n", output.constData());
    return 0;
}
