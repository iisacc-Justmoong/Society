#include "Society/Native/NativeFilesClient.h"
#include "Daemon/ModelBackendServer.h"
#include "Shared/LocalBackendAddress.h"
#include <iiSocietyContainer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;
namespace {
void check(bool value,const char *message) { if (!value) throw std::runtime_error(message); }

// The fixture owns its temporary container and event loop. It never opens an
// OS window or delegates the folder activation to an external application.
void until(ii::runtime::EventLoop &loop,const std::function<bool()> &ready,const char *message) {
    const auto deadline=std::chrono::steady_clock::now()+30s;
    while (!ready() && std::chrono::steady_clock::now()<deadline) {
        loop.poll(); QCoreApplication::processEvents(); std::this_thread::sleep_for(2ms);
    }
    check(ready(),message);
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
    const auto broker=fixture.filePath("broker"); check(QDir().mkdir(broker),"create broker directory");
    check(QFile::setPermissions(broker,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner),"secure broker");
    ModelBackendServer server; server.selectContainer(root); check(server.listen(broker),"listen");
    ii::runtime::EventLoop loop; society::native::NativeBackendConnection connection(loop);
    NativeFilesViewModel model; society::native::NativeFilesClient binding(connection,model);
    std::string opened;
    model.onOpenFile=[&](const std::string &path)->std::optional<std::string> { opened=path; return {}; };
    check(bool(connection.connect(societyBackendAddress(broker).toStdString())),"connect");
    const auto hasRow=[&](const std::string &key) {
        const auto snapshot=model.source->snapshot();
        return snapshot && std::any_of((*snapshot)->rows.begin(),(*snapshot)->rows.end(),
            [&](const auto &row) { return row.key==key; });
    };
    until(loop,[&]{return hasRow("Files/Inner.societycontainer") && hasRow("Files/original.txt");},"list folder and file");
    model.selected(lvui::TableSelection{{"Files/Inner.societycontainer","name"},{"Files/Inner.societycontainer","name"}});
    model.activateTableRow("Files/Inner.societycontainer");
    until(loop,[&]{return model.path.get()=="Files/Inner.societycontainer" && hasRow("Files/Inner.societycontainer/inside.txt");},
          "browse container-named directory");
    check(opened.empty(),"folder activation must not invoke the external file opener");
    model.showFiles(); until(loop,[&]{return hasRow("Files/original.txt");},"return to Files");
    model.selected(lvui::TableSelection{{"Files/original.txt","name"},{"Files/original.txt","name"}});
    model.openSelected();
    until(loop,[&]{return opened==(root+"/Files/original.txt").toStdString();},"open ordinary file");
    connection.close(); qunsetenv("SOCIETY_JOB_STATE_ROOT");
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try { run(); return 0; } catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
