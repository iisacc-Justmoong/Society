#include "SocietyMcp.h"
#ifdef SOCIETY_NATIVE_QUESTION_PRESENTER
#include "NativeQuestionPresenter.h"
#endif
#include "UiBridgeRegistration.h"
#include "Society/Drive/DriveController.h"
#include "Shared/LocalBackendAddress.h"
#include <iiMultimodalAgent>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QJsonArray>
#include <QPointer>
#include <utility>

namespace a = iiMultimodalAgent::agent;
namespace {
QJsonObject input(QJsonObject properties = {}, QJsonArray required = {}) {
    return {{"type", "object"}, {"properties", properties}, {"required", required}, {"additionalProperties", false}};
}
QJsonObject status(DriveController &drive) {
    return {{"has_drive", drive.hasDrive()}, {"root_path", drive.rootPath()}, {"current_path", drive.currentPath()},
        {"identifier", drive.identifier()}, {"at_root", drive.atRoot()}, {"busy", drive.busy()},
        {"contents_available", drive.contentsAvailable()}, {"mirror_pending", drive.mirrorPending()},
        {"sections", QJsonArray::fromVariantList(drive.sections())}, {"error", drive.errorString()}};
}

// Bind window actions to their real presentation owner. The daemon authenticates
// the window; objectTool marshals every action onto the owner thread and checks
// cancellation before a queued action can run.
void registerBridge(SocietyMcpNavigation navigation, QObject *lifetime, a::QuestionInbox *questions) {
    if (!lifetime || !questions || !navigation.status || !navigation.openSection || !navigation.navigate || !navigation.refresh)
        return;
    try {
        auto registry = std::make_shared<a::ToolRegistry>();
        const auto bind = [&](QString name, QString description, QJsonObject schema, bool readOnly, auto handler) {
            a::ToolDefinition definition{name, description, schema, {}, readOnly, readOnly};
            return a::objectTool(lifetime, std::move(definition),
                [navigation, handler](QObject &, const QJsonObject &args, const a::ToolContext &context) {
                    return handler(navigation, args, context);
                });
        };
        const auto result = [](const SocietyMcpNavigation &window, QString success, const QString &error) {
            return a::ToolResult{error.isEmpty() ? std::move(success) : error, window.status(), !error.isEmpty()};
        };
        registry->add(bind("status", "Read the Society window navigation state.", input(), true,
            [](const auto &window, const auto &, const auto &) { return a::ToolResult{"Society window state", window.status()}; }));
        registry->add(bind("open_section", "Navigate Society to a section key returned by status.sections.",
            input({{"key", QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 128}}}}, {"key"}), false,
            [result](const auto &window, const auto &args, const auto &) {
                return result(window, "Society section opened", window.openSection(args.value("key").toString()));
            }));
        registry->add(bind("navigate", "Navigate Society to an absolute directory inside its current container.",
            input({{"path", QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}}}}, {"path"}), false,
            [result](const auto &window, const auto &args, const auto &) {
                return result(window, "Society directory opened", window.navigate(args.value("path").toString()));
            }));
        registry->add(bind("refresh", "Refresh Society's current container.", input(), false,
            [result](const auto &window, const auto &, const auto &) {
                return result(window, "Society refresh requested", window.refresh());
            }));
        // Recheck the captured container on the UI thread, immediately before
        // any action. The daemon's selected container can change after admission.
        const auto pinned = [&](QString name, QString description, QJsonObject properties, QJsonArray required,
                                bool readOnly, auto handler) {
            properties.insert("container", QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}});
            required.append("container");
            return bind(std::move(name), std::move(description), input(std::move(properties), std::move(required)), readOnly,
                [handler](const auto &window, const auto &args, const auto &context) {
                    if (!societySameBackendPath(window.status().value("root_path").toString(), args.value("container").toString()))
                        return a::ToolResult{QStringLiteral("The Society window changed to another drive."), {}, true};
                    context.cancellation.throwIfCancelled();
                    return handler(window, args, context);
                });
        };
        registry->add(pinned("agent_status", "Read the pinned Society window state.", {}, {}, true,
            [](const auto &window, const auto &, const auto &) { return a::ToolResult{"Society window state", window.status()}; }));
        registry->add(pinned("agent_open_section", "Open a section in the pinned Society window.",
            {{"key", QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 128}}}}, {"key"}, false,
            [result](const auto &window, const auto &args, const auto &) {
                return result(window, "Society section opened", window.openSection(args.value("key").toString()));
            }));
        registry->add(pinned("agent_navigate", "Navigate to a directory in the pinned Society window.",
            {{"path", QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}}}}, {"path"}, false,
            [result](const auto &window, const auto &args, const auto &) {
                const auto relative = args.value("path").toString();
                if (QDir::isAbsolutePath(relative)) return a::ToolResult{"A container-relative path is required.", {}, true};
                return result(window, "Society directory opened", window.navigate(QDir(window.status().value("root_path").toString()).filePath(relative)));
            }));
        registry->add(pinned("agent_refresh", "Refresh the pinned Society window.", {}, {}, false,
            [result](const auto &window, const auto &, const auto &) {
                return result(window, "Society refresh requested", window.refresh());
            }));
        auto policy = std::make_shared<a::RulePolicy>(a::PermissionMode::Default,
            QList<a::PermissionRule>{{"open_section", a::PermissionBehavior::Allow},
                {"navigate", a::PermissionBehavior::Allow}, {"refresh", a::PermissionBehavior::Allow},
                {"agent_open_section", a::PermissionBehavior::Allow}, {"agent_navigate", a::PermissionBehavior::Allow},
                {"agent_refresh", a::PermissionBehavior::Allow}});
        registry->add(a::userQuestionTool({false, "markdown"}));
        a::ToolRunnerOptions options; options.hooks.append(questions->hook());
        auto runner = std::make_shared<a::ToolRunner>(registry, policy, std::move(options));
        auto *registration = new UiBridgeRegistration(std::move(runner), lifetime);
        registration->start();
        const auto close = [registration = QPointer<UiBridgeRegistration>(registration),
                            questions = QPointer<a::QuestionInbox>(questions)] {
            if (registration) registration->stop();
            if (questions) questions->close();
        };
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, lifetime, close);
        QObject::connect(questions, &QObject::destroyed, lifetime, close);
    } catch (const std::exception &error) { qWarning() << "Society UI bridge:" << error.what(); }
}
}

void installNativeSocietyMcp(SocietyMcpNavigation navigation, QObject *lifetime, a::QuestionInbox *questions) {
    if (qEnvironmentVariable("IILOCALLLM_DISABLE_APP_MCP") == "1") return;
    registerBridge(std::move(navigation), lifetime, questions);
}

void installSocietyMcp(QObject *root, QObject *lifetime, society::native::OverlayShutdown *shutdown) {
    if (qEnvironmentVariable("IILOCALLLM_DISABLE_APP_MCP") == "1" || !root || !lifetime) return;
    auto *drive = root->findChild<DriveController *>("driveController");
    if (!drive) { qWarning() << "Society UI bridge: drive controller is unavailable"; return; }
    const QPointer<DriveController> controller(drive);
    SocietyMcpNavigation navigation;
    navigation.status = [controller] { return controller ? status(*controller) : QJsonObject{}; };
    navigation.openSection = [controller](const QString &key) {
        return controller && controller->openSection(key) ? QString{} : controller ? controller->errorString() : QStringLiteral("The Society window is closed.");
    };
    navigation.navigate = [controller](const QString &path) {
        return controller && controller->navigate(path) ? QString{} : controller ? controller->errorString() : QStringLiteral("The Society window is closed.");
    };
    navigation.refresh = [controller] {
        if (!controller) return QStringLiteral("The Society window is closed.");
        controller->refreshFromDisk(); return QString{};
    };
    auto *questions = new a::QuestionInbox(a::PermissionRequestsOptions{}, lifetime);
    registerBridge(std::move(navigation), lifetime, questions);
#ifdef SOCIETY_NATIVE_QUESTION_PRESENTER
    if (!society::questions::installNativeQuestionPresenter(root, questions, lifetime, shutdown))
#else
    Q_UNUSED(shutdown);
#endif
        root->setProperty("agentQuestionInbox", QVariant::fromValue(questions));
    QObject::connect(drive, &QObject::destroyed, lifetime, [questions = QPointer<a::QuestionInbox>(questions)] {
        if (questions) questions->close();
    });
}
