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
    check(result[0].id == "dreamscapes" && result[0].action == "Install" && result[0].available,
          "a published native package is an installable product");
    check(result[1].installed && result[1].action == "Open", "an observed installation remains openable");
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
}
