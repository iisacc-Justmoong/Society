#include "Society/Native/AppsCatalogueProjection.h"
#include "Society/Native/AppsMainAgentCatalog.h"

#include <stdexcept>

namespace {
void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}
}

int main() {
    AppsCatalogueInput input;
    input.knownIds = {QStringLiteral("dreamscapes"), QStringLiteral("congregation")};
    input.entries = {
        QVariantMap{{"id", "society"}, {"name", "Society"}, {"installed", true}, {"actionEnabled", true}},
        QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"}, {"description", "Images"},
                    {"publisher", "iisacc"}, {"status", "0.1.1 · macOS 27.2+"}, {"action", "Download"},
                    {"installed", false}, {"actionEnabled", true}},
        QVariantMap{{"id", "congregation"}, {"name", "Congregation"}, {"description", "Canvas"},
                    {"publisher", "iisacc"}, {"installed", true}, {"actionEnabled", true}, {"action", "Open"}},
        QVariantMap{{"id", "congregation.installer"}, {"name", "Congregation installer"},
                    {"installed", false}, {"actionEnabled", true}},
        QVariantMap{{"id", "unpublished-placeholder"}, {"name", "Placeholder"},
                    {"installed", false}, {"actionEnabled", false}}};
    const auto result = AppsCatalogueProjection{}.execute(input);
    check(result.size() == 2, "the view contains product entries, not Society, duplicate installers or placeholders");
    input.includeSociety = true;
    const auto selfIncluded = AppsCatalogueProjection{}.execute(input);
    check(selfIncluded.size() == 3 && selfIncluded.front().id == "society", "an explicitly managed Society bundle is visible");
    input.includeSociety = false;
    check(result[0].id == "dreamscapes" && result[0].action == "Install" && result[0].available,
          "a published native package is an installable product");
    check(result[1].installed && result[1].action == "Open", "an observed installation remains openable");
    input.updateVersions.insert(QStringLiteral("congregation"), QStringLiteral("1.0.2"));
    const auto update = AppsCatalogueProjection{}.execute(input);
    check(update[1].installed && update[1].updateAvailable && update[1].action == "Update" &&
          update[1].status.find("1.0.2") != std::string::npos,
          "an authenticated release offer exposes an update for an installed product");
    input.updateVersions.clear();
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", true}, {"actionEnabled", true}, {"publishedVersion", "0.2.1"},
        {"minimumSystemVersion", "27.2"}, {"path", "/Users/me/Applications/iisacc/iisacc Dreamscapes.app"}};
    input.installedVersions.insert(QStringLiteral("dreamscapes"), QStringLiteral("0.1.1"));
    input.systemVersion = QStringLiteral("27.2.1");
    auto hint = AppsCatalogueProjection{}.execute(input);
    check(hint[0].installedPath == "/Users/me/Applications/iisacc/iisacc Dreamscapes.app",
          "the actual user-local installation path reaches the product view");
    check(hint[0].action == "Update" && hint[0].updateAvailable && hint[0].status.find("0.2.1") != std::string::npos,
          "a compatible newer published release is visible before authentication");
    check(hint[1].action == "Open", "an unrelated installed app cannot inherit another product's version");
    input.updateVersions.insert(QStringLiteral("dreamscapes"), QStringLiteral("0.3.0"));
    check(AppsCatalogueProjection{}.execute(input)[0].status.find("0.3.0") != std::string::npos,
          "an authenticated live offer takes precedence over the packaged hint");
    input.updateVersions.clear();
    input.installedVersions[QStringLiteral("dreamscapes")] = QStringLiteral("0.2.1");
    check(AppsCatalogueProjection{}.execute(input)[0].action == "Open", "the same version is not an update");
    input.installedVersions[QStringLiteral("dreamscapes")] = QStringLiteral("0.2.10");
    check(AppsCatalogueProjection{}.execute(input)[0].action == "Open", "version components are compared numerically");
    input.installedVersions[QStringLiteral("dreamscapes")] = QStringLiteral("0.1.1-invalid");
    check(AppsCatalogueProjection{}.execute(input)[0].action == "Open", "a malformed installed version cannot offer an update");
    input.installedVersions[QStringLiteral("dreamscapes")] = QStringLiteral("0.1.1");
    input.systemVersion = QStringLiteral("26.9");
    check(AppsCatalogueProjection{}.execute(input)[0].action == "Open", "an incompatible system cannot offer an update");
    input.installedVersions.clear();
    const auto agentCatalog = AppsMainAgentCatalog{}.execute(result);
    check(agentCatalog.size() == 2 && agentCatalog[0].toObject().value("id").toString() == "dreamscapes" &&
          agentCatalog[0].toObject().value("available").toBool() && !agentCatalog[0].toObject().value("installed").toBool() &&
          agentCatalog[1].toObject().value("installed").toBool(),
          "the agent catalogue must report observed installation and availability without claiming a handoff is installed");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
                                   {"installed", false}, {"actionEnabled", false}};
    const auto unsupported = AppsCatalogueProjection{}.execute(input);
    check(!unsupported[0].available && unsupported[0].status == "Not available",
          "a known product without a platform release must not offer installation");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
                                   {"installed", false}, {"actionEnabled", true}, {"action", "Download"}};
    input.minimumVersions.insert(QStringLiteral("dreamscapes"), QStringLiteral("27.2"));
    input.systemVersion = QStringLiteral("26.1");
    const auto oldSystem = AppsCatalogueProjection{}.execute(input);
    check(!oldSystem[0].available && oldSystem[0].status.find("27.2") != std::string::npos,
          "a package requiring a newer system must not be presented as installable");
    input.systemVersion = QStringLiteral("27.2");
    check(AppsCatalogueProjection{}.execute(input)[0].available, "a compatible system may use the published package");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", false}, {"actionEnabled", true}, {"managedInstallAvailable", false}};
    const auto installerOnly = AppsCatalogueProjection{}.execute(input);
    check(!installerOnly[0].available && installerOnly[0].status == "Not available",
          "an external installer does not enable managed install or claim a system incompatibility");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", false}, {"actionEnabled", true}, {"managedInstallAvailable", false}, {"storeInstallAvailable", true}};
    auto store = AppsCatalogueProjection{}.execute(input);
    check(store[0].available && store[0].storeDistribution && store[0].action == "View in Microsoft Store",
          "a Store offer is distinct from Society's managed install");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", true}, {"actionEnabled", true}, {"managedInstallAvailable", false}, {"storeInstalled", true}};
    input.updateVersions.insert(QStringLiteral("dreamscapes"), QStringLiteral("9.0.0"));
    store = AppsCatalogueProjection{}.execute(input);
    check(store[0].installed && store[0].storeDistribution && store[0].action == "Open" && !store[0].updateAvailable,
          "a Store package cannot become a Society directory update target");
    check(AppsMainAgentCatalog{}.execute(store)[0].toObject().value("storeDistribution").toBool(),
          "the agent catalogue exposes the Store distribution channel");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", true}, {"actionEnabled", false}, {"managedInstallAvailable", false}, {"storeInstalled", true}};
    store = AppsCatalogueProjection{}.execute(input);
    check(store[0].installed && !store[0].available && store[0].action.empty(),
          "an installed package with ambiguous activation is not treated as absent or openable");
    input.updateVersions.clear();
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", false}, {"actionEnabled", true}, {"managedInstallAvailable", false}};
    input.dreamscapesUsesUserSource = true;
    auto userSource = AppsCatalogueProjection{}.execute(input);
    check(userSource[0].chooseReleaseSource && userSource[0].action == "Choose release folder" && userSource[0].available,
          "Dreamscapes must request an explicitly selected release source");
    const auto uninstalledDreamscapes = input.entries[1];
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", true}, {"actionEnabled", true}};
    userSource = AppsCatalogueProjection{}.execute(input);
    check(userSource[0].action == "Open" && !userSource[0].chooseReleaseSource,
          "an existing app must remain openable before its user release source is configured");
    check(userSource[0].canChooseReleaseSource,
          "an installed Dreamscapes app must also expose a separate release-folder action");
    const auto userAgentCatalog = AppsMainAgentCatalog{}.execute(userSource);
    check(userAgentCatalog[0].toObject().value("canChooseReleaseSource").toBool(),
          "the agent catalogue must expose the same explicit source-selection capability");
    input.entries[1] = uninstalledDreamscapes;
    input.dreamscapesUserSourceReady = true;
    userSource = AppsCatalogueProjection{}.execute(input);
    check(!userSource[0].chooseReleaseSource && userSource[0].action == "Install",
          "a verified user source must enable Society's managed install");
    input.entries[1] = QVariantMap{{"id", "dreamscapes"}, {"name", "Dreamscapes"},
        {"installed", true}, {"actionEnabled", true}, {"publishedVersion", "99.0.0"}};
    input.installedVersions.insert(QStringLiteral("dreamscapes"), QStringLiteral("0.3.2"));
    userSource = AppsCatalogueProjection{}.execute(input);
    check(userSource[0].action == "Open" && !userSource[0].updateAvailable,
          "an operator catalogue must not create a Dreamscapes update offer");
    input.updateVersions.insert(QStringLiteral("dreamscapes"), QStringLiteral("0.3.3"));
    userSource = AppsCatalogueProjection{}.execute(input);
    check(userSource[0].action == "Update" && userSource[0].updateAvailable,
          "a verified user-source update must remain available through Society");
}
