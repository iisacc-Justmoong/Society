#pragma once
#include <QJsonObject>
#include <QString>
#include <functional>
class QObject;
namespace society::native { class OverlayShutdown; }
namespace iiMultimodalAgent::agent { class QuestionInbox; }

/// Window-owned callbacks execute on the application thread. Mutations return
/// an empty error only after the visible view has accepted the action.
struct SocietyMcpNavigation {
    std::function<QJsonObject()> status;
    std::function<QString(const QString &)> openSection;
    std::function<QString(const QString &)> navigate;
    std::function<QString()> refresh;
};

/// Register the native window's navigation and its already-mounted question
/// inbox with the authenticated daemon. The caller owns both until shutdown.
void installNativeSocietyMcp(SocietyMcpNavigation navigation, QObject *lifetime,
                             iiMultimodalAgent::agent::QuestionInbox *questions);
void installSocietyMcp(QObject* root, QObject* lifetime, society::native::OverlayShutdown* shutdown);
