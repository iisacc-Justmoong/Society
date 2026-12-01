#include "Society/Native/NativeAppsViewModel.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}
}

int main() {
    NativeAppsViewModel vm;
    vm.setApps({{"congregation", "Congregation", "Canvas", "Not installed", "Install", "iisacc", false, true},
                {"dreamscapes", "Dreamscapes", "Images", "Installed", "Open", "iisacc", true, true},
                {"unavailable", "Unavailable", "", "Not installed", "Install", "iisacc", false, false}});
    check(vm.visibleApps.get().size() == 3 && vm.selectedId.get() == "congregation", "All apps presents the supplied snapshot and selects the first item");
    check(vm.listHeight.get() == 200, "a single card row does not reserve an empty scrolling region");
    check(vm.detailName.get() == "Congregation" && vm.detailAction.get() == "Install", "detail follows selection");
    vm.selectApp("dreamscapes")();
    check(vm.detailName.get() == "Dreamscapes" && vm.detailAction.get() == "Open", "selecting a card updates detail");
    vm.searchEdited("  CANVAS  ");
    check(vm.visibleApps.get().size() == 1 && vm.visibleApps.get()[0].id == "congregation", "search includes catalogue descriptions");
    vm.searchEdited("CONG");
    check(vm.visibleApps.get().size() == 1 && vm.visibleApps.get()[0].id == "congregation", "search is case insensitive and scoped to the current collection");
    vm.showMyApps();
    check(vm.visibleApps.get().empty() && vm.selectedId.get().empty(), "a filtered selection cannot remain actionable");
    vm.searchEdited("");
    check(vm.visibleApps.get().size() == 1 && vm.selectedId.get() == "dreamscapes", "My apps contains observed installations only");
    std::vector<std::string> actions;
    vm.onAction = [&](const std::string &id) { actions.push_back(id); };
    vm.performAction();
    check(actions == std::vector<std::string>{"dreamscapes"}, "the host receives the selected product identity");
    vm.showAllApps(); vm.selectApp("unavailable")(); vm.performAction();
    check(actions.size() == 1, "an unavailable action is never dispatched");
    vm.setActivity("Downloading", true);
    check(vm.activity.get() == "Downloading" && vm.busy.get() && !vm.actionEnabled.get(), "busy work is visible and blocks repeated actions");
    vm.setActivity("Installer opened; awaiting completion", false);
    check(!vm.busy.get() && vm.activity.get().find("awaiting") != std::string::npos, "handoff remains distinct from completed installation");
    vm.showWebApps();
    check(vm.visibleApps.get().empty() && !vm.collectionAvailable.get(), "missing collection providers have an explicit empty state");
    check(!vm.nativeCollection.get() && !vm.showDetail.get() && vm.catalogWidth.get() == vm.contentWidth.get(), "Web apps uses the full-width Figma catalogue");
    vm.setWebApps({{"web:account", "Account", "Account service", "Web app", "Open web", "iisacc", false, true}}, true);
    check(vm.collectionAvailable.get() && vm.visibleApps.get().size() == 1 && vm.selectedId.get() == "web:account", "a connected browser shortcut provider supplies Web apps");
    vm.selectApp("web:account")();
    check(vm.showDetail.get() && vm.detailName.get() == "Account" && vm.detailLocation.get() == "Web browser",
          "selecting a web card shows its provider-supplied details");
    vm.performAction();
    check(actions.back() == "web:account", "web shortcuts retain their separate identity");
    vm.showWebApps();
    check(!vm.showDetail.get() && vm.catalogWidth.get() == vm.contentWidth.get(), "closing web details restores the full-width catalogue");
    vm.setWebApps({{"web:account", "Account", "Account service", "Web app", "Open web", "iisacc", false, true},
                   {"web:shop", "Shop", "Request shop", "Web app", "Open web", "iisacc", false, true}}, true);
    vm.selectApp("web:account")(); vm.searchEdited("shop");
    check(!vm.webDetailOpen.get() && !vm.showDetail.get() && vm.selectedId.get() == "web:shop",
          "filtering out an open web detail does not silently show a different app");
    vm.searchEdited("");
    vm.selectApp("web:account")(); vm.searchEdited("no matching web app");
    check(!vm.hasSelection.get() && !vm.showDetail.get() && vm.catalogWidth.get() == vm.contentWidth.get(),
          "filtering away a selected web app closes its details and releases the space");
    vm.searchEdited("");
    vm.showExtensions();
    check(vm.heading.get() == "Extension" && vm.count.get() == "Extension" && vm.visibleApps.get().empty(),
          "the extension view presents the Figma empty collection rather than an app count");
    check(vm.emptyTitle.get() == "No extensions to show" && !vm.emptyDescription.get().empty(),
          "extensions have a collection-specific empty state");
    vm.showElements();
    check(vm.heading.get() == "Elements" && vm.count.get() == "Elements" && vm.visibleApps.get().empty(),
          "the elements view presents the Figma empty collection rather than an app count");
    check(vm.emptyTitle.get() == "No elements to show" && !vm.emptyDescription.get().empty(),
          "elements have a collection-specific empty state");
    vm.showAllApps();
    vm.setApps({{"dreamscapes", "Dreamscapes", "Images", "Installed", "Open", "iisacc", true, true}});
    check(vm.selectedId.get() == "dreamscapes", "removing a selected product chooses a remaining visible product");
    vm.resize(480, 720);
    check(vm.compact.get() && !vm.showDetail.get() && vm.searchWidth.get() <= vm.catalogWidth.get() &&
          vm.cardWidth.get() <= vm.catalogWidth.get(), "narrow layouts keep navigation and controls within the content width");
}
