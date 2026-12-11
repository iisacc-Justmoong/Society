#include "Society/Drive/ContainerRecovery.h"
#include <iiSocietyContainer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cstdio>
#include <memory>

namespace {
void check(bool value,const char *message) { if (!value) { std::fprintf(stderr,"%s\n",message); std::exit(1); } }
QByteArray read(const QString &path) { QFile file(path); check(file.open(QIODevice::ReadOnly),"cannot read settings"); return file.readAll(); }
void write(const QString &path,const QJsonObject &record) {
    QFile file(path); check(file.open(QIODevice::WriteOnly|QIODevice::Truncate),"cannot write fixture");
    check(file.write(QJsonDocument(record).toJson())>0,"cannot write record");
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QDir().mkpath(QStringLiteral(SOCIETY_TEST_DIRECTORY));
    QTemporaryDir root(QStringLiteral(SOCIETY_TEST_DIRECTORY)+"/container-recovery-XXXXXX");
    check(root.isValid(),"cannot create fixture");
    const auto a=root.filePath("a"), b=root.filePath("b");
    check(QDir().mkpath(a) && QDir().mkpath(b),"cannot create parents");
    const auto first=iiSocietyContainer::SocietyDrive::createAt(a);
    const auto second=iiSocietyContainer::SocietyDrive::createAt(b);
    check(first.has_value() && second.has_value(),"cannot create Society fixtures");
    const auto settings=root.filePath("state/storage.json");
    auto allowed=std::make_shared<std::atomic_bool>(true);
    society::drive::ContainerRecovery recovery;
    society::drive::ContainerRecoveryInput input{first->rootPath(),settings,first->identifier(),false,allowed};
    check(recovery.execute(input).connected,"account recovery did not register a matching package");
    auto record=QJsonDocument::fromJson(read(settings)).object();
    check(record.value("containerId").toString()==first->identifier(),"account recovery lost the identity");
    const auto original=read(settings);
    input.package=second->rootPath(); input.expectedId=second->identifier();
    check(recovery.execute(input).connected && read(settings)==original,"automatic recovery replaced a valid local selection");
    write(settings,{{"schemaVersion",1},{"containerId",first->identifier()},{"path",root.filePath("missing.societycontainer")}});
    const auto stale=read(settings);
    check(!recovery.execute(input).connected && read(settings)==stale,"automatic recovery replaced a different missing selection");
    input.userSelected=true;
    check(recovery.execute(input).connected,"explicit existing-package selection failed");
    record=QJsonDocument::fromJson(read(settings)).object();
    check(record.value("containerId").toString()==second->identifier(),"explicit selection did not update settings");
    const auto selected=read(settings);
    input.userSelected=false; input.expectedId=first->identifier();
    check(!recovery.execute(input).connected && read(settings)==selected,"mismatched account identity was accepted");
    allowed->store(false);
    input.userSelected=true; input.package=first->rootPath();
    check(!recovery.execute(input).connected && read(settings)==selected,"cancelled recovery changed settings");
    std::puts("Society container recovery: ok");
}
