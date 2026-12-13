#include "Society/Native/NativeFilesViewModel.h"
#include "Society/Native/NativeBackendWire.h"
#include <iiJson>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using ii::core::Value;
static void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
// Keep resolved fixture paths absolute on both Windows and POSIX hosts.
static std::string fixturePath(std::string value) {
#ifdef _WIN32
    if (value.starts_with("/fixture/") || value.starts_with("/source/") || value.starts_with("/external/")) value.insert(0, "C:");
#endif
    return value;
}
static Value json(const char *input) {
    std::string fixture(input);
#ifdef _WIN32
    for (std::size_t offset=0; (offset=fixture.find("/fixture",offset))!=std::string::npos; offset+=10)
        fixture.insert(offset,"C:");
#endif
    auto parsed = ii::json::parse(fixture);
    if (!parsed) throw std::runtime_error("bad fixture");
    return society::native::detail::protocolValue<Value>(*parsed);
}
static std::string text(const Value &value, const char *key) {
    auto found = value.find(key); check(bool(found), "missing field");
    auto string = found->get().get<std::string>(); check(bool(string), "not text");
    return string->get();
}
static Value response(std::string id, Value::Object fields) {
    fields.emplace("type", Value("result")); fields.emplace("id", Value(std::move(id)));
    fields.emplace("accepted", Value(true)); return Value(std::move(fields));
}
static void run() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest = [&](Value value) { sent.push_back(std::move(value)); return true; };
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    check(sent.size()==1 && text(sent.back(),"op")=="directoryOpen" && text(sent.back(),"path")=="Files", "open initial root");
    const auto openId=text(sent.back(),"id");
    vm.receive(response(openId, {{"directory",json(R"({"path":"Files","generation":"g1","revision":"r1","status":"ready","count":2})")}}));
    check(sent.size()==2 && text(sent.back(),"op")=="directoryPage", "request page");
    const auto pageId=text(sent.back(),"id");
    vm.receive(response(pageId, {{"generation",Value("g1")},{"revision",Value("r1")},{"offset",Value(0)},{"count",Value(2)},
        {"entries",json(R"([{"name":"Folder","path":"Files/Folder","directory":true,"size":"0","modified":""},{"name":"image.png","path":"Files/image.png","directory":false,"size":"12","modified":"2026-01-01T00:00:00Z"}])")}}));
    auto snapshot=vm.source->snapshot(); check(snapshot && (*snapshot)->rows.size()==2,"populate LVUI table");
    check((*snapshot)->columns[1].width==196 && (*snapshot)->columns[2].width==188 && (*snapshot)->columns[3].width==120,
          "the file table keeps the former date, kind, and size column widths");
    check((*snapshot)->rows[0].cells[0].value_type=="nodesfolder" &&
          (*snapshot)->rows[1].cells[0].value_type=="fileTypesimage",
          "file rows preserve the existing folder and image icon identities");
    check(vm.gridRows.get().size()==2 && vm.gridRows.get()[0].icon=="nodesfolder" &&
          vm.gridRows.get()[1].icon=="fileTypesimage", "grid rows use the same file-kind icons");
    vm.receive(json(R"({"type":"directoryChanged","directory":{"path":"Files","generation":"g1","revision":"r1","status":"loading","count":2}})"));
    vm.receive(json(R"({"type":"directoryChanged","directory":{"path":"Files","generation":"g1","revision":"r1","status":"ready","count":2}})"));
    check(vm.status.get()=="2 items", "restore status after unchanged refresh");
    vm.selected(lvui::TableSelection{{"Files/Folder","name"},{"Files/Folder","name"}});
    check(vm.canOpen.get(),"selected folder is openable"); vm.openSelected();
    check(sent.size()==3 && text(sent.back(),"path")=="Files/Folder", "navigate folder");
    const auto folderId=text(sent.back(),"id");
    vm.receive(response(pageId, {{"generation",Value("g1")},{"revision",Value("r1")},{"offset",Value(0)},{"count",Value(0)},{"entries",Value(Value::Array{})}}));
    snapshot=vm.source->snapshot(); check(snapshot && (*snapshot)->rows.empty(),"ignore late old page");
    vm.receive(response(folderId, {{"directory",json(R"({"path":"Files/Folder","generation":"g2","revision":"r2","status":"ready","count":0})")}}));
    check(vm.path.get()=="Files/Folder" && vm.canUp.get(),"folder state");
    const auto emptyId=text(sent.back(),"id");
    vm.receive(response(emptyId, {{"generation",Value("g2")},{"revision",Value("r2")},{"offset",Value(0)},{"count",Value(0)},{"entries",Value(Value::Array{})}}));
    check(vm.status.get()=="No items", "empty state");
    auto changed=json(R"({"type":"directoryChanged","directory":{"path":"Files/Folder","generation":"g2","revision":"r3","status":"ready","count":1}})");
    vm.receive(changed); const auto count=sent.size(); vm.receive(changed);
    check(sent.size()==count && text(sent.back(),"op")=="directoryPage", "coalesce duplicate revision");
    vm.disconnected(); check(!vm.canOpen.get() && vm.status.get()=="Society backend disconnected", "disconnection state");
}
static void fileJobs() {
    NativeFilesViewModel vm, second; std::vector<Value> sent, other;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    second.onRequest=[&](Value value){other.push_back(std::move(value));return true;};
    auto state=json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})");
    vm.receive(state); second.receive(state);
    check(text(sent[0],"id")!=text(other[0],"id"),"independent request IDs");
    vm.receive(response(text(sent[0],"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":1})")}}));
    auto page=text(sent.back(),"id");
    vm.receive(response(page,{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"one.png","path":"Files/one.png","directory":false,"size":"7"}])")}}));
    vm.selected(lvui::TableSelection{{"Files/one.png","name"},{"Files/one.png","name"}});
    check(vm.canRename.get() && vm.canTrash.get(),"file actions available");
    vm.renameEdited("../unsafe"); const auto before=sent.size(); vm.renameSelected();
    check(sent.size()==before,"reject invalid file name");
    vm.renameEdited("new.png"); vm.renameSelected();
    check(text(sent.back(),"op")=="fileOperation" && text(sent.back(),"action")=="rename"
          && text(sent.back(),"path")=="Files/one.png" && text(sent.back(),"argument")=="new.png","rename request");
    const auto requestId=text(sent.back(),"id");
    const std::string jobId="9e0da5c9-0903-4996-82e4-c474d795d313";
    vm.receive(response(requestId,{{"jobId",Value(jobId)},{"state",Value("queued")}}));
    check(vm.activity.get().find("queued")!=std::string::npos,"queued is not yet durable");
    vm.receive(json(R"({"type":"fileJobChanged","jobId":"9e0da5c9-0903-4996-82e4-c474d795d313","container":"/fixture/Society","state":"recorded"})"));
    check(vm.activity.get().find("recorded")!=std::string::npos,"durable job acknowledged");
    bool reconnectRequested=false; vm.onReconnect=[&]{reconnectRequested=true;};
    vm.disconnected(); check(vm.canReconnect.get(),"offer reconnect"); vm.reconnect();
    check(reconnectRequested && !vm.canReconnect.get(),"explicit reconnect"); vm.receive(state);
    check(text(sent.back(),"op")=="fileJobStatus" && text(sent.back(),"jobId")==jobId,"recover active job on reconnect");
    auto query=text(sent.back(),"id");
    vm.receive(Value(Value::Object{{"type",Value("result")},{"id",Value(query)},{"accepted",Value(false)},{"error",Value("not recorded yet")}}));
    const auto beforeRetry=sent.size(); vm.refresh();
    check(sent.size()==beforeRetry+1 && text(sent.back(),"op")=="fileJobStatus" && text(sent.back(),"id")!=query,
          "retry status for queued job"); query=text(sent.back(),"id");
    vm.receive(response(query,{{"job",json(R"({"state":"attention","path":"","error":""})")}}));
    check(vm.activity.get().find(jobId)!=std::string::npos,"uncertain job remains identifiable");
    const auto beforeRecheck=sent.size(); vm.refresh();
    check(sent.size()==beforeRecheck+1 && text(sent.back(),"op")=="fileJobStatus","uncertain job remains queryable");
    query=text(sent.back(),"id");
    vm.receive(json(R"({"type":"fileJobChanged","jobId":"9e0da5c9-0903-4996-82e4-c474d795d313","container":"/fixture/Society","state":"finished","path":"Files/new.png","error":"Index update failed"})"));
    check(vm.activity.get().find("Files/new.png")!=std::string::npos && vm.activity.get().find("Index update failed")!=std::string::npos,
          "partial outcome retains path and failure");
    const auto finalActivity=vm.activity.get();
    vm.receive(response(query,{{"job",json(R"({"state":"running","path":"","error":""})")}}));
    check(vm.activity.get()==finalActivity,"late job status cannot replace a completed result");
    const auto beforeFailureCheck=sent.size(); vm.refresh();
    check(sent.size()==beforeFailureCheck+1 && text(sent.back(),"op")=="fileJobStatus"
          && text(sent.back(),"jobId")==jobId,"failed operation remains queryable after its completion event");
    vm.receive(response(text(sent.back(),"id"),{{"job",json(R"({"state":"attention","path":"Files/new.png","error":"Index update failed"})")}}));
    check(vm.activity.get().find(jobId)!=std::string::npos,"ambiguous operation keeps its identity");
    const auto beforeResolved=sent.size(); vm.refresh();
    check(sent.size()==beforeResolved+1 && text(sent.back(),"op")=="fileJobStatus","ambiguous operation can be checked again");
    vm.receive(response(text(sent.back(),"id"),{{"job",json(R"({"state":"partial","path":"Files/new.png","error":"Index update failed"})")}}));
    const auto afterResolved=sent.size(); vm.refresh();
    check(sent.size()==afterResolved,"resolved operation is retired");
}
static void sections() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.showModels(); check(text(sent.back(),"path")=="Models" && vm.modelsActive.get(),"models root");
    auto id=text(sent.back(),"id");
    vm.receive(response(id,{{"directory",json(R"({"path":"Models","generation":"gm","revision":"rm","status":"ready","count":1})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("gm")},{"revision",Value("rm")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"LLM","path":"Models/LLM","directory":true,"size":"0"}])")}}));
    vm.selected(lvui::TableSelection{{"Models/LLM","name"},{"Models/LLM","name"}}); vm.openSelected();
    check(text(sent.back(),"path")=="Models/LLM","model category navigation");
    vm.showDeleted(); check(text(sent.back(),"path")=="Deleted" && vm.deletedActive.get(),"deleted root");
    vm.showFiles(); check(text(sent.back(),"path")=="Files" && vm.filesActive.get(),"files root");
}
static void integratedSections() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.setStorageSections({{"files", "Files", "Files", "database"},
                           {"photos", "Photos", "Photos", "fileTypesimage"},
                           {"bad", "Invalid", "../outside", "database"}});
    check(vm.storageSections.get()[0].selected, "provider snapshot marks the existing root");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.activateStorageSection("photos");
    check(text(sent.back(),"path")=="Photos" && vm.storageSections.get()[1].selected,
          "selecting a supplied section opens its real directory");
    const auto before=sent.size();
    vm.activateStorageSection("missing"); vm.activateStorageSection("bad");
    check(sent.size()==before && vm.path.get()=="Photos", "unknown or unsafe section identities are rejected");
    check(vm.navigateRelative("Files/Folder") && vm.path.get()=="Files/Folder" &&
          vm.storageSections.get()[0].selected && text(sent.back(),"path")=="Files/Folder",
          "an authorized section-relative action updates the visible model and requests its directory");
    const auto afterNavigation=sent.size();
    check(!vm.navigateRelative("Files/../Photos") && !vm.navigateRelative("/Files") &&
          !vm.navigateRelative("Missing/Folder") && !vm.navigateRelative("Files//Folder") &&
          sent.size()==afterNavigation && vm.path.get()=="Files/Folder",
          "unsafe or unknown navigation leaves the visible model unchanged");
    vm.resizeStorage(1100,664);
    check(vm.navigationWidth.get()==228 && vm.tableWidth.get()==872 && vm.tableHeight.get()==632,
          "the integrated view follows the reference dimensions");
    vm.showFiles(); vm.resizeStorage(1440,844);
    check(vm.fileControlsVisible.get() && vm.showInspectorPanel.get() && vm.browserWidth.get()==844 &&
          vm.inspectorWidth.get()==296 && vm.fileSearchWidth.get()==205,
          "wide Files restores the original browser, search and inspector widths");
    vm.resizeStorage(1100,664);
    check(!vm.showInspectorPanel.get() && vm.browserWidth.get()==824 && vm.fileControlsVisible.get(),
          "narrow Files retains its controls and gives the browser the remaining width");
    vm.showModels();
    check(!vm.fileControlsVisible.get() && !vm.showInspectorPanel.get() && vm.browserWidth.get()==872,
          "other storage sections retain their own full-width content");
}
static void additionalFileActions() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":1})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"one.txt","path":"Files/one.txt","directory":false,"size":"7"}])")}}));
    check(vm.canCreateFolder.get(),"folder creation available in files");
    vm.showCreateFolder(); vm.folderEdited("../bad"); const auto beforeInvalid=sent.size(); vm.createFolder();
    check(sent.size()==beforeInvalid,"invalid folder name rejected");
    vm.folderEdited("Artwork"); vm.createFolder();
    check(text(sent.back(),"action")=="create-directory" && text(sent.back(),"path")=="Files"
          && text(sent.back(),"argument")=="Artwork","create folder in current directory");
    vm.selected(lvui::TableSelection{{"Files/one.txt","name"},{"Files/one.txt","name"}});
    check(vm.canDuplicate.get(),"duplicate available"); vm.duplicateSelected();
    check(text(sent.back(),"action")=="duplicate" && text(sent.back(),"path")=="Files/one.txt","duplicate submitted");
    vm.showDeleted();
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Deleted","generation":"d","revision":"r","status":"ready","count":1})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("d")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"old.txt","path":"Deleted/old.txt","directory":false,"size":"7"}])")}}));
    vm.selected(lvui::TableSelection{{"Deleted/old.txt","name"},{"Deleted/old.txt","name"}});
    check(!vm.canCreateFolder.get() && !vm.canDuplicate.get() && vm.canRemove.get(),"deleted actions differ");
    const auto beforeConfirm=sent.size(); vm.removeSelected(); check(sent.size()==beforeConfirm,"permanent removal needs confirmation");
    vm.showRemove(); check(vm.removeOpen.get(),"permanent removal confirmation opens"); vm.removeSelected();
    check(text(sent.back(),"action")=="remove" && text(sent.back(),"path")=="Deleted/old.txt","confirmed permanent removal submitted");
}
static void queryAndSort() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::string publishedQuery="unchanged";
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onSearchChanged=[&](const std::string &value){publishedQuery=value;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.searchEdited("Alpha"); vm.search();
    check(text(sent.back(),"path")=="Files" && text(sent.back(),"query")=="Alpha", "search current folder");
    vm.fileSearchEdited("Beta");
    check(text(sent.back(),"query")=="Beta" && publishedQuery=="Beta",
          "the restored Files search applies immediately and synchronizes the host search");
    vm.sortKind(); check(text(sent.back(),"sort")=="kind","sort by kind");
    vm.sortKind();
    const auto descending=sent.back().find("descending");
    check(descending && descending->get().get<bool>() && descending->get().get<bool>()->get(),"toggle sort direction");
    vm.showModels();
    check(text(sent.back(),"path")=="Models" && text(sent.back(),"query").empty() && publishedQuery.empty(),
          "navigation clears search and informs the toolbar coordinator");
}
static void selectionSurvivesDirectoryRefresh() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::vector<std::string> restored;
    vm.formatFileDate=[](const std::string &value){return value.empty()?std::string("—"):"local "+value;};
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onRestoreGridSelection=[&](const auto &keys){restored=keys;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    const auto page=[&](const char *generation,const char *revision,const char *entries,int count) {
        vm.receive(response(text(sent.back(),"id"),{{"directory",Value(Value::Object{
            {"path",Value("Files")},{"generation",Value(generation)},{"revision",Value(revision)},
            {"status",Value("ready")},{"count",Value(count)}})}}));
        vm.receive(response(text(sent.back(),"id"),{{"generation",Value(generation)},{"revision",Value(revision)},
            {"offset",Value(0)},{"count",Value(count)},{"entries",json(entries)}}));
    };
    page("g1","r1",R"([{"name":"a","path":"Files/a","directory":false},{"name":"b","path":"Files/b","directory":false,"modified":"2026-12-11T00:00:00Z"}])",2);
    vm.selected(lvui::TableSelection{{"Files/b","name"},{"Files/b","name"}});
    const auto initial=vm.source->snapshot();
    check(initial && (*initial)->rows[1].cells[1].text=="local 2026-12-11T00:00:00Z" &&
          vm.inspectorModified.get()=="local 2026-12-11T00:00:00Z", "the host formats table and inspector timestamps consistently");
    vm.sortDate();
    page("g2","r2",R"([{"name":"b","path":"Files/b","directory":false},{"name":"a","path":"Files/a","directory":false}])",2);
    auto selection=vm.controller.get()->selected_rows();
    check(selection && *selection==std::vector<std::string>{"Files/b"} && vm.inspectorTitle.get()=="b",
          "sorting restores the selected path in the reordered table page");
    vm.showGrid(); vm.sortKind();
    page("g3","r3",R"([{"name":"a","path":"Files/a","directory":false},{"name":"b","path":"Files/b","directory":false}])",2);
    check(vm.inspectorTitle.get()=="b" && restored==std::vector<std::string>{vm.gridRows.get()[1].id},
          "sorting restores the new grid key for the same selected path");
    vm.fileSearchEdited("a");
    page("g4","r4",R"([{"name":"a","path":"Files/a","directory":false}])",1);
    check(!vm.inspectorVisible.get() && restored.empty(),"a filtered-out selection is not restored");
    vm.gridSelected({vm.gridRows.get().front().id});
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/OtherSociety"}})"));
    page("g5","r5",R"([{"name":"a","path":"Files/a","directory":false}])",1);
    check(!vm.inspectorVisible.get() && restored.empty(),"a different container never inherits a matching selected path");
}
static void continuousDirectory() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    std::vector<std::vector<std::pair<std::string,std::string>>> decoded;
    std::vector<std::string> copied;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onThumbnails=[&](auto items){decoded.push_back(std::move(items));};
    vm.onCopyFiles=[&](const auto &paths)->std::optional<std::string>{copied=paths;return {};};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":130})")}}));
    const auto fill=[&](int offset,int count) {
        const auto request=sent.back();
        const auto field=request.find("offset");
        check(field && field->get().get<std::uint64_t>() && field->get().get<std::uint64_t>()->get()==std::uint64_t(offset),
              "directory pages are requested in order");
        Value::Array entries;
        for (int index=offset;index<offset+count;++index) {
            const auto name="image-"+std::to_string(index)+".png";
            entries.emplace_back(Value::Object{{"name",Value(name)},{"path",Value("Files/"+name)},
                {"directory",Value(false)},{"suffix",Value("png")},{"resident",Value(true)}});
        }
        vm.receive(response(text(request,"id"),{{"generation",Value("g")},{"revision",Value("r")},
            {"offset",Value(offset)},{"count",Value(130)},{"entries",Value(std::move(entries))}}));
    };
    fill(0,64); check(vm.source->snapshot().value()->rows.empty() && text(sent.back(),"op")=="directoryPage",
                      "a partial snapshot is not exposed as a complete directory");
    fill(64,64); fill(128,2);
    const auto snapshot=vm.source->snapshot();
    check(snapshot && (*snapshot)->rows.size()==130 && vm.gridRows.get().size()==130 &&
          !vm.canNext.get() && !vm.canPrevious.get() && vm.filesSummary.get()=="130 items · 0 folders · 130 files · 0 selected",
          "bounded daemon pages form one continuous Files listing");
    vm.selectAll();
    check(vm.canCopyFiles.get() && !vm.canTrash.get() && vm.filesSummary.get().find("Select up to 64 for file changes")!=std::string::npos,
          "a large selection can be copied while file-changing jobs respect their existing bound");
    vm.copySelected();
    for (const auto [offset,count]:std::vector<std::pair<int,int>>{{0,64},{64,64},{128,2}}) {
        const auto request=sent.back();
        const auto *selected=request.find("paths") ? &request.find("paths")->get() : nullptr;
        check(selected && selected->get<Value::Array>() && selected->get<Value::Array>()->get().size()==std::size_t(count),
              "large file selections are resolved in bounded batches");
        Value::Array resolved;
        for (int index=offset;index<offset+count;++index) resolved.emplace_back(fixturePath("/fixture/Society/Files/image-")+std::to_string(index)+".png");
        vm.receive(response(text(request,"id"),{{"generation",Value("g")},{"revision",Value("r")},{"paths",Value(std::move(resolved))}}));
        if (offset<128) check(copied.empty(),"copy waits for all validated batches");
    }
    check(copied.size()==130 && copied.back()==fixturePath("/fixture/Society/Files/image-129.png"),
          "copy receives the complete validated selection in order");
    copied.clear(); vm.copySelected(); const auto interrupted=sent.back();
    Value::Array firstCopyBatch;
    for (int index=0;index<64;++index) firstCopyBatch.emplace_back(fixturePath("/fixture/Society/Files/image-")+std::to_string(index)+".png");
    vm.receive(response(text(interrupted,"id"),{{"generation",Value("g")},{"revision",Value("r")},{"paths",Value(std::move(firstCopyBatch))}}));
    const auto obsoleteBatch=text(sent.back(),"id");
    vm.selected(lvui::TableSelection{{"Files/image-0.png","name"},{"Files/image-0.png","name"}});
    Value::Array obsoletePaths;
    for (int index=64;index<128;++index) obsoletePaths.emplace_back(fixturePath("/fixture/Society/Files/image-")+std::to_string(index)+".png");
    vm.receive(response(obsoleteBatch,{{"generation",Value("g")},{"revision",Value("r")},{"paths",Value(std::move(obsoletePaths))}}));
    check(copied.empty(),"selection changes discard an unfinished multi-batch file action");
    (void)vm.controller.get()->clear_selection(); vm.selected({});
    vm.showGrid();
    const auto firstResolve=sent.back();
    const auto *firstPaths=firstResolve.find("paths") ? &firstResolve.find("paths")->get() : nullptr;
    check(firstPaths && firstPaths->get<Value::Array>() && firstPaths->get<Value::Array>()->get().size()==64,
          "initial image resolution is bounded to the daemon's request limit");
    const auto last=vm.gridRows.get().back().id;
    vm.gridVisibleChanged({last});
    Value::Array firstResolved;
    for (int index=0;index<64;++index) firstResolved.emplace_back(fixturePath("/fixture/Society/Files/image-")+std::to_string(index)+".png");
    vm.receive(response(text(firstResolve,"id"),{{"generation",Value("g")},{"revision",Value("r")},{"paths",Value(std::move(firstResolved))}}));
    const auto nextResolve=sent.back();
    const auto *nextPaths=nextResolve.find("paths") ? &nextResolve.find("paths")->get() : nullptr;
    check(nextPaths && nextPaths->get<Value::Array>() && nextPaths->get<Value::Array>()->get().size()==1 && decoded.size()==1,
          "a viewport change during resolution schedules only the newly visible image");
    vm.receive(response(text(nextResolve,"id"),{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/image-129.png"])")}}));
    check(decoded.size()==2 && decoded.back().size()==1 && decoded.back()[0].first==last,
          "the visible image keeps its row identity across page boundaries");

    NativeFilesViewModel stale; std::vector<Value> requests;
    stale.onRequest=[&](Value value){requests.push_back(std::move(value));return true;};
    stale.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    stale.receive(response(text(requests.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"old","revision":"r1","status":"ready","count":65})")}}));
    Value::Array oldFirst;
    for (int index=0;index<64;++index) {
        const auto name="old-"+std::to_string(index);
        oldFirst.emplace_back(Value::Object{{"name",Value(name)},{"path",Value("Files/"+name)},{"directory",Value(false)}});
    }
    stale.receive(response(text(requests.back(),"id"),{{"generation",Value("old")},{"revision",Value("r1")},
        {"offset",Value(0)},{"count",Value(65)},{"entries",Value(std::move(oldFirst))}}));
    const auto oldSecond=text(requests.back(),"id");
    stale.fileSearchEdited("new"); const auto newOpen=text(requests.back(),"id");
    stale.receive(response(oldSecond,{{"generation",Value("old")},{"revision",Value("r1")},{"offset",Value(64)},
        {"count",Value(65)},{"entries",json(R"([{"name":"old-64","path":"Files/old-64","directory":false}])")}}));
    stale.receive(response(newOpen,{{"directory",json(R"({"path":"Files","generation":"new","revision":"r2","status":"ready","count":1})")}}));
    stale.receive(response(text(requests.back(),"id"),{{"generation",Value("new")},{"revision",Value("r2")},
        {"offset",Value(0)},{"count",Value(1)},{"entries",json(R"([{"name":"new","path":"Files/new","directory":false}])")}}));
    const auto fresh=stale.source->snapshot();
    check(fresh && (*fresh)->rows.size()==1 && (*fresh)->rows.front().key=="Files/new",
          "a changed query discards the old partial snapshot and late pages");
}
static void directoryWindowLimit() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    const auto count=lvui::table_maximum_rows+1;
    vm.receive(response(text(sent.back(),"id"),{{"directory",Value(Value::Object{
        {"path",Value("Files")},{"generation",Value("large")},{"revision",Value("r")},{"status",Value("ready")},{"count",Value(count)}})}}));
    for (std::size_t offset=0;offset<lvui::table_maximum_rows;offset+=64) {
        Value::Array entries;
        for (auto index=offset;index<offset+64;++index) {
            const auto name="file-"+std::to_string(index);
            entries.emplace_back(Value::Object{{"name",Value(name)},{"path",Value("Files/"+name)},{"directory",Value(false)}});
        }
        vm.receive(response(text(sent.back(),"id"),{{"generation",Value("large")},{"revision",Value("r")},
            {"offset",Value(offset)},{"count",Value(count)},{"entries",Value(std::move(entries))}}));
    }
    auto snapshot=vm.source->snapshot();
    check(snapshot && (*snapshot)->rows.size()==lvui::table_maximum_rows && vm.canNext.get() && !vm.canPrevious.get(),
          "only the SDK's maximum row window requires another navigation step");
    vm.next();
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("large")},{"revision",Value("r")},
        {"offset",Value(lvui::table_maximum_rows)},{"count",Value(count)},
        {"entries",json(R"([{"name":"last","path":"Files/last","directory":false}])")}}));
    snapshot=vm.source->snapshot();
    check(snapshot && (*snapshot)->rows.size()==1 && (*snapshot)->rows.front().key=="Files/last" &&
          vm.canPrevious.get() && !vm.canNext.get(),"the remaining item is reachable beyond the SDK row limit");
}
static void fileActivation() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::string opened;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onOpenFile=[&](const std::string &path)->std::optional<std::string>{opened=path;return {};};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":1})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"one.png","path":"Files/one.png","directory":false,"size":"7"}])")}}));
    vm.selected(lvui::TableSelection{{"Files/one.png","name"},{"Files/one.png","name"}});
    check(vm.canOpen.get(),"a file can be opened");
    const auto beforeActivation=sent.size(); vm.activateTableRow("Files/other.png");
    check(sent.size()==beforeActivation,"a stale table activation cannot open another file");
    vm.activateTableRow("Files/one.png");
    const auto id=text(sent.back(),"id"); check(text(sent.back(),"op")=="directoryActivate","ask container to prepare the file");
    vm.receive(response(id,{}));
    vm.receive(Value(Value::Object{{"type",Value("directoryActivated")},{"id",Value(id)},{"generation",Value("g")},
        {"relative",Value("Files/one.png")},{"path",Value(fixturePath("/fixture/Society/Files/one.png"))},{"error",Value("")}}));
    check(opened==fixturePath("/fixture/Society/Files/one.png"),"open the prepared file");
    vm.openSelected(); const auto late=text(sent.back(),"id"); vm.showModels();
    opened.clear(); vm.receive(Value(Value::Object{{"type",Value("directoryActivated")},{"id",Value(late)},{"generation",Value("g")},
        {"relative",Value("Files/one.png")},{"path",Value(fixturePath("/fixture/Society/Files/one.png"))},{"error",Value("")}}));
    check(opened.empty(),"ignore a result from a previous directory");
}
static void rangeActions() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":3})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(3)},
        {"entries",json(R"([{"name":"a","path":"Files/a","directory":false},{"name":"b","path":"Files/b","directory":false},{"name":"c","path":"Files/c","directory":false}])")}}));
    check(vm.controller.get()->mode().value()==lvui::TableSelectionMode::rows,"table must allow non-contiguous row selection");
    vm.selected(lvui::TableSelection{{"Files/c","name"},{"Files/a","name"}});
    check(vm.canTrash.get() && vm.canDuplicate.get() && !vm.canOpen.get() && !vm.canRename.get(),"range capabilities");
    const auto before=sent.size(); vm.trashSelected();
    check(sent.size()==before+3,"range submits one job per file");
    check(text(sent[before],"path")=="Files/a" && text(sent[before+1],"path")=="Files/b"
          && text(sent[before+2],"path")=="Files/c","range ordering and paths");
    vm.showMove(); check(vm.moveOpen.get(),"move dialog opens");
    vm.moveEdited("Files/../escape"); const auto beforeInvalidMove=sent.size(); vm.moveSelected();
    check(sent.size()==beforeInvalidMove,"reject an escaping destination");
    vm.moveEdited("Files/destination"); vm.moveSelected();
    check(sent.size()==beforeInvalidMove+3 && text(sent[beforeInvalidMove],"action")=="move"
          && text(sent[beforeInvalidMove],"argument")=="Files/destination"
          && text(sent[beforeInvalidMove+2],"path")=="Files/c","move every selected file to requested directory");
    vm.showMove(); vm.selected(lvui::TableSelection{{"Files/a","name"},{"Files/a","name"}});
    check(!vm.moveOpen.get(),"selection change cancels move dialog");
    const auto rejected=text(sent[before+1],"id"), accepted=text(sent[before+2],"id");
    vm.receive(Value(Value::Object{{"type",Value("result")},{"id",Value(rejected)},{"accepted",Value(false)},{"error",Value("locked")}}));
    vm.receive(response(accepted,{{"jobId",Value("job-c")},{"state",Value("queued")}}));
    check(vm.errors.get().find("Files/b")!=std::string::npos && vm.errors.get().find("locked")!=std::string::npos,
          "individual failure remains visible after another item queues");
    vm.clearErrors(); check(vm.errors.get().empty(),"individual failures can be dismissed");
    for (int i=0;i<40;++i) {
        vm.trashSelected(); const auto id=text(sent.back(),"id");
        vm.receive(Value(Value::Object{{"type",Value("result")},{"id",Value(id)},{"accepted",Value(false)},
            {"error",Value("failure "+std::to_string(i))}}));
    }
    check(vm.errors.get().find("failure 0")!=std::string::npos && vm.errors.get().find("failure 39")!=std::string::npos,
          "all failures from a selected page remain available");
    check(vm.errorCountLabel.get()=="40 / 40" && vm.currentError.get().find("failure 39")!=std::string::npos,
          "latest failure and count are visible");
    for (int i=0;i<39;++i) vm.previousError();
    check(vm.errorCountLabel.get()=="1 / 40" && vm.currentError.get().find("failure 0")!=std::string::npos,
          "previous error navigation reaches first failure");
    vm.showDeleted();
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Deleted","generation":"gd","revision":"rd","status":"ready","count":2})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("gd")},{"revision",Value("rd")},{"offset",Value(0)},{"count",Value(2)},
        {"entries",json(R"([{"name":"a","path":"Deleted/a","directory":false},{"name":"b","path":"Deleted/b","directory":false}])")}}));
    const lvui::TableSelection both{{"Deleted/a","name"},{"Deleted/b","name"}};
    vm.selected(both); vm.showRemove(); check(vm.removeOpen.get(),"range removal confirmation opens");
    vm.selected(lvui::TableSelection{{"Deleted/a","name"},{"Deleted/a","name"}});
    check(!vm.removeOpen.get(),"changing selection closes removal confirmation");
    const auto beforeRemove=sent.size(); vm.removeSelected(); check(sent.size()==beforeRemove,"changed selection is not deleted");
    vm.selected(both); vm.showRemove(); vm.removeSelected();
    check(sent.size()==beforeRemove+2 && text(sent[beforeRemove],"path")=="Deleted/a"
          && text(sent[beforeRemove+1],"path")=="Deleted/b","confirmed range removal submits selected files");
}
static void selectAllRows() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    check(!vm.canSelectAll.get(),"nothing to select before a page arrives");
    vm.selectAll(); check(!vm.canTrash.get(),"select all without rows is ignored");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":3})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(3)},
        {"entries",json(R"([{"name":"a","path":"Files/a","directory":false},{"name":"b","path":"Files/b","directory":false},{"name":"c","path":"Files/c","directory":false}])")}}));
    check(vm.canSelectAll.get(),"a populated table page can be selected entirely");
    vm.selected(lvui::TableSelection{{"Files/b","name"},{"Files/b","name"}});
    vm.selectAll();
    const auto selection=vm.controller.get()->selection().value();
    check(selection && selection->anchor.row=="Files/a" && selection->current.row=="Files/c",
          "select all anchors the table range on the first row and extends to the last");
    check(!vm.canSelectAll.get() && vm.canTrash.get() && !vm.canOpen.get() && !vm.canRename.get(),
          "every row is selected and only multi-item actions remain");
    const auto before=sent.size(); vm.trashSelected();
    check(sent.size()==before+3 && text(sent[before],"path")=="Files/a" && text(sent[before+2],"path")=="Files/c",
          "the whole page is submitted in table order");
    vm.selected(lvui::TableSelection{{"Files/a","name"},{"Files/a","name"}});
    vm.showGrid(); check(!vm.canSelectAll.get(),"the grid keeps its native Cmd/Ctrl+A selection");
    vm.selectAll(); check(vm.canTrash.get() && vm.inspectorTitle.get()=="a","select all does not touch the grid selection");
}
static void storageRibbon() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::vector<std::string> gridSelection, copiedPaths;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onRestoreGridSelection=[&](const auto &keys){gridSelection=keys;};
    vm.onChooseFiles=[]{};
    vm.onCopyFiles=[](const auto &)->std::optional<std::string>{return {};};
    vm.onCopyPaths=[&](const auto &paths)->std::optional<std::string>{copiedPaths=paths;return {};};
    vm.onReadFiles=[](auto &)->std::optional<std::string>{return {};};
    vm.onShareFiles=[](const auto &)->std::optional<std::string>{return {};};
    vm.resizeStorage(1440,844);
    check(vm.ribbonHeight.get()==159 && vm.storageContentHeight.get()==653,
          "the Figma ribbon reserves space above the Files and inspector panels");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":3})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(3)},
        {"entries",json(R"([{"name":"a","path":"Files/a","directory":false,"resident":true},{"name":"b","path":"Files/b","directory":false},{"name":"c","path":"Files/c","directory":false}])")}}));
    const auto enabled=[&](const std::string &id){
        for (const auto &group:vm.ribbonGroups.get()) for (const auto &action:group.actions)
            if (action.id==id) return action.enabled;
        return false;
    };
    check(vm.ribbonGroups.get().size()==5 && enabled("select-all") && !enabled("delete"),
          "Home exposes its Figma groups and requires a selection for deletion");
    const auto disabledDelete=vm.ribbonAction("delete");
    const auto before=sent.size(); disabledDelete(); check(sent.size()==before,"disabled commands do not dispatch");
    vm.ribbonAction("select-all")();
    check(!enabled("select-all") && enabled("delete") && vm.inspectorTitle.get()=="3 items selected",
          "ribbon selection uses the table page and updates command availability");
    vm.ribbonAction("invert")(); check(!vm.inspectorVisible.get(),"inverting an entirely selected table clears it");
    vm.selected(lvui::TableSelection{{"Files/b","name"},{"Files/b","name"}});
    check(enabled("copy-path"),"Copy path requires a current selection and an injected clipboard adapter");
    vm.ribbonAction("copy-path")();
    const auto stalePathRequest=text(sent.back(),"id");
    check(text(sent.back(),"op")=="directoryResolve","Copy path resolves the current selection through the daemon");
    vm.selected(lvui::TableSelection{{"Files/a","name"},{"Files/a","name"}});
    vm.receive(response(stalePathRequest,{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",Value(Value::Array{Value(fixturePath("/fixture/Society/Files/b"))})}}));
    check(copiedPaths.empty(),"a path response cannot copy a selection that changed while resolving");
    vm.selected(lvui::TableSelection{{"Files/b","name"},{"Files/b","name"}});
    vm.ribbonAction("copy-path")(); const auto currentPathRequest=text(sent.back(),"id");
    vm.receive(response(currentPathRequest,{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",Value(Value::Array{Value(fixturePath("/fixture/Society/Files/b"))})}}));
    check(copiedPaths==std::vector<std::string>{fixturePath("/fixture/Society/Files/b")},
          "Copy path passes only the daemon-validated absolute path to the host");
    vm.ribbonAction("invert")();
    check(vm.controller.get()->selected_rows().value()==std::vector<std::string>({"Files/a","Files/c"}),
          "table inversion preserves the ordered non-contiguous complement");
    vm.showGrid(); vm.ribbonAction("clear")();
    check(gridSelection.empty() && !vm.inspectorVisible.get(),"Clear updates the host grid navigator and the model");
    vm.ribbonAction("select-all")(); check(gridSelection.size()==3 && vm.inspectorTitle.get()=="3 items selected",
          "Select all updates the host grid navigator and the model");
    vm.ribbonAction("invert")(); check(gridSelection.empty() && !vm.inspectorVisible.get(),
          "grid inversion uses the current page keys");
    vm.selectRibbonTab(1); check(vm.ribbonGroups.get().front().label=="Share" && !enabled("copy-link"),
          "Share retains the original groups and disables unavailable services");
    vm.selectRibbonTab(2); check(enabled("list") && enabled("grid"),"View exposes the actual layout controls");
    vm.ribbonAction("list")(); check(!vm.gridActive.get(),"the View ribbon switches to the table");
    int sortRequests=0; vm.onSortMenu=[&]{++sortRequests;}; vm.ribbonAction("sort")();
    check(sortRequests==1,"Sort by delegates popup presentation to the host");
    vm.selectRibbonTab(3); check(vm.ribbonGroups.get().front().label=="Resource" && !enabled("commit"),
          "Manage does not claim unsupported revision operations");
    vm.selectRibbonTab(4); check(enabled("add-import-files"),"Add uses the injected file chooser");
    vm.selectRibbonTab(5); check(vm.ribbonSearchActive.get() && vm.ribbonSearchScope.get()=="Current view: Files",
          "Search displays the current provider directory");
    vm.fileSearchEdited("sample"); check(text(sent.back(),"query")=="sample","ribbon search uses the existing directory query");
    vm.resetRibbonSearch(); check(text(sent.back(),"query").empty() && vm.searchDraft.get().empty(),
          "Reset clears both the query and the shared field");
    vm.selectRibbonTab(99); check(vm.ribbonTabIndex.get()==5,"invalid tab indices cannot change the active ribbon");
    vm.showModels(); check(vm.ribbonHeight.get()==0 && vm.storageContentHeight.get()==vm.tableHeight.get(),
          "non-Files sections recover their full content height");
}
static void rowsAndEditCommands() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    std::vector<std::string> copied;
    vm.onCopyFiles=[&](const std::vector<std::string> &paths)->std::optional<std::string>{copied=paths;return std::nullopt;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":4})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(4)},
        {"entries",json(R"([{"name":"a","path":"Files/a","directory":false},{"name":"b","path":"Files/b","directory":false},{"name":"c","path":"Files/c","directory":false},{"name":"d","path":"Files/d","directory":false}])")}}));
    const auto table=vm.controller.get();
    // Cmd/Ctrl-click toggles rows; the view model follows the controller's row set.
    (void)table->select({"Files/a","name"}); (void)table->select({"Files/c","name"},false,true);
    vm.selected(*table->selection());
    check(vm.canTrash.get() && !vm.canRename.get(),"two separate rows are selected");
    auto before=sent.size(); vm.editCommand(lvui::EditCommand::delete_selection);
    check(sent.size()==before+2 && text(sent[before],"path")=="Files/a" && text(sent[before+1],"path")=="Files/c",
          "delete shortcut trashes only the toggled rows in table order");
    (void)table->select({"Files/d","name"},false,true); (void)table->select({"Files/a","name"},false,true);
    vm.selected(*table->selection());
    before=sent.size(); vm.editCommand(lvui::EditCommand::copy);
    check(sent.size()==before+1 && text(sent.back(),"op")=="directoryResolve","copy shortcut resolves the selected rows");
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/c","/fixture/Society/Files/d"])")}}));
    check(copied.size()==2 && copied.back()==fixturePath("/fixture/Society/Files/d"),"copy shortcut reaches the clipboard handler with c and d only");
    before=sent.size(); vm.editCommand(lvui::EditCommand::cut);
    check(sent.size()==before,"cut is not a file action");
    // Send to device resolves the rows and asks the daemon to upload them.
    check(!vm.canSendToDevice.get(),"sending needs a connected device");
    vm.setStorageTargets({{"desk","Desk","device","","peer-1",false}},{},{});
    check(vm.canSendToDevice.get(),"a connected device enables Send to device");
    vm.showSendToDevice(); check(vm.sendOpen.get(),"Send to device sheet opens");
    vm.sendAction("desk")();
    check(!vm.sendOpen.get() && text(sent.back(),"op")=="directoryResolve","choosing a device resolves the selection");
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/c","/fixture/Society/Files/d"])")}}));
    check(text(sent.back(),"op")=="storageNetworkUpload" && text(sent.back(),"peer")=="peer-1","upload goes to the chosen peer");
    vm.receive(response(text(sent.back(),"id"),{}));
    check(vm.activity.get()=="Sending files to the device","accepted upload is reported");
}
static void gridActions() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    std::vector<std::string> restored;
    vm.onRestoreGridSelection=[&](const auto &keys){restored=keys;};
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":3})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(3)},
        {"entries",json(R"([{"name":"a","path":"Files/a","directory":false},{"name":"b","path":"Files/b","directory":false},{"name":"c","path":"Files/c","directory":false}])")}}));
    const auto rows=vm.gridRows.get(); check(rows.size()==3,"grid uses current directory page");
    vm.showGrid(); check(vm.gridActive.get(),"show grid");
    vm.fileContextAction(rows[1].id)();
    check(restored==std::vector<std::string>{rows[1].id} && vm.inspectorPath.get()=="Files/b",
          "a file tile context request selects the clicked row");
    vm.fileContextAction("stale-row-id")();
    check(restored==std::vector<std::string>{rows[1].id} && vm.inspectorPath.get()=="Files/b",
          "an unknown context key cannot redirect a file action");
    vm.gridSelected({rows[0].id,rows[2].id});
    vm.fileContextAction(rows[0].id)();
    check(vm.inspectorTitle.get()=="2 items selected", "a selected context tile keeps its multi-selection");
    const auto before=sent.size(); vm.trashSelected();
    check(sent.size()==before+2 && text(sent[before],"path")=="Files/a" && text(sent[before+1],"path")=="Files/c",
          "grid submits only individually selected items");
    vm.showList();
    const auto selected=vm.controller.get()->selected_rows();
    check(vm.canTrash.get() && !vm.gridActive.get() && selected && *selected==std::vector<std::string>{"Files/a","Files/c"},
          "switching to the table restores the exact non-contiguous selection");
    vm.showGrid();
    check(restored==std::vector<std::string>{rows[0].id,rows[2].id} && vm.inspectorTitle.get()=="2 items selected",
          "switching to the grid restores its page-scoped keys and inspector");
    vm.gridSelected({"stale-row-id"}); check(!vm.canTrash.get(),"stale grid key is ignored");
    vm.receive(json(R"({"type":"directoryChanged","directory":{"path":"Files","generation":"g","revision":"r2","status":"ready","count":1}})"));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r2")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"a","path":"Files/a","directory":false}])")}}));
    vm.gridSelected({rows[0].id}); check(!vm.canTrash.get(),"keys from an older grid revision are ignored");
    vm.fileContextAction(rows[0].id)();
    check(!vm.canTrash.get(), "a context key from an older grid revision cannot select a file");
}
static void modelImport() {
    NativeFilesViewModel vm; std::vector<Value> sent; bool chooser=false;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onChooseModels=[&]{chooser=true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.showModels(); vm.chooseModels(); check(chooser,"open model selector");
    vm.modelsChosen({fixturePath("/source/first.safetensors"),fixturePath("/source/second.safetensors")});
    check(text(sent.back(),"op")=="import","send model import to daemon");
    const auto sources=sent.back().find("sources");
    check(sources && sources->get().get<Value::Array>() && sources->get().get<Value::Array>()->get().size()==2,
          "send both selected model paths");
    const auto requestId=text(sent.back(),"id");
    vm.receive(response(requestId,{{"jobId",Value("import-job")},{"state",json(R"({"selectedContainer":"/fixture/Society","currentJobId":"import-job","busy":true,"status":"Importing"})")}}));
    check(vm.modelImportStatus.get().find("Importing")!=std::string::npos,"show active import");
    vm.disconnected(); check(vm.modelImportStatus.get().find("import-job")!=std::string::npos,"retain import identity on disconnect");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society","currentJobId":"import-job","busy":true,"status":"Importing"}})"));
    check(vm.modelImportStatus.get().find("Importing")!=std::string::npos,"restore import progress after reconnect");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society","currentJobId":"import-job","busy":false,"status":"2 models imported","errorString":""}})"));
    check(vm.activity.get().find("2 models imported")!=std::string::npos,"show completed import");
    chooser=false; vm.chooseModels(); check(chooser,"select another model");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/other"}})"));
    const auto before=sent.size(); vm.modelsChosen({fixturePath("/source/other.safetensors")});
    check(sent.size()==before,"do not import into a changed container");
    vm.chooseModels(); vm.modelsChosen({fixturePath("/source/other.safetensors")}); const auto delayed=text(sent.back(),"id");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/third"}})"));
    vm.receive(response(delayed,{{"jobId",Value("old-drive-job")},{"state",json(R"({"selectedContainer":"/fixture/other","currentJobId":"old-drive-job","busy":true,"status":"Old drive importing"})")}}));
    check(vm.modelImportStatus.get().find("another Society drive")!=std::string::npos,
          "late acknowledgement remains attached to its original drive");
}
static void fileImport() {
    NativeFilesViewModel vm; std::vector<Value> sent; bool chooser=false;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onChooseFiles=[&]{chooser=true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":0})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(0)},{"entries",Value(Value::Array{})}}));
    check(vm.canImportFiles.get(),"file import available in files");
    vm.chooseFiles(); check(chooser && !vm.canImportFiles.get(),"open file selector once");
    const auto before=sent.size(); vm.filesChosen({fixturePath("/source/a.png"),fixturePath("/source/b.png")});
    check(sent.size()==before+2 && text(sent[before],"action")=="copy" && text(sent[before],"path")==fixturePath("/source/a.png")
          && text(sent[before],"argument")=="Files" && text(sent[before+1],"path")==fixturePath("/source/b.png"),"submit each file to captured folder");
    chooser=false; vm.chooseFiles(); check(chooser,"select more files");
    vm.showModels(); const auto afterNavigation=sent.size(); vm.filesChosen({fixturePath("/source/stale.png")});
    check(sent.size()==afterNavigation,"file selection cannot target a different folder");
}
static void errorNotifications() {
    NativeFilesViewModel vm;int changes=0;vm.onNotificationChanged=[&]{++changes;};
    vm.backendError("First failure");vm.backendError("First failure");vm.backendError("Second failure");
    check(vm.notificationMessage.get()=="First failure" && changes==3,"first notification or repeated errors were lost");
    vm.dismissNotification();check(vm.notificationMessage.get()=="First failure","repeated failure was not retained");
    vm.dismissNotification();check(vm.notificationMessage.get()=="Second failure","notifications were not ordered");
    vm.dismissNotification();check(vm.notificationMessage.get().empty() && vm.hasErrors.get(),"dismiss removed source error history");
}

static void modelCatalogActionsAndHistory() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.onRequest=[&](Value request){sent.push_back(std::move(request));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society","busy":true,"currentJobId":"job-a","status":"Importing","jobs":[{"id":"job-a","state":"running","succeeded":1,"failed":0,"pending":1},{"id":"job-b","state":"failed","succeeded":0,"failed":1,"pending":0}],"jobItems":[],"hasMoreJobItems":false}})"));
    vm.showModels();
    vm.setModelCards({{.id="one",.title="Model",.description="Language",.footnote="1 GB",.status="",.rows={{"Format","GGUF"}},.available=true,.path=fixturePath("/fixture/Society/Models/Language/model.gguf")}},"");
    vm.setModelCategories({{"Language","Language"},{"Image","Image"}});
    vm.showModelMenu("unknown"); check(!vm.modelMenuOpen.get(),"reject unknown model card identity");
    vm.showModelMenu("one"); check(vm.modelMenuOpen.get(),"show actions for a catalog card");
    const auto before=sent.size(); vm.recategorizeModel("Unknown"); check(sent.size()==before,"reject unknown categories");
    vm.recategorizeModel("Image"); check(sent.size()==before,"do not move a model while an import is busy");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society","busy":false,"currentJobId":"","jobs":[],"jobItems":[],"hasMoreJobItems":false}})"));
    vm.recategorizeModel("Image");
    check(text(sent.back(),"op")=="recategorize" && text(sent.back(),"path")==fixturePath("/fixture/Society/Models/Language/model.gguf")
          && text(sent.back(),"category")=="Image","delegate the selected catalog entry and SDK category");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society","busy":true,"currentJobId":"job-a","status":"Importing","jobs":[{"id":"job-a","state":"running","succeeded":1,"failed":0,"pending":1},{"id":"job-b","state":"failed","succeeded":0,"failed":1,"pending":0}],"jobItems":[],"hasMoreJobItems":false}})"));
    vm.cancelModelImport(); check(text(sent.back(),"op")=="cancel","cancel the active model import");
    vm.toggleModelHistory(); check(vm.modelHistoryOpen.get() && text(sent.back(),"op")=="refreshJobs","open and refresh model import history");
    const auto refused=sent.size(); vm.retryModelJob("job-b"); check(sent.size()==refused,"do not retry while an import is busy");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society","busy":false,"currentJobId":"","status":"","jobs":[{"id":"job-b","state":"failed","succeeded":0,"failed":1,"pending":0}],"jobItems":[],"hasMoreJobItems":false}})"));
    vm.retryModelJob("stale"); check(sent.size()==refused,"reject an unknown import job");
    vm.retryModelJob("job-b"); check(text(sent.back(),"op")=="retryFailed" && text(sent.back(),"jobId")=="job-b","retry an eligible recorded job");
    vm.selectModelJob("job-b"); check(text(sent.back(),"op")=="selectJob" && text(sent.back(),"jobId")=="job-b","inspect a recorded job");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/other","busy":false,"jobs":[],"jobItems":[],"hasMoreJobItems":false}})"));
    check(vm.modelJobs.get().empty() && !vm.modelMenuOpen.get(),"clear old-drive model actions and job history");
}

static void deviceSelectionWaitsForBusyConnection() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.networkEnabled=true; vm.onRequest=[&](Value request){sent.push_back(std::move(request));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","icon":"screens","peer":"peer-1"}],"entries":[],"host":"old-peer","path":"","busy":true}})"));
    const auto before=sent.size(); vm.activateDevice("desk");
    check(sent.size()==before,"do not submit a new device browse while the transport is busy");
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","icon":"screens","peer":"peer-1"}],"entries":[],"host":"old-peer","path":"","busy":false}})"));
    check(sent.size()==before+1 && text(sent.back(),"op")=="storageNetworkBrowse" && text(sent.back(),"peer")=="peer-1",
          "browse the selected peer when the transport becomes available");
}

// The daemon temporarily publishes an empty network snapshot when an account
// or network owner is replaced. A returning peer with the same ID must still
// be browsed through the container protocol before its entries are shown.
static void selectedDeviceReopensAfterNetworkReplacement() {
    NativeFilesViewModel vm; std::vector<Value> sent;
    vm.networkEnabled=true; vm.onRequest=[&](Value request){sent.push_back(std::move(request));return true;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","peer":"peer-1"}],"host":"peer-1","path":"","entries":[],"busy":false}})"));
    vm.activateDevice("desk");
    vm.receive(response(text(sent.back(),"id"),{}));
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","peer":"peer-1"}],"host":"peer-1","path":"models","entries":[{"name":"old.bin","directory":false}],"cursor":"old-page","busy":false}})"));
    check(vm.remoteCanUp.get() && vm.remoteCanMore.get(),"fixture has a nested remote page");
    vm.remoteUp(); const auto oldBrowse=text(sent.back(),"id");
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{}})"));
    check(vm.remoteEntries.get().empty() && !vm.remoteCanUp.get() && !vm.remoteCanMore.get(),
          "retire the old path and page controls when the provider disappears");
    vm.receive(Value(Value::Object{{"type",Value("result")},{"id",Value(oldBrowse)},
                                   {"accepted",Value(false)},{"error",Value("stale error")}}));
    check(vm.remoteStatus.get()=="Device connections are unavailable","ignore a late response from the retired provider");
    const auto before=sent.size();
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","peer":"peer-1"}],"host":"peer-1","path":"","entries":[{"name":"legacy.txt","directory":false}],"busy":false}})"));
    check(sent.size()==before+1 && text(sent.back(),"op")=="storageNetworkBrowse"
          && text(sent.back(),"peer")=="peer-1" && text(sent.back(),"path").empty(),
          "reopen the same authenticated peer at its logical container root");
    check(vm.remoteEntries.get().empty(),"do not display the old Files listing as the container root");
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","peer":"peer-1"}],"host":"peer-1","path":"","entries":[{"name":"legacy.txt","directory":false}],"busy":false}})"));
    check(vm.remoteEntries.get().empty(),"queued old snapshots remain hidden until the new root request is acknowledged");
    vm.receive(response(text(sent.back(),"id"),{}));
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","peer":"peer-1"}],"host":"peer-1","path":"","entries":[{"name":"models","directory":true}],"busy":false}})"));
    check(vm.remoteEntries.get().size()==1 && vm.remoteEntries.get()[0].name=="models",
          "show the new logical container listing");
}

static void nativeStorageProviders() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::vector<bool> photoVisibility;
    vm.networkEnabled=true;
    vm.onRequest=[&](Value request){sent.push_back(std::move(request));return true;};
    vm.onPhotoVisibilityChanged=[&](bool value){photoVisibility.push_back(value);};
    vm.setStorageSections({{"files","Files","Files","database"},{"photos","Photos","Photos","fileTypesimage"},
                           {"models","Models","Models","warehouse"}});
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    check(text(sent.back(),"op")=="storageNetworkSubscribe","subscribe through the selected daemon connection");
    vm.activateStorageSection("photos"); vm.setStorageVisible(true);
    check(vm.photosOverview.get() && !photoVisibility.empty() && photoVisibility.back(),"show the photo provider when visible");
    vm.setStorageVisible(false); check(!photoVisibility.back(),"hide the photo provider when leaving Storage");
    vm.setStorageVisible(true); vm.activateStorageSection("models");
    check(vm.modelsOverview.get() && !photoVisibility.back(),"retire the photo provider on navigation");
    vm.setModelCards({{"one","First model","Language","1 GB","",{{"Format","GGUF"}},true},
                      {"two","Second model","Image","2 GB","",{{"Format","Safetensors"}},true}},"");
    vm.searchEdited("IMAGE"); check(vm.modelCards.get().size()==1 && vm.modelCards.get()[0].id=="two","filter actual model metadata");
    vm.searchEdited(""); check(vm.modelCards.get().size()==2,"restore complete catalog");
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","icon":"screens","status":"Connected","peer":"peer-1"},{"id":"offline","name":"Phone","icon":"iPhoneDevice","status":"Offline","peer":""}],"entries":[],"host":"","path":"","cursor":"","busy":false}})"));
    check(vm.hasDevices.get() && vm.deviceTargets.get().size()==2,"show only supplied account devices");
    const auto before=sent.size(); vm.activateDevice("unknown"); check(sent.size()==before,"reject unknown device");
    vm.activateDevice("desk"); check(vm.remoteActive.get() && text(sent.back(),"op")=="storageNetworkBrowse"
        && text(sent.back(),"peer")=="peer-1","browse the authenticated selected peer");
    vm.receive(response(text(sent.back(),"id"),{}));
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[{"id":"desk","name":"Desk","icon":"screens","status":"Connected","peer":"peer-1"}],"entries":[{"name":"Folder","directory":true},{"name":"photo.png","directory":false}],"host":"peer-1","path":"","cursor":"next","busy":false}})"));
    check(vm.remoteEntries.get().size()==2 && vm.remoteCanMore.get() && vm.remoteEntries.get()[1].icon=="fileTypesimage","display the authenticated remote listing");
    vm.activateRemoteEntry("photo.png"); check(text(sent.back(),"op")=="storageNetworkDownload" && text(sent.back(),"path")=="photo.png","download a listed remote file");
    vm.activateRemoteEntry("Folder"); check(text(sent.back(),"op")=="storageNetworkBrowse" && text(sent.back(),"path")=="Folder","navigate a listed remote folder");
    vm.remoteMore(); check(text(sent.back(),"cursor")=="next","use only the supplied continuation cursor");
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/old","network":{"container":"/fixture/old","devices":[],"entries":[]}})"));
    check(vm.remoteEntries.get().size()==2,"ignore a stale drive snapshot");
    std::string qr; vm.onPairingQrChanged=[&](const std::string &value){qr=value;};
    vm.receive(json(R"({"type":"storageNetwork","container":"/fixture/Society","network":{"container":"/fixture/Society","devices":[],"entries":[],"nearby":[{"id":"phone","name":"Phone","kind":"phone","connected":false}],"signedIn":true,"relay":"","pairing":{"phase":"confirming","message":"Compare codes","verification":"123456","canConfirm":true,"seconds":30,"qr":"test-invitation"}}})"));
    check(vm.deviceSignedIn.get() && vm.pairingCanConfirm.get() && qr=="test-invitation" && vm.nearbyTargets.get().size()==1,
          "present only the provider's pairing state and nearby devices");
    vm.openDevicesPanel(); vm.confirmPairing(); check(text(sent.back(),"op")=="storageNetworkPairConfirm","explicitly confirm matching codes");
    vm.inviteNearby("other"); const auto afterUnknown=sent.size(); vm.inviteNearby("phone");
    check(sent.size()==afterUnknown+1 && text(sent.back(),"device")=="phone","invite only a listed nearby device");
    vm.serverEdited("wss://example.test/society"); vm.connectServer();
    check(text(sent.back(),"op")=="storageNetworkServer" && text(sent.back(),"address")=="wss://example.test/society","send the requested server to the existing provider");
    vm.closeDevicesPanel(); check(text(sent.back(),"op")=="storageNetworkPairCancel","closing the sheet cancels pairing");
    vm.activateStorageSection("files"); check(!vm.remoteActive.get(),"return to local storage");
    vm.disconnected(); check(!vm.hasDevices.get() && vm.remoteEntries.get().empty(),"clear device data on disconnect");
}

static void thumbnailsAndInspector() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::vector<std::pair<std::string,std::string>> previews; int previewCalls=0, cancellations=0;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onThumbnails=[&](auto items){previews=std::move(items); ++previewCalls;};
    vm.onCancelThumbnails=[&]{++cancellations;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":3})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(3)},
        {"entries",json(R"([{"name":"photo.PNG","path":"Files/photo.PNG","directory":false,"suffix":"PNG","size":"12 KB","modified":"2026-12-09 10:00","resident":true},
                            {"name":"notes.txt","path":"Files/notes.txt","directory":false,"suffix":"txt","size":"1 KB","modified":"2026-12-08 09:00"},
                            {"name":"Folder","path":"Files/Folder","directory":true}])")}}));
    const auto afterPage=sent.size();
    check(!vm.inspectorVisible.get(),"the inspector is empty without a selection");
    vm.selected(lvui::TableSelection{{"Files/photo.PNG","name"},{"Files/photo.PNG","name"}});
    check(vm.inspectorVisible.get() && vm.inspectorTitle.get()=="photo.PNG" && vm.inspectorKind.get()=="PNG"
          && vm.inspectorSize.get()=="12 KB" && vm.inspectorModified.get()=="2026-12-09 10:00"
          && vm.inspectorPath.get()=="Files/photo.PNG","a single selection shows the page's own details");
    check(vm.inspectorSingle.get() && vm.inspectorLocality.get()=="Local" && vm.inspectorAvailability.get()=="Available locally" &&
          vm.inspectorLocation.get()=="Society / Files" && vm.filesSummary.get()=="3 items · 1 folders · 2 files · 1 selected",
          "the inspector and status use the selected page's actual locality and counts");
    vm.selected(lvui::TableSelection{{"Files/photo.PNG","name"},{"Files/Folder","name"}});
    check(vm.inspectorTitle.get()=="3 items selected" && vm.inspectorPath.get().empty(),"a range shows its count only");
    check(sent.size()==afterPage && previewCalls==0,"the table never requests previews");

    vm.showGrid();
    check(vm.inspectorVisible.get() && vm.inspectorTitle.get()=="3 items selected",
          "changing the view preserves the inspector and selection");
    check(sent.size()==afterPage+1 && text(sent.back(),"op")=="directoryResolve","the grid resolves previewable files through the daemon");
    const auto *paths=sent.back().find("paths") ? &sent.back().find("paths")->get() : nullptr;
    check(paths && paths->get<Value::Array>() && paths->get<Value::Array>()->get().size()==1
          && paths->get<Value::Array>()->get()[0].get<std::string>()->get()=="Files/photo.PNG","only image files are resolved");
    const auto previewId=text(sent.back(),"id");
    vm.receive(response(previewId,{{"generation",Value("g")},{"revision",Value("r")},{"paths",json(R"(["relative/photo.PNG"])")}}));
    check(previewCalls==0,"an unsafe resolved path is never decoded");
    vm.showList(); vm.showGrid(); const auto retryId=text(sent.back(),"id");
    vm.receive(response(retryId,{{"generation",Value("g")},{"revision",Value("r")},{"paths",json(R"(["/fixture/Society/Files/photo.PNG"])")}}));
    const auto rows=vm.gridRows.get();
    check(previewCalls==1 && previews.size()==1 && previews[0].first==rows[0].id
          && previews[0].second==fixturePath("/fixture/Society/Files/photo.PNG"),"decoding receives the row and the validated path");
    auto image=ii::gui::rgba_image(1,1,std::vector<std::uint8_t>{0,0,0,255});
    check(bool(image),"fixture raster");
    vm.setGridThumbnail("stale-row",*image); vm.setGridThumbnail(rows[1].id,nullptr);
    check(std::none_of(vm.gridRows.get().begin(),vm.gridRows.get().end(),[](const auto &row){return row.hasThumbnail;}),
          "stale ids and empty images are ignored");
    vm.setGridThumbnail(rows[0].id,*image);
    check(vm.gridRows.get()[0].hasThumbnail && vm.gridRows.get()[0].thumbnail==*image,"the preview attaches to its row");
    const auto beforeViewportChange=cancellations;
    vm.gridVisibleChanged({rows[0].id});
    check(cancellations==beforeViewportChange+1,"a changed viewport stops obsolete thumbnail work");
    check(vm.thumbnailVisible(rows[0].id) && !vm.thumbnailVisible(rows[1].id),
          "the host can discard resolved rows that have left the viewport");
    vm.gridVisibleChanged({rows[0].id});
    check(cancellations==beforeViewportChange+1,"an unchanged viewport does not restart thumbnail work");
    vm.gridSelected({rows[1].id});
    check(vm.inspectorTitle.get()=="notes.txt" && vm.inspectorKind.get()=="txt","grid selection updates the inspector");
    check(vm.inspectorLocality.get()=="Unknown" && vm.inspectorAvailability.get()=="Availability unknown",
          "missing residency is never reported as local or remote");
    const auto beforeRevisionChange=cancellations;
    vm.receive(json(R"({"type":"directoryChanged","directory":{"path":"Files","generation":"g","revision":"r2","status":"ready","count":1}})"));
    check(cancellations>beforeRevisionChange,"a new directory revision cancels the previous decoder");
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r2")},{"offset",Value(0)},{"count",Value(1)},
        {"entries",json(R"([{"name":"photo.PNG","path":"Files/photo.PNG","directory":false,"suffix":"PNG"}])")}}));
    vm.setGridThumbnail(rows[0].id,*image);
    check(!vm.gridRows.get()[0].hasThumbnail,"a preview for the previous page is dropped");
    check(text(sent.back(),"op")=="directoryResolve","a new grid page requests its own previews");
}
static void clipboardAndReveal() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::vector<std::string> copied; std::string revealed;
    vm.onRequest=[&](Value value){sent.push_back(std::move(value));return true;};
    vm.onCopyFiles=[&](const auto &paths)->std::optional<std::string>{copied=paths;return {};};
    vm.onReadFiles=[](auto &paths)->std::optional<std::string>{paths={fixturePath("/external/new.txt")};return {};};
    vm.onRevealFile=[&](const auto &path)->std::optional<std::string>{revealed=path;return {};};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":2})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(2)},
        {"entries",json(R"([{"name":"Folder","path":"Files/Folder","directory":true},{"name":"one.txt","path":"Files/one.txt","directory":false}])")}}));
    vm.selected(lvui::TableSelection{{"Files/Folder","name"},{"Files/one.txt","name"}});
    check(vm.canCopyFiles.get() && !vm.canRevealFile.get(),"copy a range while reveal requires one entry");
    vm.copySelected(); const auto copiedId=text(sent.back(),"id");
    check(text(sent.back(),"op")=="directoryResolve","resolve the current selection through the daemon");
    vm.receive(response(copiedId,{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/Folder","/fixture/Society/Files/one.txt"])" )}}));
    check(copied==std::vector<std::string>({fixturePath("/fixture/Society/Files/Folder"),fixturePath("/fixture/Society/Files/one.txt")}),"copy only validated paths");
    vm.pasteFiles(); check(text(sent.back(),"op")=="fileOperation" && text(sent.back(),"action")=="copy"
        && text(sent.back(),"path")==fixturePath("/external/new.txt") && text(sent.back(),"argument")=="Files","paste submits the existing persistent copy job");
    vm.selected(lvui::TableSelection{{"Files/one.txt","name"},{"Files/one.txt","name"}});
    vm.revealSelected(); const auto revealId=text(sent.back(),"id");
    vm.receive(response(revealId,{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/one.txt"])" )}}));
    check(revealed==fixturePath("/fixture/Society/Files/one.txt"),"reveal the validated selection");
    std::vector<std::string> shared;
    check(!vm.canShareFiles.get(),"share requires a share handler");
    vm.onShareFiles=[&](const auto &paths)->std::optional<std::string>{shared=paths;return {};};
    vm.selected(lvui::TableSelection{{"Files/Folder","name"},{"Files/one.txt","name"}});
    check(vm.canShareFiles.get(),"share a validated multi-file selection");
    vm.shareSelected(); const auto shareId=text(sent.back(),"id");
    check(text(sent.back(),"op")=="directoryResolve","share resolves the selection through the daemon");
    vm.receive(response(shareId,{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/Folder","/fixture/Society/Files/one.txt"])" )}}));
    check(shared==std::vector<std::string>({fixturePath("/fixture/Society/Files/Folder"),fixturePath("/fixture/Society/Files/one.txt")}),"share only validated paths");
    vm.selected(lvui::TableSelection{{"Files/one.txt","name"},{"Files/one.txt","name"}});
    vm.copySelected(); const auto stale=text(sent.back(),"id");
    vm.selected(lvui::TableSelection{{"Files/Folder","name"},{"Files/Folder","name"}}); copied.clear();
    vm.receive(response(stale,{{"generation",Value("g")},{"revision",Value("r")},
        {"paths",json(R"(["/fixture/Society/Files/one.txt"])" )}}));
    check(copied.empty(),"ignore resolution after selection changes");
}

static void generationGallery() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::vector<std::string> selectedKeys;
    std::string inspection, copied;
    double photoWidth=0,photoHeight=0;
    vm.onPhotoViewportSize=[&](double width,double height){photoWidth=width;photoHeight=height;};
    vm.onRequest=[&](Value request){sent.push_back(std::move(request));return true;};
    vm.onRestoreGridSelection=[&](const auto &keys){selectedKeys=keys;};
    vm.onInspectFile=[&](const auto &token,const auto &){inspection=token;};
    vm.onCopyText=[&](const auto &value)->std::optional<std::string>{copied=value;return {};};
    vm.setStorageSections({{"history","Generation History","Generation History","profileCPU"}});
    vm.resizeStorage(1100,664);
    check(photoWidth==872 && photoHeight==632,"the host receives dimensions for the photo content");
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.activateStorageSection("history");
    check(photoWidth==872 && photoHeight==632,"a loading gallery leaves space for its status");
    check(vm.generationOverview.get() && !vm.gridActive.get() && vm.gridDisplaySpacing.get()==2 &&
          vm.storageFooterHeight.get()==32 && vm.historyGridHeight.get()==576,
          "generation history owns its gallery independently of the Files mode while loading");
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Generation History","generation":"hg","revision":"hr","status":"ready","count":4})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("hg")},{"revision",Value("hr")},{"offset",Value(0)},{"count",Value(4)},
        {"entries",json(R"([{"name":"one.png","path":"Generation History/one.png","directory":false,"suffix":"png","resident":true},
                            {"name":"two.jpg","path":"Generation History/two.jpg","directory":false,"suffix":"jpg","resident":true},
                            {"name":"history.json","path":"Generation History/history.json","directory":false,"suffix":"json"},
                            {"name":"old","path":"Generation History/old","directory":true}])")}}));
    const auto rows=vm.gridRows.get();
    check(vm.storageFooterHeight.get()==0 && vm.historyGridHeight.get()==608 && photoHeight==664,
          "the status space is released once the gallery has loaded");
    check(rows.size()==2 && rows[0].name=="one.png" && rows[1].name=="two.jpg",
          "the gallery excludes metadata and legacy folders while keeping generated images");
    vm.setHistoryThumbnailSize(250);
    check(vm.historyThumbnailSize.get()==250 && std::abs(vm.gridDisplaySize.get()-289.333333)<0.01,
          "the slider updates square cells while filling the gallery width");
    vm.setHistoryThumbnailSize(1000);
    check(vm.historyThumbnailSize.get()==400 && vm.gridDisplaySize.get()==435,"the gallery caps the slider request");
    vm.setHistoryThumbnailSize(std::numeric_limits<double>::quiet_NaN());
    check(vm.gridDisplaySize.get()==435,"non-finite sizes do not change the gallery");
    vm.selectHistoryContext(rows[0].id);
    check(vm.inspectorPath.get()=="Generation History/one.png" && selectedKeys==std::vector<std::string>{rows[0].id},
          "a context request selects its own row");
    const auto stale=text(sent.back(),"id");
    vm.selectHistoryContext(rows[1].id);
    check(vm.inspectorPath.get()=="Generation History/two.jpg" && selectedKeys==std::vector<std::string>{rows[1].id},
          "a subsequent context request replaces the prior selection");
    vm.receive(response(stale,{{"generation",Value("hg")},{"revision",Value("hr")},
        {"paths",json(R"(["/fixture/Society/Generation History/one.png"])")}}));
    check(inspection.empty(),"an old context selection cannot inspect the replacement row");
    const auto current=text(sent.back(),"id");
    vm.receive(response(current,{{"generation",Value("hg")},{"revision",Value("hr")},
        {"paths",json(R"(["/fixture/Society/Generation History/two.jpg"])")}}));
    vm.setInspectorDetails(inspection,"","",{{"prompt","Prompt","a real prompt"},{"seed","Seed","42"}},{});
    check(vm.hasGenerationDetails.get() && vm.canCopyPrompt.get(),"real metadata enables generation actions");
    vm.copyGenerationPrompt(); check(copied=="a real prompt","prompt copying uses the actual inspected data");
    vm.onCopyText=[](const auto &)->std::optional<std::string>{return "Clipboard unavailable";};
    vm.copyGenerationPrompt();
    check(vm.hasErrors.get() && vm.storageFooterHeight.get()==32 && vm.currentError.get().find("Clipboard unavailable")!=std::string::npos,
          "a gallery operation failure exposes its real error");
    vm.clearErrors(); check(!vm.hasErrors.get() && vm.storageFooterHeight.get()==0,
                            "clearing the error restores the gallery height");
    vm.showHistoryInformation(); check(vm.historyInfoOpen.get(),"the selected item's information opens");
    vm.selectHistoryContext("not-a-current-row");
    check(vm.inspectorPath.get()=="Generation History/two.jpg","unknown row identities cannot redirect actions");
    vm.selectHistoryContext(rows[0].id);
    check(!vm.historyInfoOpen.get() && !vm.hasGenerationDetails.get() && !vm.canCopyPrompt.get(),
          "changing selection removes the previous item's metadata and closes its sheet");
    vm.selectAllHistory();
    check(selectedKeys.size()==2 && !vm.inspectorSingle.get(),"select all targets the visible images");
    vm.disconnected();
    check(vm.storageFooterHeight.get()==32 && vm.canReconnect.get(),"the gallery exposes reconnect after disconnect");
}
static void selectedFileDetails() {
    NativeFilesViewModel vm; std::vector<Value> sent; std::string token, resolved;
    vm.onRequest=[&](Value request){sent.push_back(std::move(request));return true;};
    vm.onInspectFile=[&](const auto &id,const auto &path){token=id;resolved=path;};
    vm.receive(json(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})"));
    vm.receive(response(text(sent.back(),"id"),{{"directory",json(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":2})")}}));
    vm.receive(response(text(sent.back(),"id"),{{"generation",Value("g")},{"revision",Value("r")},{"offset",Value(0)},{"count",Value(2)},
        {"entries",json(R"([{"name":"photo.png","path":"Files/photo.png","directory":false,"suffix":"png","size":"1024","resident":true},
                            {"name":"remote.txt","path":"Files/remote.txt","directory":false,"suffix":"txt","resident":false}])")}}));
    vm.selected(lvui::TableSelection{{"Files/photo.png","name"},{"Files/photo.png","name"}});
    const auto stale=text(sent.back(),"id");
    check(text(sent.back(),"op")=="directoryResolve" && vm.inspectorDisplayKind.get()=="PNG image",
          "local selected details require daemon path validation");
    vm.selected(lvui::TableSelection{{"Files/remote.txt","name"},{"Files/remote.txt","name"}});
    vm.receive(response(stale,{{"generation",Value("g")},{"revision",Value("r")},{"paths",json(R"(["/fixture/Society/Files/photo.png"])")}}));
    check(token.empty() && vm.inspectorAvailability.get()=="Download on open", "selection changes discard old resolution without inspecting remote files");
    vm.selected(lvui::TableSelection{{"Files/photo.png","name"},{"Files/photo.png","name"}});
    const auto invalid=text(sent.back(),"id");
    vm.receive(response(invalid,{{"generation",Value("g")},{"revision",Value("r")},{"paths",json(R"(["../photo.png"])")}}));
    check(token.empty(), "inspection rejects a non-absolute resolved path");
    vm.selected(lvui::TableSelection{{"Files/remote.txt","name"},{"Files/remote.txt","name"}});
    vm.selected(lvui::TableSelection{{"Files/photo.png","name"},{"Files/photo.png","name"}});
    const auto current=text(sent.back(),"id");
    vm.receive(response(current,{{"generation",Value("g")},{"revision",Value("r")},{"paths",json(R"(["/fixture/Society/Files/photo.png"])")}}));
    check(token==current && resolved==fixturePath("/fixture/Society/Files/photo.png"), "inspection receives the validated absolute path");
    const auto preview=ii::gui::rgba_image(1,1,{255,0,0,255});
    check(bool(preview),"fixture preview is valid");
    vm.setInspectorDetails(token,"11 Dec 2026, 10:20","640 × 480 pixels",{{"title","Title","A photo"}},*preview);
    check(vm.inspectorCreated.get()=="11 Dec 2026, 10:20" && vm.inspectorContents.get()=="640 × 480 pixels" &&
          vm.inspectorExtraRows.get()==std::vector<NativeFileInformationRow>{{"title","Title","A photo"}} &&
          vm.inspectorHasPreview.get() && vm.inspectorPreview.get()==*preview,
          "current inspection updates the detail rows and owned preview");
    const ii::gui::WidgetInput space{.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::space};
    auto editing=space; editing.text_input_active=true;
    check(!vm.fileBrowserInput(editing) && !vm.previewOpen.get(),"preview never intercepts text input");
    check(vm.fileBrowserInput(space) && vm.previewOpen.get(),"Space opens the selected local file preview");
    vm.closePreview(); check(!vm.previewOpen.get(),"the preview can close without changing selection");
    vm.selected(lvui::TableSelection{{"Files/remote.txt","name"},{"Files/remote.txt","name"}});
    check(!vm.fileBrowserInput(space) && !vm.previewOpen.get(),"a remote file is not downloaded for a quick preview");
    vm.setInspectorDetails(token,"stale","stale",{{"stale","Stale","Stale"}},*preview);
    check(vm.inspectorCreated.get()=="—" && vm.inspectorContents.get()=="Text document" &&
          vm.inspectorExtraRows.get().empty() && !vm.inspectorHasPreview.get() && !vm.inspectorPreview.get(),
          "late inspection results and previews cannot overwrite a new selection");
}

int main(int argc, char **argv) { try { if (argc==2 && std::string_view(argv[1])=="grid-context") { gridActions(); return 0; } run(); fileJobs(); sections(); integratedSections(); additionalFileActions(); queryAndSort(); selectionSurvivesDirectoryRefresh(); continuousDirectory(); directoryWindowLimit(); fileActivation(); rangeActions(); rowsAndEditCommands(); gridActions(); selectAllRows(); storageRibbon(); modelImport(); fileImport(); errorNotifications(); nativeStorageProviders(); deviceSelectionWaitsForBusyConnection(); selectedDeviceReopensAfterNetworkReplacement(); modelCatalogActionsAndHistory(); clipboardAndReveal(); thumbnailsAndInspector(); selectedFileDetails(); generationGallery(); return 0; } catch (const std::exception &e) { std::cerr<<e.what()<<'\n'; return 1; } }
