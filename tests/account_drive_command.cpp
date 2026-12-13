#include "Society/Commands/AccountDriveCommand.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>

int main() {
    const QString path = "/fixture/Society.societycontainer", id = "container", host = "host";
    const auto snapshot = QJsonDocument(QJsonObject{{"snapshot", QJsonObject{{"account", QJsonObject{
        {"societyContainerDrive", QJsonObject{{"imagePath", path}, {"containerId", id}, {"hostDeviceId", host}}}}}}}})
        .toJson(QJsonDocument::Compact);
    if (!societySavedAccountContainerMatches(snapshot, path, id, host)
        || societySavedAccountContainerMatches(snapshot, "/other", id, host)
        || societySavedAccountContainerMatches(snapshot, path, "other", host)
        || societySavedAccountContainerMatches(snapshot, path, id, "other")
        || societySavedAccountContainerMatches("{}", path, id, host)) {
        std::cerr << "A persisted account container did not match its complete binding.\n"; return 1;
    }
    return 0;
}
