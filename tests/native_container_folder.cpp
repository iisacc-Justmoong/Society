#include <QtGlobal>
#include "Society/Native/NativeFilesClient.h"
#if defined(Q_OS_UNIX)
#include "Society/Native/NativeEmbeddedFilesSession.h"
#endif
#include "Daemon/ModelBackendServer.h"
#include "Shared/LocalBackendAddress.h"
#include "Shared/LocalBackendPeer.h"
#include <iiSocietyContainer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QtEndian>
#ifdef Q_OS_WIN
#include "Society/Files/DirectoryLocation.h"
#include <QBuffer>
#include <QImageReader>
#include <QImage>
#include <QGuiApplication>
#endif
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;
namespace {
void check(bool value,const char *message) { if (!value) throw std::runtime_error(message); }

// The fixture owns its temporary container and event loop. It never opens an
// OS window or delegates the folder activation to an external application.
void until(ii::runtime::EventLoop &loop,const std::function<bool()> &ready,const char *message) {
    const auto deadline=std::chrono::steady_clock::now()+30s;
    bool done=ready();
    while (!done && std::chrono::steady_clock::now()<deadline) {
        loop.poll(); QCoreApplication::processEvents(); std::this_thread::sleep_for(2ms);
        done=ready();
    }
    check(done,message);
}

void run() {
    QTemporaryDir fixture(QStringLiteral(SOCIETY_NATIVE_RESOURCE_ROOT)+"/.native-container-folder-XXXXXX");
    check(fixture.isValid(),"create fixture");
    qputenv("SOCIETY_JOB_STATE_ROOT",fixture.filePath("jobs").toUtf8());
    const auto root=fixture.filePath("drive.societycontainer");
    check(QDir().mkdir(root) && bool(iiSocietyContainer::SocietyDrive::create(root)),"create drive");
    const auto nested=root+"/Files/Inner.societycontainer";
    check(QDir().mkdir(nested),"create container-named directory");
    QFile inside(nested+"/inside.txt"); check(inside.open(QIODevice::WriteOnly),"create nested file");
    inside.write("inside"); inside.close();
    QFile ordinary(root+"/Files/original.txt"); check(ordinary.open(QIODevice::WriteOnly),"create ordinary file");
    ordinary.write("file"); ordinary.close();
#ifdef Q_OS_WIN
    // The native UI owns a QCoreApplication, not a Qt GUI application. A
    // text-file inspector must not call a renderer that requires QFontDatabase.
    const auto details=DirectoryLocation::inspectDetails(root+"/Files",ordinary.fileName());
    check(details.contains("created"),"inspect text with a core application");
    const auto preview=details.value("previewSource").toUrl().toString();
    check(!preview.startsWith("data:image/svg+xml"),"do not render SVG previews without a GUI application");
    const auto marker=preview.indexOf(";base64,");
    if (preview.startsWith("data:image/") && marker>=0) {
        auto bytes=QByteArray::fromBase64(preview.mid(marker+8).toLatin1());
        QBuffer buffer(&bytes); check(buffer.open(QIODevice::ReadOnly),"open inspector preview");
        QImageReader reader(&buffer); (void)reader.read();
    }
    QImage sample(4,3,QImage::Format_ARGB32); sample.fill(Qt::red);
    const auto imagePath=root+"/Files/raster.png";
    check(sample.save(imagePath),"create raster fixture");
    const auto raster=DirectoryLocation::inspectDetails(root+"/Files",imagePath);
    const auto rasterPreview=raster.value("previewSource").toUrl().toString();
    check(rasterPreview.startsWith("data:image/"),"preserve supported raster previews");
    const auto rasterMarker=rasterPreview.indexOf(";base64,");
    check(rasterMarker>=0,"raster preview contains embedded bytes");
    auto rasterBytes=QByteArray::fromBase64(rasterPreview.mid(rasterMarker+8).toLatin1());
    QBuffer rasterBuffer(&rasterBytes); check(rasterBuffer.open(QIODevice::ReadOnly),"open raster preview");
    QImageReader rasterReader(&rasterBuffer); check(!rasterReader.read().isNull(),"decode raster without a GUI application");
    check(QFile::remove(imagePath),"remove isolated raster fixture before listing");
#endif
    const auto broker=fixture.filePath("broker"); check(QDir().mkdir(broker),"create broker directory");
    check(QFile::setPermissions(broker,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner),"secure broker");
#ifdef Q_OS_WIN
    QProcess daemon;
    struct StopDaemon final {
        QProcess &process;
        ~StopDaemon() {
            if (process.state()==QProcess::NotRunning) return;
            process.terminate();
            if (!process.waitForFinished(3000)) { process.kill(); process.waitForFinished(3000); }
        }
    } stopDaemon{daemon};
    const auto daemonPath=qEnvironmentVariable("SOCIETY_NATIVE_TEST_DAEMON");
    const bool externalDaemon=!daemonPath.isEmpty();
    std::unique_ptr<ModelBackendServer> server;
    if (externalDaemon) {
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("SOCIETY_TEST_OUTPUT_DIR",fixture.path());
        environment.insert("SOCIETY_LOCAL_BROKER_DIR",broker);
        environment.insert("SOCIETY_CONTAINER_PATH",root);
        environment.insert("SOCIETY_STORAGE_SETTINGS_PATH",fixture.filePath("settings.json"));
        environment.insert("SOCIETY_JOB_STATE_ROOT",fixture.filePath("daemon-jobs"));
        environment.insert("SOCIETY_DISABLE_NATIVE_DRIVE","1");
        environment.insert("IILOCALLLM_DISABLE_APP_MCP","1");
        for (const auto &key:{"HOME","USERPROFILE","APPDATA","LOCALAPPDATA"}) environment.insert(key,fixture.path());
        daemon.setProcessEnvironment(environment); daemon.setWorkingDirectory(fixture.path());
        daemon.setProcessChannelMode(QProcess::MergedChannels);
        daemon.start(daemonPath,{"--exit-after-ms","120000"});
        check(daemon.waitForStarted(10000),"start isolated real daemon");
    } else {
        // The fixture executable is not the installed Society UI. Admit only
        // this test process to exercise the same trusted-UI operations.
        server=std::make_unique<ModelBackendServer>(nullptr,[](QLocalSocket *socket) {
            return societyBackendPeerPid(socket)==QCoreApplication::applicationPid();
        });
    }
#else
    auto server=std::make_unique<ModelBackendServer>();
#endif
    if (server) { server->selectContainer(root); check(server->listen(broker),"listen"); }
    ii::runtime::EventLoop loop;
#if defined(Q_OS_UNIX)
    {
        // Verify the desktop server's initial Qt-generated state is valid for
        // the same bounded decoder used by both native transports.
        QLocalSocket probe;
        probe.connectToServer(societyBackendAddress(broker));
        QByteArray bytes;
        until(loop,[&] {
            bytes+=probe.readAll();
            return bytes.size()>=4 && bytes.size()>=qsizetype(qFromBigEndian<quint32>(bytes.constData())+4);
        },"receive desktop backend state");
        society::native::BackendFrames frames;
        std::vector<ii::core::Value> values;
        if (!frames.feed(std::string_view(bytes.constData(),std::size_t(bytes.size())),values)) {
            std::cerr<<"state parser: "<<frames.error()<<" fixture="<<bytes.mid(4).constData()<<'\n';
            throw std::runtime_error("decode desktop backend state");
        }
        check(!values.empty(),"decode desktop backend state");
        probe.abort();
    }
#endif
#ifdef Q_OS_WIN
    society::native::NativeBackendConnection connection(loop,[&](const auto &peer) {
        return !externalDaemon || (peer && peer->process==static_cast<std::uint64_t>(daemon.processId()));
    });
#else
    society::native::NativeBackendConnection connection(loop);
#endif
    NativeFilesViewModel model; society::native::NativeFilesClient binding(connection,model);
    std::string opened;
    model.onOpenFile=[&](const std::string &path)->std::optional<std::string> { opened=path; return {}; };
    const auto address=societyBackendAddress(broker).toStdString();
#ifdef Q_OS_WIN
    if (externalDaemon) {
        until(loop,[&] {
            if (daemon.state()==QProcess::NotRunning) {
                std::cerr<<daemon.readAll().constData()<<'\n'; throw std::runtime_error("real daemon exited");
            }
            if (connection.connect(address)) return true;
            const auto failure=connection.lastFailure();
            if (failure!=society::native::NativeBackendConnection::ConnectFailure::unavailable &&
                failure!=society::native::NativeBackendConnection::ConnectFailure::busy)
                throw std::runtime_error("real daemon connection rejected");
            return false;
        },"connect to real daemon");
    } else
#endif
        check(bool(connection.connect(address)),"connect");
    const auto hasRow=[&](const std::string &key) {
        const auto snapshot=model.source->snapshot();
        return snapshot && std::any_of((*snapshot)->rows.begin(),(*snapshot)->rows.end(),
            [&](const auto &row) { return row.key==key; });
    };
    try { until(loop,[&]{return hasRow("Files/Inner.societycontainer") && hasRow("Files/original.txt");},"list folder and file"); }
    catch (...) {
        std::cerr<<"connection="<<connection.connected()<<" status="<<model.status.get()
                 <<" container="<<model.activeContainer.get()<<" path="<<model.path.get()<<'\n';
        if (const auto snapshot=model.source->snapshot())
            for (const auto &row:(*snapshot)->rows) std::cerr<<"row="<<row.key<<'\n';
        throw;
    }
    model.selected(lvui::TableSelection{{"Files/Inner.societycontainer","name"},{"Files/Inner.societycontainer","name"}});
    model.activateTableRow("Files/Inner.societycontainer");
    until(loop,[&]{return model.path.get()=="Files/Inner.societycontainer" && hasRow("Files/Inner.societycontainer/inside.txt");},
          "browse container-named directory");
    check(opened.empty(),"folder activation must not invoke the external file opener");
    model.showFiles(); until(loop,[&]{return hasRow("Files/original.txt");},"return to Files");
    model.selected(lvui::TableSelection{{"Files/original.txt","name"},{"Files/original.txt","name"}});
    model.openSelected();
    until(loop,[&]{return opened==(root+"/Files/original.txt").toStdString();},"open ordinary file");
#ifdef Q_OS_WIN
    model.renameEdited("renamed.txt"); model.renameSelected();
    until(loop,[&]{return QFileInfo::exists(root+"/Files/renamed.txt") && !QFileInfo::exists(ordinary.fileName()) &&
                            model.activity.get().find("completed")!=std::string::npos;},"rename file");
    until(loop,[&]{return hasRow("Files/renamed.txt");},"refresh renamed file");
    until(loop,[&]{return model.canCreateFolder.get();},"enable folder creation");
    model.showCreateFolder(); model.folderEdited("Artwork"); model.createFolder();
    try { until(loop,[&]{return QFileInfo(root+"/Files/Artwork").isDir() &&
                                model.activity.get().find("completed")!=std::string::npos;},"create folder"); }
    catch (...) { std::cerr<<"activity: "<<model.activity.get()<<'\n'; throw; }
    until(loop,[&]{return hasRow("Files/renamed.txt") && hasRow("Files/Artwork");},"refresh folder contents");
    model.selected(lvui::TableSelection{{"Files/renamed.txt","name"},{"Files/renamed.txt","name"}});
    model.duplicateSelected();
    try { until(loop,[&]{return QFileInfo::exists(root+"/Files/renamed copy.txt") &&
                                model.activity.get().find("completed")!=std::string::npos;},"duplicate file"); }
    catch (...) { std::cerr<<"activity: "<<model.activity.get()<<'\n'; throw; }
    QFile original(root+"/Files/renamed.txt"), copy(root+"/Files/renamed copy.txt");
    check(original.open(QIODevice::ReadOnly) && copy.open(QIODevice::ReadOnly) &&
          original.readAll()=="file" && copy.readAll()=="file","preserve file contents");
    original.close(); copy.close();
    until(loop,[&]{return hasRow("Files/renamed copy.txt");},"show duplicate");
    model.selected(lvui::TableSelection{{"Files/renamed copy.txt","name"},{"Files/renamed copy.txt","name"}});
    check(model.canTrash.get(),"enable deletion for the duplicate");
    model.trashSelected();
    if (externalDaemon) {
        until(loop,[&]{return model.activity.get().find("Automated cleanup is blocked")!=std::string::npos;},
              "reject deletion by an untrusted UI process");
        check(QFileInfo::exists(root+"/Files/renamed copy.txt"),"untrusted deletion preserves the copy");
    } else {
        try { until(loop,[&]{return !QFileInfo::exists(root+"/Files/renamed copy.txt") &&
                                    QFileInfo::exists(root+"/Deleted/renamed copy.txt");},"move duplicate to deleted"); }
        catch (...) { std::cerr<<"activity: "<<model.activity.get()<<'\n'; throw; }
    }
    check(QFileInfo::exists(root+"/Files/renamed.txt"),"deleting the copy preserves the original");
#endif
#if defined(Q_OS_UNIX)
    // The mobile view uses the same real backend over an unnamed in-process
    // stream. Verify the view model, selected drive, network subscription and
    // reconnect together without opening a public local-server address.
    ModelBackendServer embeddedServer(nullptr,[](QLocalSocket *socket) {
        return societyBackendPeerPid(socket)==QCoreApplication::applicationPid();
    });
    embeddedServer.selectContainer(root);
    int networkSnapshots=0;
    embeddedServer.setStorageNetwork([&] {
        ++networkSnapshots;
        return QJsonObject{{"container",root},{"devices",QJsonArray{}}};
    },[](const QJsonObject &) { return QJsonObject{{"accepted",true}}; });
    NativeFilesViewModel embeddedModel;
    embeddedModel.networkEnabled=true;
    auto embeddedSession=std::make_shared<society::native::NativeEmbeddedFilesSession>(embeddedModel,
        [&](int descriptor) { return embeddedServer.adoptInProcessSocket(descriptor); },10);
    embeddedModel.retainServices(embeddedSession);
    const auto embeddedHasFile=[&] {
        const auto snapshot=embeddedModel.source->snapshot();
        return snapshot && std::any_of((*snapshot)->rows.begin(),(*snapshot)->rows.end(),
            [](const auto &row) { return row.key=="Files/original.txt"; });
    };
    connectNativeEmbeddedFilesSession(*embeddedSession);
    until(loop,[&]{return embeddedHasFile() && networkSnapshots>0;},"open embedded selected drive and subscribe to its network");
    const int beforeReconnect=networkSnapshots;
    embeddedSession->socket->abort();
    until(loop,[&]{return embeddedHasFile() && networkSnapshots>beforeReconnect;},"reconnect embedded storage and network");
#endif
    connection.close(); qunsetenv("SOCIETY_JOB_STATE_ROOT");
}
#ifdef Q_OS_WIN
void runGuiInspector() {
    QTemporaryDir fixture(QStringLiteral(SOCIETY_NATIVE_RESOURCE_ROOT)+"/.native-inspector-gui-XXXXXX");
    check(fixture.isValid(),"create GUI inspector fixture");
    QFile text(fixture.filePath("preview.txt")); check(text.open(QIODevice::WriteOnly),"create GUI text fixture");
    text.write("GUI inspector preview"); text.close();
    const auto details=DirectoryLocation::inspectDetails(fixture.path(),text.fileName());
    const auto preview=details.value("previewSource").toUrl().toString();
    check(preview.startsWith("data:image/svg+xml;base64,"),"retain SVG previews with a Qt GUI application");
    const auto marker=preview.indexOf(";base64,");
    auto bytes=QByteArray::fromBase64(preview.mid(marker+8).toLatin1());
    QBuffer buffer(&bytes); check(buffer.open(QIODevice::ReadOnly),"open GUI inspector preview");
    QImageReader reader(&buffer); check(!reader.read().isNull(),"render SVG with a Qt GUI application");
}
#endif
}
int main(int argc,char **argv) {
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIntValue("SOCIETY_TEST_GUI_INSPECTOR")==1) {
        QGuiApplication app(argc,argv);
        try { runGuiInspector(); return 0; } catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
    }
#endif
    QCoreApplication app(argc,argv);
    try { run(); return 0; } catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
