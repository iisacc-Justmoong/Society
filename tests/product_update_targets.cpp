#include "Society/Updates/ProductUpdateTargets.h"
#include "Shared/InstalledProductName.h"

#include <stdexcept>
#include <vector>

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    check(society::products::installedName("Society") == "iisacc Society" &&
          society::products::installedName("iisacc Society") == "iisacc Society" &&
          society::products::bundleNames("Dreamscapes") == std::vector<std::string>{"iisacc Dreamscapes.app", "Dreamscapes.app"},
          "installed names are prefixed once and retain the previous bundle name");
    const std::vector<ProductUpdateCandidate> rows{
        {"society", "Society", "/Applications/Society/Society.app", "", true},
        {"congregation", "Congregation", "/Applications/Congregation.app", "", true},
        {"dreamscapes", "Dreamscapes", "/Applications/Dreamscapes.app", "", true},
        {"portfolio", "Portfolio", "/Applications/Portfolio.app", "", true}};
    const auto targets = selectProductUpdateTargets(rows);
    check(targets.size() == 2, "every installed registered product except Society is an update target");
    check(targets[0] == ProductUpdateTarget{"congregation", "Congregation", "com.iisacc.congregation.painter",
                                            "/Applications/Congregation.app"},
          "Congregation uses its registered identity at the system location");
    check(targets[1].id == "dreamscapes" && targets[1].bundleId == "com.iisacc.dreamscapes" &&
          targets[1].path == "/Applications/Dreamscapes.app", "Dreamscapes keeps its previous target");
    check(findProductUpdateTarget(targets, "dreamscapes") == &targets[1] && !findProductUpdateTarget(targets, "society"),
          "lookup returns only selected targets");
    const auto withSelf = selectProductUpdateTargets(rows, "/Applications", {}, "/Applications/Society/Society.app");
    check(withSelf.size() == 3 && withSelf.front().id == "society" &&
          withSelf.front().bundleId == "com.iisacc.society" &&
          withSelf.front().path == "/Applications/Society/Society.app", "an explicitly observed Society bundle can update itself");
    check(selectProductUpdateTargets(rows, "/Applications", {}, "/tmp/other.app").size() == 2,
          "a different self path cannot be substituted");

    check(selectProductUpdateTargets({{"congregation", "Congregation", "", "", false}}).empty(),
          "a product that is not installed is not a target");
    check(selectProductUpdateTargets({{"congregation", "Congregation", "/Users/me/Applications/Congregation.app", "", true}}).empty(),
          "an unapproved user-local copy is not selected");
    check(selectProductUpdateTargets({{"congregation", "Congregation", "/Users/me/Applications/Congregation.app", "", true}},
                                     "/Applications", "/Users/me/Applications").front().path ==
              "/Users/me/Applications/Congregation.app", "an explicitly supplied user Applications root is accepted");
    check(selectProductUpdateTargets({{"congregation", "Congregation", "/Users/me/Applications/iisacc/Congregation.app", "", true}},
                                     "/Applications", "/Users/me/Applications").front().path ==
              "/Users/me/Applications/iisacc/Congregation.app", "the private managed application folder is accepted");
    for (const auto *name : {"iisacc Congregation.app", "Congregation.app"}) {
        const auto path = std::string("/Users/me/Applications/iisacc/") + name;
        const auto selected = selectProductUpdateTargets({{"congregation", "Congregation", path, "", true}},
                                                         "/Applications", "/Users/me/Applications");
        check(selected.size() == 1 && selected.front().path == path, "both installed names can be updated");
    }
    const auto brandedSelf = std::string("/Applications/Society/iisacc Society.app");
    check(selectProductUpdateTargets({{"society", "Society", brandedSelf, "", true}},
                                     "/Applications", {}, brandedSelf).size() == 1,
          "the branded current Society bundle can update itself");
    check(selectProductUpdateTargets({{"congregation", "Congregation", "", "com.example.other", true}}).empty(),
          "a catalogue cannot substitute another bundle identity");
    check(selectProductUpdateTargets({{"congregation", "Congregation", "", "com.iisacc.congregation.painter", true}}).size() == 1,
          "a catalogue may repeat the registered identity");
    for (const auto *name : {"../Congregation", "Cong/regation", ".", "..", " Congregation", "Cong\nregation"})
        check(selectProductUpdateTargets({{"congregation", name, "", "", true}}).empty(), "an unsafe name never becomes a path");
    check(selectProductUpdateTargets({{"Congregation", "Congregation", "", "", true}}).empty(), "ids must be canonical");
    check(selectProductUpdateTargets({{"dreamscapes", "Dreamscapes", "", "", true},
                                      {"dreamscapes", "Other", "", "", true}}).front().name == "Dreamscapes",
          "the first row for an id wins");
    check(selectProductUpdateTargets({{"dreamscapes", "Dreamscapes", "", "", true}}, "/tmp/apps").front().path ==
          "/tmp/apps/Dreamscapes.app", "the Applications root is explicit for tests");
}
