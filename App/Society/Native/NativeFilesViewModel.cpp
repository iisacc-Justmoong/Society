#include "NativeFilesViewModel.h"
#include <LVUI>
#include <iiNetwork>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <limits>
#include <utility>

namespace {
using ii::core::Value;
const Value *field(const Value &object, std::string_view key) {
    auto found=object.find(key); return found ? &found->get() : nullptr;
}
std::string string(const Value &object, std::string_view key) {
    const auto *v=field(object,key); if (!v) return {};
    auto result=v->get<std::string>(); return result ? result->get() : std::string{};
}
std::optional<std::size_t> number(const Value &object, std::string_view key) {
    const auto *v=field(object,key); if (!v) return {};
    if (auto x=v->get<std::int64_t>(); x && x->get() >= 0) return static_cast<std::size_t>(x->get());
    if (auto x=v->get<std::uint64_t>(); x && x->get() <= std::numeric_limits<std::size_t>::max()) return static_cast<std::size_t>(x->get());
    return {};
}
std::optional<bool> boolean(const Value &object, std::string_view key) {
    const auto *v=field(object,key); if (!v) return {};
    auto result=v->get<bool>(); if (!result) return {}; return result->get();
}
std::vector<lvui::TableColumn> columns() {
    return {{"name","Name",0,true,false}, {"modified","Date modified",220,true,false},
            {"kind","Kind",130,true,false}, {"size","Size",120,true,false}};
}
bool validName(const std::string &value) {
    return !value.empty() && value.front()!='.' && value.find_first_of("/\\:")==std::string::npos;
}
bool validRelative(const std::string &value) {
    if (value.empty() || value.size()>4096 || value.front()=='/' || value.find('\\')!=std::string::npos
        || value.find('\0')!=std::string::npos) return false;
    std::size_t begin=0;
    for (;;) {
        const auto end=value.find('/',begin);
        const auto part=value.substr(begin,end==std::string::npos?end:end-begin);
        if (part.empty() || part=="." || part=="..") return false;
        if (end==std::string::npos) return true;
        begin=end+1;
    }
}
// The icon identity follows the existing Storage file-kind presentation;
// the actual artwork remains in the shared LVUI icon catalog.
// Raster formats the host decoder accepts for grid previews.
bool previewable(std::string suffix) {
    std::transform(suffix.begin(),suffix.end(),suffix.begin(),[](unsigned char c){return char(std::tolower(c));});
    return suffix=="png" || suffix=="jpg" || suffix=="jpeg" || suffix=="gif" || suffix=="webp" || suffix=="bmp"
        || suffix=="tif" || suffix=="tiff" || suffix=="heic";
}
std::string fileIcon(bool directory, std::string suffix, const std::string &name) {
    if (directory) return "nodesfolder";
    if (suffix.empty()) {
        const auto dot=name.find_last_of('.');
        if (dot!=std::string::npos && dot+1<name.size()) suffix=name.substr(dot+1);
    }
    std::transform(suffix.begin(),suffix.end(),suffix.begin(),[](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (suffix=="png" || suffix=="jpg" || suffix=="jpeg" || suffix=="webp" || suffix=="svg" || suffix=="gif")
        return "fileTypesimage";
    return "fileTypestext";
}
}

NativeFilesViewModel::NativeFilesViewModel()
    : source(std::make_shared<lvui::TableMemory>(columns())),
      controller(std::make_shared<lvui::TableController>(source,lvui::TableSelectionMode::rows)),
      m_requestPrefix("native-files-"+ii::network::wire::uuid()+"-") {
    deviceAction=[this](const std::string &id){return [this,id]{activateDevice(id);};};
    remoteAction=[this](const std::string &id){return [this,id]{activateRemoteEntry(id);};};
    sendAction=[this](const std::string &id){return [this,id]{sendToDevice(id);};};
    nearbyAction=[this](const std::string &id){return [this,id]{inviteNearby(id);};};
    modelAction=[](const std::string &){return []{};};
    modelMenuAction=[this](const std::string &id){return [this,id]{showModelMenu(id);};};
    modelCategoryAction=[this](const std::string &id){return [this,id]{recategorizeModel(id);};};
    modelJobAction=[this](const std::string &id){return [this,id]{selectModelJob(id);};};
    modelRetryAction=[this](const std::string &id){return [this,id]{retryModelJob(id);};};
    guildAction=[](const std::string &){return []{};};
    organizationAction=[](const std::string &){return []{};};
}

std::string NativeFilesViewModel::request(std::string_view op, Value::Object fields) {
    if (!onRequest || m_container.empty()) { status.set("Society backend unavailable"); return {}; }
    const auto id=m_requestPrefix+std::to_string(++m_sequence);
    fields.emplace("id",Value(id)); fields.emplace("op",Value(op)); fields.emplace("container",Value(m_container));
    if (!onRequest(Value(std::move(fields)))) { status.set("Could not send request to Society"); return {}; }
    return id;
}

void NativeFilesViewModel::open(std::string value) {
    if (value!=m_wantedPath) {
        m_search.clear(); searchDraft.set("");
        if (onSearchChanged) onSearchChanged("");
    }
    m_wantedPath=std::move(value); updateOverview(m_wantedPath); path.set(m_wantedPath); m_generation.clear(); m_directoryRevision.clear();
    m_directoryReady=false; closeCreateFolder();
    m_loadedRevision.clear(); m_pageRequest.clear(); m_stateRequest.clear(); m_activateRequest.clear(); m_openingFile.clear(); m_offset=m_count=0;
    clearRows(); status.set("Loading files"); updateControls();
    m_openRequest=request("directoryOpen",{{"path",Value(m_wantedPath)},{"query",Value(m_search)},
                                          {"sort",Value(m_sort)},{"descending",Value(m_descending)}});
}

void NativeFilesViewModel::receive(const Value &message) {
    const auto type=string(message,"type");
    if (type=="state") {
        const auto *state=field(message,"state"); if (!state) return;
        const auto container=string(*state,"selectedContainer");
        canReconnect.set(false);
        if (container==m_container) {
            applyModelState(*state);
            if (container.empty()) status.set("No Society drive selected"); return;
        }
        m_container=container; activeContainer.set(container); m_openRequest.clear(); m_pageRequest.clear(); m_stateRequest.clear();
        m_remoteDevice.clear(); m_remotePeer.clear(); remoteActive.set(false); remoteEntries.set({});
        setStorageTargets({},{},{});
        closeModelMenu(); modelJobs.set({}); modelJobItems.set({}); hasModelJobs.set(false);
        hasMoreModelItems.set(false); m_modelCurrentJob.clear(); m_modelSelectedJob.clear();
        m_modelRequests.clear();
        if (onContainerChanged) onContainerChanged(m_container);
        if (!m_importJob.empty() && m_importContainer!=container)
            modelImportStatus.set("Model import "+m_importJob+" belongs to another Society drive");
        if (m_container.empty()) { disconnected(); canReconnect.set(false); status.set("No Society drive selected"); return; }
        open(m_root);
        if (networkEnabled) (void)request("storageNetworkSubscribe");
        applyModelState(*state);
        queryJobs();
        return;
    }
    if (type=="storageNetwork") {
        if (string(message,"container")!=m_container || m_container.empty()) return;
        if (const auto *network=field(message,"network")) applyNetwork(*network);
        return;
    }
    if (type=="directoryChanged") {
        const auto *state=field(message,"directory");
        if (state && m_openRequest.empty()) applyState(*state);
        return;
    }
    if (type=="directoryActivated") {
        if (string(message,"id")!=m_activateRequest || string(message,"generation")!=m_generation
            || string(message,"relative")!=m_openingFile) return;
        m_activateRequest.clear(); m_openingFile.clear(); updateControls();
        const auto error=string(message,"error"), target=string(message,"path");
        if (!error.empty()) { activity.set(error); return; }
        if (target.empty() || target.size()>4096 || !std::filesystem::path(target).is_absolute() || !onOpenFile) {
            activity.set("The selected file cannot be opened on this device"); return;
        }
        if (const auto failure=onOpenFile(target)) activity.set(*failure);
        else activity.set("Opening file");
        return;
    }
    if (type=="fileJobChanged") {
        const auto jobId=string(message,"jobId"); const auto found=m_jobs.find(jobId);
        if (found==m_jobs.end() || string(message,"container")!=found->second) return;
        const auto state=string(message,"state");
        if (state=="recorded") activity.set("File job recorded");
        else if (state=="finished") {
            const auto result=string(message,"path"), error=string(message,"error");
            activity.set(error.empty() ? (result.empty()?"File operation completed":"File operation completed: "+result)
                                      : (result.empty()?error:"Result: "+result+". "+error)+" (job "+jobId+")");
            if (!error.empty()) recordError(m_jobTargets[jobId],error+" (job "+jobId+")");
            // A status request sent before this event may report an older state.
            // Keep failed jobs until a fresh inspection establishes their outcome.
            std::erase_if(m_jobQueries,[&](const auto &query){return query.second==jobId;});
            if (error.empty()) { m_jobs.erase(found); m_jobTargets.erase(jobId); }
        }
        updateControls();
        return;
    }
    if (type!="result") return;
    const auto id=string(message,"id");
    if (!id.empty() && id==m_thumbnailRequest) {
        m_thumbnailRequest.clear();
        const auto rows=std::exchange(m_thumbnailRows,{}), selection=std::exchange(m_thumbnailPaths,{});
        const auto generation=std::exchange(m_thumbnailGeneration,{}), revision=std::exchange(m_thumbnailRevision,{});
        if (generation!=m_generation || revision!=m_directoryRevision || boolean(message,"accepted")!=true || !onThumbnails) return;
        const auto *value=field(message,"paths"); if (!value) return;
        const auto paths=value->get<Value::Array>();
        if (string(message,"generation")!=generation || string(message,"revision")!=revision || !paths
            || paths->get().size()!=rows.size()) return;
        std::vector<std::pair<std::string,std::string>> items;
        for (std::size_t index=0;index<rows.size();++index) {
            const auto path=paths->get()[index].get<std::string>();
            if (!path || path->get().empty() || path->get().size()>4096 || path->get().find('\0')!=std::string::npos
                || !std::filesystem::path(path->get()).is_absolute()
                || std::filesystem::path(path->get()).lexically_normal()!=std::filesystem::path(path->get())) return;
            items.emplace_back(rows[index],path->get());
        }
        onThumbnails(std::move(items));
        return;
    }
    if (!id.empty() && id==m_resolveRequest) {
        m_resolveRequest.clear();
        const auto action=std::exchange(m_resolveAction,{});
        const auto selection=std::exchange(m_resolveSelection,{});
        const auto generation=std::exchange(m_resolveGeneration,{}), revision=std::exchange(m_resolveRevision,{});
        updateControls();
        if (generation!=m_generation || revision!=m_directoryRevision || selection!=m_selectedPaths) return;
        if (boolean(message,"accepted")!=true) {
            const auto error=string(message,"error"); activity.set(error.empty()?"Could not prepare the selection":error); return;
        }
        const auto *value=field(message,"paths");
        if (!value) { activity.set("The selected files changed"); return; }
        const auto paths=value->get<Value::Array>();
        if (string(message,"generation")!=generation || string(message,"revision")!=revision || !paths
            || paths->get().size()!=selection.size()) { activity.set("The selected files changed"); return; }
        std::vector<std::string> resolved;
        for (const auto &item:paths->get()) {
            const auto path=item.get<std::string>();
            if (!path || path->get().empty() || path->get().size()>4096 || path->get().find('\0')!=std::string::npos
                || !std::filesystem::path(path->get()).is_absolute()
                || std::filesystem::path(path->get()).lexically_normal()!=std::filesystem::path(path->get())) {
                activity.set("The selected file path is invalid"); return;
            }
            resolved.push_back(path->get());
        }
        std::optional<std::string> error;
        if (action=="copy" && onCopyFiles) error=onCopyFiles(resolved);
        else if (action=="reveal" && resolved.size()==1 && onRevealFile) error=onRevealFile(resolved.front());
        else if (action=="share" && onShareFiles) error=onShareFiles(resolved);
        else if (action=="send" && !m_sendPeer.empty()) {
            Value::Array files; for (const auto &file:resolved) files.emplace_back(file);
            const auto id=request("storageNetworkUpload",{{"peer",Value(std::exchange(m_sendPeer,{}))},{"files",Value(std::move(files))}});
            if (!id.empty()) m_remoteRequests.emplace(id,"upload");
            activity.set(id.empty()?"Could not send the files":"Sending files to the device");
            return;
        }        else { activity.set("This file action is unavailable"); return; }
        activity.set(error?*error:(action=="copy"?"Files copied":action=="share"?"Choose where to share the files"
                                                   :"Showing file in the system file manager"));
        return;
    }
    if (const auto found=m_modelRequests.find(id);found!=m_modelRequests.end()) {
        const auto [operation,container]=found->second; m_modelRequests.erase(found);
        if (container!=m_container) return;
        if (boolean(message,"accepted")!=true) {
            const auto error=string(message,"error");
            activity.set(error.empty()?"The model operation was rejected":error);
        }
        if (const auto *state=field(message,"state")) applyModelState(*state);
        return;
    }
    if (const auto found=m_remoteRequests.find(id);found!=m_remoteRequests.end()) {
        const auto operation=found->second; m_remoteRequests.erase(found);
        if (operation=="upload") {
            const auto error=string(message,"error");
            activity.set(boolean(message,"accepted")==true?"Sending files to the device":error.empty()?"Could not send the files":error);
            return;
        }
        if (boolean(message,"accepted")!=true) {
            if (operation=="panel") pairingStatus.set(string(message,"error"));
            else {
                remoteStatus.set(string(message,"error"));
                if (operation=="browse" && remoteStatus.get().find("busy")!=std::string::npos) m_remoteNeedsBrowse=true;
            }
        }
        else if (operation=="download") remoteStatus.set("Downloading to Files");
        return;
    }
    if (!id.empty() && id==m_importRequest) {
        m_importRequest.clear();
        const auto requestedContainer=std::exchange(m_importRequestContainer,std::string{});
        if (boolean(message,"accepted")!=true || string(message,"jobId").empty()) {
            const auto error=string(message,"error");
            activity.set(error.empty()?"Model import was rejected":error); recordError("Model import",activity.get());
        } else {
            m_importJob=string(message,"jobId"); m_importContainer=requestedContainer;
            activity.set("Model import queued (job "+m_importJob+")");
            if (m_importContainer!=m_container)
                modelImportStatus.set("Model import "+m_importJob+" belongs to another Society drive");
            if (const auto *state=field(message,"state")) applyModelState(*state);
        }
        updateControls(); return;
    }
    if (!id.empty() && id==m_activateRequest) {
        if (boolean(message,"accepted")!=true) {
            const auto error=string(message,"error"); activity.set(error.empty()?"Could not prepare the selected file":error);
            m_activateRequest.clear(); m_openingFile.clear(); updateControls();
        } else activity.set("Preparing file");
        return;
    }
    if (const auto operation=m_operationRequests.find(id);operation!=m_operationRequests.end()) {
        const auto container=operation->second; m_operationRequests.erase(operation);
        const auto target=m_requestTargets[id]; m_requestTargets.erase(id);
        if (boolean(message,"accepted")!=true || string(message,"jobId").empty()) {
            const auto error=string(message,"error"); const auto reason=error.empty()?"File operation was rejected":error;
            activity.set(reason); recordError(target,reason); updateControls(); return;
        }
        m_jobs.emplace(string(message,"jobId"),container); m_jobTargets[string(message,"jobId")]=target;
        activity.set("File operation queued"); updateControls(); return;
    }
    if (const auto query=m_jobQueries.find(id);query!=m_jobQueries.end()) {
        const auto jobId=query->second; m_jobQueries.erase(query);
        if (!m_jobs.contains(jobId)) return;
        if (boolean(message,"accepted")!=true) { activity.set(string(message,"error")); return; }
        if (const auto *job=field(message,"job")) updateJob(*job,jobId);
        updateControls();
        return;
    }
    const bool opened=!id.empty() && id==m_openRequest;
    const bool stateReply=!id.empty() && id==m_stateRequest;
    const bool pageReply=!id.empty() && id==m_pageRequest;
    if (!opened && !stateReply && !pageReply) return;
    if (opened) m_openRequest.clear(); if (stateReply) m_stateRequest.clear(); if (pageReply) m_pageRequest.clear();
    if (boolean(message,"accepted")!=true) {
        const auto error=string(message,"error"); status.set(error.empty() ? "Society rejected the request" : error);
        updateControls(); return;
    }
    if (opened || stateReply) { if (const auto *state=field(message,"directory")) applyState(*state); return; }
    const auto offset=number(message,"offset"), count=number(message,"count");
    const auto *entries=field(message,"entries"); if (!entries) return;
    auto array=entries->get<Value::Array>();
    if (string(message,"generation")!=m_generation || string(message,"revision")!=m_directoryRevision
        || !offset || *offset!=m_offset || !count || *count!=m_count || m_offset>m_count || !array
        || array->get().size()>64 || array->get().size()>m_count-m_offset) return;
    std::vector<lvui::TableRow> rows; std::vector<Entry> parsed; std::vector<NativeFileGridRow> grid;
    for (const auto &entry : array->get()) {
        auto name=string(entry,"name"), locator=string(entry,"path"), size=string(entry,"size");
        auto directory=boolean(entry,"directory"); const auto prefix=m_wantedPath+"/";
        if (!directory || name.empty() || name.size()>4096 || locator!=prefix+name || name.find('/')!=std::string::npos) {
            status.set("The Society backend returned an invalid directory entry"); return;
        }
        const auto suffix=string(entry,"suffix");
        const auto kind=*directory ? "Folder" : (suffix.empty() ? "File" : suffix);
        rows.push_back({.key=locator, .cells={{name,fileIcon(*directory,suffix,name),true,false},{string(entry,"modified"),"text",true,false},
            {kind,"text",true,false},{*directory ? std::string{} : size,"text",true,false}}});
        grid.push_back({id+"-"+std::to_string(grid.size()),locator,name,kind,*directory ? std::string{} : size,
                        fileIcon(*directory,suffix,name)});
        parsed.push_back({std::move(locator),*directory,name,kind,*directory ? std::string{} : size,
                          string(entry,"modified"),!*directory && previewable(suffix)});
    }
    auto old=source->snapshot(); if (!old) { status.set("Could not read the table state"); return; }
    auto replaced=source->replace(columns(),std::move(rows),(*old)->revision);
    if (!replaced) { status.set(replaced.error().message); return; }
    m_entries=std::move(parsed); m_selected.clear(); m_selectedPaths.clear(); gridRows.set(std::move(grid));
    revision.set(static_cast<std::int64_t>(*replaced));
    m_loadedRevision=m_directoryRevision; status.set(m_count ? std::to_string(m_count)+" items" : "No items"); updateControls();
    m_thumbnailRequest.clear(); updateInspector(); requestThumbnails();
}

void NativeFilesViewModel::applyState(const Value &state) {
    const auto incomingPath=string(state,"path"), generation=string(state,"generation"), rev=string(state,"revision");
    const auto count=number(state,"count");
    if (incomingPath!=m_wantedPath || generation.empty() || rev.empty() || !count) return;
    if (!m_generation.empty() && generation!=m_generation) return;
    const bool changed=m_generation!=generation || m_directoryRevision!=rev;
    m_generation=generation; m_directoryRevision=rev; m_count=*count;
    if (changed) { m_loadedRevision.clear(); m_pageRequest.clear(); m_offset=0; clearRows(); }
    m_directoryReady=string(state,"status")=="ready";
    if (!m_directoryReady) { status.set("Loading files"); updateControls(); return; }
    if (m_loadedRevision==rev) status.set(m_count ? std::to_string(m_count)+" items" : "No items");
    else if (m_pageRequest.empty()) requestPage();
    updateControls();
}

void NativeFilesViewModel::requestPage() {
    if (m_generation.empty() || m_directoryRevision.empty()) return;
    m_pageRequest=request("directoryPage",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},
                                           {"offset",Value(m_offset)},{"limit",Value(64)}});
}
void NativeFilesViewModel::clearRows() {
    m_entries.clear(); m_selected.clear(); m_selectedPaths.clear(); m_resolveRequest.clear(); m_resolveSelection.clear();
    m_resolveAction.clear(); gridRows.set({}); renameOpen.set(false); closeMove(); closeRemove();
    m_thumbnailRequest.clear(); m_thumbnailRows.clear(); m_thumbnailPaths.clear(); updateInspector();
    if (auto old=source->snapshot()) if (auto replaced=source->replace(columns(),{},(*old)->revision)) revision.set(static_cast<std::int64_t>(*replaced));
    canOpen.set(false);
}
void NativeFilesViewModel::updateControls() {
    canUp.set(!m_generation.empty() && m_wantedPath!=m_root && m_wantedPath.starts_with(m_root+"/"));
    canPrevious.set(!m_generation.empty() && m_offset>0 && m_pageRequest.empty());
    canNext.set(!m_generation.empty() && m_offset+64<m_count && m_pageRequest.empty());
    const bool selected=!m_selectedPaths.empty(), single=m_selectedPaths.size()==1;
    canOpen.set(single && m_activateRequest.empty());
    const bool deleted=m_wantedPath=="Deleted" || m_wantedPath.starts_with("Deleted/");
    canRename.set(single); canTrash.set(selected && !deleted); canRestore.set(selected && deleted);
    canDuplicate.set(selected && !deleted); canMove.set(selected && !deleted); canRemove.set(selected && deleted);
    canCreateFolder.set(m_directoryReady && !m_generation.empty() && !deleted);
    canImportModels.set(modelsActive.get() && !m_container.empty() && !m_choosingModels && m_importRequest.empty() && !m_modelBusy);
    canImportFiles.set(filesActive.get() && m_directoryReady && !m_container.empty() && !m_generation.empty()
                       && !m_choosingFiles && m_operationRequests.size()+m_jobs.size()<128);
    canCopyFiles.set(selected && !deleted && m_directoryReady && m_resolveRequest.empty() && bool(onCopyFiles));
    canRevealFile.set(single && m_directoryReady && m_resolveRequest.empty() && bool(onRevealFile));
    canShareFiles.set(selected && !deleted && m_directoryReady && m_resolveRequest.empty() && bool(onShareFiles));
    canPasteFiles.set(canImportFiles.get() && !deleted && bool(onReadFiles));
    const auto &devices=deviceTargets.get();
    canSendToDevice.set(selected && !deleted && m_directoryReady && m_resolveRequest.empty()
                        && std::any_of(devices.begin(),devices.end(),[](const auto &device){return !device.peer.empty();}));
    if (!canSendToDevice.get() && m_resolveAction!="send") sendOpen.set(false);
    canSelectAll.set(!gridActive.get() && filesActive.get() && m_directoryReady && !m_entries.empty() &&
                     m_selectedPaths.size()<m_entries.size());
}
void NativeFilesViewModel::applyModelState(const Value &state) {
    if (string(state,"selectedContainer")!=m_container) return;
    if (const auto busy=boolean(state,"busy")) m_modelBusy=*busy;
    const auto job=string(state,"currentJobId"), stateText=string(state,"status"), error=string(state,"errorString");
    m_modelCurrentJob=job; canCancelModelImport.set(m_modelBusy && !job.empty());
    if (m_modelBusy && !stateText.empty()) modelImportStatus.set(stateText);
    else if (!m_modelBusy && m_importJob.empty()) modelImportStatus.set("");
    if (const auto *selected=field(state,"selectedJobId")) {
        auto value=selected->get<std::string>(); m_modelSelectedJob=value?value->get():std::string{};
    }
    if (const auto *value=field(state,"jobs")) if (auto array=value->get<Value::Array>()) {
        std::vector<NativeStorageModelJob> jobs;
        for (const auto &row:array->get()) {
            const auto id=string(row,"id"); if (id.empty() || id.size()>128 || jobs.size()>=256) continue;
            const auto failed=number(row,"failed").value_or(0),pending=number(row,"pending").value_or(0);
            auto summary=string(row,"state")+" · "+std::to_string(number(row,"succeeded").value_or(0))+" succeeded · "+
                std::to_string(failed)+" failed · "+std::to_string(number(row,"unknown").value_or(0))+" need verification";
            auto detail=string(row,"reason"); if (detail.empty()) detail=string(row,"stage");
            jobs.push_back({id,std::move(summary),std::move(detail),id==m_modelSelectedJob,(failed>0 || pending>0) && !m_modelBusy});
        }
        hasModelJobs.set(!jobs.empty()); modelJobs.set(std::move(jobs));
    }
    if (const auto *value=field(state,"jobItems")) if (auto array=value->get<Value::Array>()) {
        std::vector<NativeStorageModelJobItem> items;
        for (const auto &row:array->get()) {
            if (items.size()>=512) break;
            auto label=string(row,"name")+" · "+string(row,"state");
            const auto itemError=string(row,"error"); if (!itemError.empty()) label+=" · "+itemError;
            items.push_back({std::to_string(items.size()),std::move(label)});
        }
        modelJobItems.set(std::move(items));
    }
    hasMoreModelItems.set(!m_modelSelectedJob.empty() && boolean(state,"hasMoreJobItems").value_or(false));
    if (!job.empty() && job==m_importJob && m_importContainer==m_container) {
        auto label=stateText;
        if (m_modelBusy) if (const auto *progress=field(state,"progress")) if (const auto fraction=progress->get<double>();
            fraction && fraction->get()>=0 && fraction->get()<=1)
            label+=" ("+std::to_string(int(fraction->get()*100))+"%)";
        if (!label.empty()) {
            if (m_modelBusy) modelImportStatus.set(label);
            else { modelImportStatus.set(""); activity.set(label); }
        }
        if (!m_modelBusy) {
            if (!error.empty()) recordError("Model import "+job,error);
            m_importJob.clear(); m_importContainer.clear();
        }
    }
    updateControls();
}
void NativeFilesViewModel::selected(const std::optional<lvui::TableSelection> &selection) {
    if (gridActive.get()) return;
    std::vector<std::string> paths;
    if (selection) if (const auto table=controller.get()) {
        // Rows mode: the controller owns the (possibly non-contiguous) row set.
        // A caller-supplied range that the table does not hold yet is applied
        // as a plain click on the anchor and a Shift-click on the current row.
        if (const auto current=table->selection(); !current || *current!=selection) {
            (void)table->select(selection->anchor); (void)table->select(selection->current,true);
        }
        const auto selectedRows=table->selected_rows();
        const auto rows=selectedRows?*selectedRows:std::vector<std::string>{};
        for (const auto &entry:m_entries)
            if (std::find(rows.begin(),rows.end(),entry.path)!=rows.end()) paths.push_back(entry.path);
    }
    setSelection(std::move(paths));
}
void NativeFilesViewModel::setSelection(std::vector<std::string> paths) {
    if (paths!=m_selectedPaths) {
        closeMove(); closeRemove(); renameOpen.set(false);
        m_resolveRequest.clear(); m_resolveAction.clear(); m_resolveSelection.clear();
    }
    m_selectedPaths=std::move(paths);
    m_selected=m_selectedPaths.size()==1 ? m_selectedPaths.front() : std::string{};
    const auto slash=m_selected.find_last_of('/'); renameDraft.set(slash==std::string::npos?m_selected:m_selected.substr(slash+1));
    updateControls(); updateInspector();
}
void NativeFilesViewModel::updateInspector() {
    inspectorVisible.set(!m_selectedPaths.empty());
    if (m_selectedPaths.size()!=1) {
        inspectorTitle.set(m_selectedPaths.empty() ? std::string{} : std::to_string(m_selectedPaths.size())+" items selected");
        inspectorKind.set(""); inspectorSize.set(""); inspectorModified.set(""); inspectorPath.set("");
        return;
    }
    const auto entry=std::find_if(m_entries.begin(),m_entries.end(),[&](const auto &e){return e.path==m_selected;});
    if (entry==m_entries.end()) { inspectorVisible.set(false); return; }
    inspectorTitle.set(entry->name); inspectorKind.set(entry->kind); inspectorSize.set(entry->size);
    inspectorModified.set(entry->modified); inspectorPath.set(entry->path);
}
void NativeFilesViewModel::requestThumbnails() {
    if (!gridActive.get() || !onThumbnails || !m_thumbnailRequest.empty() || m_generation.empty()
        || m_loadedRevision!=m_directoryRevision) return;
    std::vector<std::string> rows, paths;
    const auto &grid=gridRows.get();
    for (std::size_t index=0;index<grid.size() && index<m_entries.size();++index)
        if (!grid[index].hasThumbnail && m_entries[index].previewable) {
            rows.push_back(grid[index].id); paths.push_back(m_entries[index].path);
        }
    if (rows.empty()) return;
    Value::Array values; for (const auto &path:paths) values.emplace_back(path);
    m_thumbnailRequest=request("directoryResolve",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},
                                                   {"paths",Value(std::move(values))}});
    if (m_thumbnailRequest.empty()) return;
    m_thumbnailRows=std::move(rows); m_thumbnailPaths=std::move(paths);
    m_thumbnailGeneration=m_generation; m_thumbnailRevision=m_directoryRevision;
}
void NativeFilesViewModel::setGridThumbnail(const std::string &id, std::shared_ptr<const ii::gui::RasterImage> image) {
    if (!image) return;
    auto rows=gridRows.get();
    const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto &item){return item.id==id;});
    if (row==rows.end()) return;
    row->thumbnail=std::move(image); row->hasThumbnail=true; gridRows.set(std::move(rows));
}
void NativeFilesViewModel::selectAll() {
    if (!canSelectAll.get()) return;
    const auto table=controller.get();
    if (!table) return;
    if (!table->select_all()) return;
    if (const auto selection=table->selection()) selected(*selection);
}
void NativeFilesViewModel::showList() {
    if (!gridActive.get()) return;
    gridActive.set(false); (void)controller.get()->clear_selection(); setSelection({});
}
void NativeFilesViewModel::showGrid() {
    if (gridActive.get()) return;
    (void)controller.get()->clear_selection(); setSelection({}); gridActive.set(true); updateControls(); requestThumbnails();
}
void NativeFilesViewModel::gridSelected(const std::vector<std::string> &keys) {
    if (!gridActive.get()) return;
    std::vector<std::string> paths;
    for (const auto &row:gridRows.get())
        if (std::find(keys.begin(),keys.end(),row.id)!=keys.end()) paths.push_back(row.path);
    setSelection(std::move(paths));
}
void NativeFilesViewModel::gridActivated(const std::string &key) {
    if (!gridActive.get()) return;
    const auto &rows=gridRows.get();
    const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto &item){return item.id==key;});
    if (row==rows.end() || !canOpen.get() || m_selected!=row->path) return;
    openSelected();
}
void NativeFilesViewModel::chooseModels() {
    if (!canImportModels.get() || !onChooseModels) return;
    m_choosingModels=true; m_chooseContainer=m_container; updateControls(); onChooseModels();
}
void NativeFilesViewModel::chooseFiles() {
    if (!canImportFiles.get() || !onChooseFiles) return;
    m_choosingFiles=true; m_chooseFilesContainer=m_container; m_chooseFilesPath=m_wantedPath;
    m_chooseFilesGeneration=m_generation; updateControls(); onChooseFiles();
}
void NativeFilesViewModel::fileChooserFailed(const std::string &message) {
    if (!m_choosingFiles) return;
    m_choosingFiles=false; m_chooseFilesContainer.clear(); m_chooseFilesPath.clear(); m_chooseFilesGeneration.clear();
    if (!message.empty()) { activity.set(message); recordError("File import",message); }
    updateControls();
}
void NativeFilesViewModel::filesChosen(const std::vector<std::string> &paths) {
    if (!m_choosingFiles) return;
    m_choosingFiles=false;
    const auto container=std::exchange(m_chooseFilesContainer,{}), destination=std::exchange(m_chooseFilesPath,{});
    const auto generation=std::exchange(m_chooseFilesGeneration,{});
    if (paths.empty()) { updateControls(); return; }
    if (container!=m_container || destination!=m_wantedPath || generation!=m_generation || !m_directoryReady) {
        activity.set("The destination changed; choose files again"); updateControls(); return;
    }
    if (paths.size()>128 || paths.size()+m_operationRequests.size()+m_jobs.size()>128) {
        activity.set("Too many file operations are pending"); updateControls(); return;
    }
    std::vector<std::string> unique;
    for (const auto &path:paths) {
        const std::filesystem::path input(path);
        if (path.empty() || path.size()>4096 || path.find('\0')!=std::string::npos || !input.is_absolute()
            || input.lexically_normal()!=input) {
            activity.set("Invalid file path"); updateControls(); return;
        }
        if (std::find(unique.begin(),unique.end(),path)==unique.end()) unique.push_back(path);
    }
    for (const auto &path:unique) submitOperation("copy",destination,path);
    updateControls();
}
void NativeFilesViewModel::modelChooserFailed(const std::string &message) {
    if (!m_choosingModels) return;
    m_choosingModels=false; m_chooseContainer.clear();
    if (!message.empty()) { activity.set(message); recordError("Model import",message); }
    updateControls();
}
void NativeFilesViewModel::modelsChosen(const std::vector<std::string> &paths) {
    if (!m_choosingModels) return;
    m_choosingModels=false;
    const auto chosenContainer=std::exchange(m_chooseContainer,{});
    if (paths.empty()) { updateControls(); return; }
    if (m_container.empty() || m_container!=chosenContainer) {
        activity.set("The selected Society drive changed; choose models again"); updateControls(); return;
    }
    if (paths.size()>512) { activity.set("Too many models selected"); updateControls(); return; }
    Value::Array sources;
    for (const auto &path:paths) {
        if (path.empty() || path.size()>4096 || path.find('\0')!=std::string::npos || !std::filesystem::path(path).is_absolute()) {
            activity.set("Invalid model path"); updateControls(); return;
        }
        sources.emplace_back(path);
    }
    m_importRequest=request("import",{{"sources",Value(std::move(sources))}});
    if (!m_importRequest.empty()) { m_importRequestContainer=chosenContainer; activity.set("Submitting model import"); }
    else recordError("Model import","Could not submit models");
    updateControls();
}
void NativeFilesViewModel::openSelected() {
    if (!canOpen.get()) return;
    const auto found=std::find_if(m_entries.begin(),m_entries.end(),[&](const auto &entry){return entry.path==m_selected;});
    if (found==m_entries.end()) return;
    if (found->directory) { open(m_selected); return; }
    m_openingFile=m_selected;
    m_activateRequest=request("directoryActivate",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},{"path",Value(m_openingFile)}});
    if (m_activateRequest.empty()) m_openingFile.clear();
    else activity.set("Preparing file");
    updateControls();
}
void NativeFilesViewModel::resolveSelection(const std::string &action) {
    if ((action=="copy" && !canCopyFiles.get()) || (action=="reveal" && !canRevealFile.get())
        || (action=="share" && !canShareFiles.get()) || (action=="send" && !canSendToDevice.get())) return;
    Value::Array paths; for (const auto &path:m_selectedPaths) paths.emplace_back(path);
    m_resolveSelection=m_selectedPaths; m_resolveGeneration=m_generation; m_resolveRevision=m_directoryRevision; m_resolveAction=action;
    m_resolveRequest=request("directoryResolve",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},
                                                {"paths",Value(std::move(paths))}});
    if (m_resolveRequest.empty()) { m_resolveSelection.clear(); m_resolveAction.clear(); }
    else activity.set("Preparing the selected files");
    updateControls();
}
void NativeFilesViewModel::copySelected() { resolveSelection("copy"); }
void NativeFilesViewModel::revealSelected() { resolveSelection("reveal"); }
void NativeFilesViewModel::shareSelected() { resolveSelection("share"); }
void NativeFilesViewModel::showSendToDevice() { if (canSendToDevice.get()) sendOpen.set(true); }
void NativeFilesViewModel::closeSendToDevice() { sendOpen.set(false); }
void NativeFilesViewModel::sendToDevice(const std::string &id) {
    if (!sendOpen.get() || !canSendToDevice.get()) return;
    const auto &targets=deviceTargets.get();
    const auto found=std::find_if(targets.begin(),targets.end(),[&](const auto &target){return target.id==id;});
    if (found==targets.end() || found->peer.empty()) { activity.set("The device is not connected"); return; }
    sendOpen.set(false); m_sendPeer=found->peer;
    resolveSelection("send");
    if (m_resolveRequest.empty()) m_sendPeer.clear();
}
void NativeFilesViewModel::editCommand(lvui::EditCommand command) {
    switch (command) {
    case lvui::EditCommand::copy: copySelected(); break;
    case lvui::EditCommand::paste: pasteFiles(); break;
    case lvui::EditCommand::delete_selection:
        if (canTrash.get()) trashSelected(); else if (canRemove.get()) showRemove();
        break;
    case lvui::EditCommand::cut: break; // Files are moved with Move to…, not through the clipboard.
    }
}
void NativeFilesViewModel::pasteFiles() {
    if (!canPasteFiles.get() || !onReadFiles) return;
    m_choosingFiles=true; m_chooseFilesContainer=m_container; m_chooseFilesPath=m_wantedPath;
    m_chooseFilesGeneration=m_generation; updateControls();
    std::vector<std::string> paths;
    if (const auto error=onReadFiles(paths)) { fileChooserFailed(*error); return; }
    if (paths.empty()) { fileChooserFailed("The clipboard does not contain files"); return; }
    filesChosen(paths);
}
void NativeFilesViewModel::up() { if (canUp.get()) open(m_wantedPath.substr(0,m_wantedPath.find_last_of('/'))); }
void NativeFilesViewModel::previous() { if (canPrevious.get()) { m_offset-=std::min<std::size_t>(m_offset,64); m_loadedRevision.clear(); clearRows(); requestPage(); updateControls(); } }
void NativeFilesViewModel::next() { if (canNext.get()) { m_offset+=64; m_loadedRevision.clear(); clearRows(); requestPage(); updateControls(); } }
void NativeFilesViewModel::refresh() {
    if (!m_generation.empty() && m_stateRequest.empty()) m_stateRequest=request("directoryState");
    queryJobs();
}
void NativeFilesViewModel::queryJobs() {
    for (const auto &[jobId,container]:m_jobs) {
        if (container!=m_container || std::any_of(m_jobQueries.begin(),m_jobQueries.end(),[&](const auto &query){return query.second==jobId;})) continue;
        const auto query=request("fileJobStatus",{{"jobId",Value(jobId)}});
        if (!query.empty()) m_jobQueries.emplace(query,jobId);
    }
}
void NativeFilesViewModel::reconnect() {
    if (!canReconnect.get() || !onReconnect) return;
    canReconnect.set(false); status.set("Connecting to Society"); onReconnect();
}
void NativeFilesViewModel::searchEdited(const std::string &value) {
    searchDraft.set(value);
    if (!modelsOverview.get()) return;
    auto query=value;
    std::transform(query.begin(),query.end(),query.begin(),[](unsigned char ch){return static_cast<char>(std::tolower(ch));});
    std::vector<NativeStorageModelCard> visible;
    for (const auto &card:m_allModels) {
        auto text=card.title+" "+card.description;
        std::transform(text.begin(),text.end(),text.begin(),[](unsigned char ch){return static_cast<char>(std::tolower(ch));});
        if (query.empty() || text.find(query)!=std::string::npos) visible.push_back(card);
    }
    modelCards.set(std::move(visible));
}
void NativeFilesViewModel::search() {
    if (searchDraft.get().size()>1024) { status.set("Search text is too long"); return; }
    m_search=searchDraft.get(); open(m_wantedPath);
}
void NativeFilesViewModel::setSort(const std::string &field,const std::string &label) {
    if (m_sort==field) m_descending=!m_descending;
    else { m_sort=field; m_descending=false; }
    sortLabel.set("Sort: "+label+(m_descending?" (descending)":" (ascending)"));
    open(m_wantedPath);
}
void NativeFilesViewModel::sortName() { setSort("name","Name"); }
void NativeFilesViewModel::sortDate() { setSort("modified","Date"); }
void NativeFilesViewModel::sortKind() { setSort("kind","Kind"); }
void NativeFilesViewModel::sortSize() { setSort("size","Size"); }
void NativeFilesViewModel::selectSection(std::string root) {
    remoteActive.set(false); m_remoteDevice.clear(); m_remotePeer.clear(); remoteEntries.set({});
    auto devices=deviceTargets.get(); for (auto &device:devices) device.selected=false; deviceTargets.set(std::move(devices));
    m_root=std::move(root); filesActive.set(m_root=="Files"); modelsActive.set(m_root=="Models"); deletedActive.set(m_root=="Deleted");
    if (m_container.empty()) {
        if (m_wantedPath!=m_root) {
            m_search.clear(); searchDraft.set("");
            if (onSearchChanged) onSearchChanged("");
        }
        m_wantedPath=m_root; updateOverview(m_wantedPath); path.set(m_root); clearRows(); updateControls(); return;
    }
    open(m_root);
}
void NativeFilesViewModel::showFiles() { selectSection("Files"); }
void NativeFilesViewModel::showModels() { selectSection("Models"); }
void NativeFilesViewModel::showDeleted() { selectSection("Deleted"); }
bool NativeFilesViewModel::navigateRelative(const std::string &value) {
    if (!validRelative(value)) return false;
    const auto section = value.substr(0, value.find('/'));
    const auto rows = storageSections.get();
    const auto found = std::find_if(rows.begin(), rows.end(), [&](const auto &row) { return row.directory == section; });
    if (found == rows.end()) return false;
    activateStorageSection(found->id);
    if (value != section) open(value);
    return true;
}
void NativeFilesViewModel::setStorageSections(std::vector<NativeStorageSection> sections) {
    for (auto &section : sections) section.selected = section.directory == m_root;
    storageSections.set(std::move(sections));
}
void NativeFilesViewModel::activateStorageSection(const std::string &id) {
    auto sections = storageSections.get();
    const auto found = std::find_if(sections.begin(), sections.end(), [&](const auto &section) { return section.id == id; });
    if (found == sections.end() || !validRelative(found->directory) || found->directory.find('/') != std::string::npos) return;
    const auto directory = found->directory;
    for (auto &section : sections) section.selected = section.id == id;
    storageSections.set(std::move(sections));
    selectSection(directory);
}
void NativeFilesViewModel::updateOverview(const std::string &value) {
    const bool photos=value=="Photos" && m_root=="Photos";
    const bool wasVisible=photosOverview.get() && m_storageVisible;
    photosOverview.set(photos);
    modelsOverview.set(value=="Models" && m_root=="Models");
    if (onPhotoVisibilityChanged && wasVisible!=(photos && m_storageVisible))
        onPhotoVisibilityChanged(photos && m_storageVisible);
}
void NativeFilesViewModel::setStorageVisible(bool visible) {
    if (m_storageVisible==visible) return;
    m_storageVisible=visible;
    if (onPhotoVisibilityChanged && photosOverview.get()) onPhotoVisibilityChanged(visible);
}
void NativeFilesViewModel::setModelCards(std::vector<NativeStorageModelCard> cards,std::string value) {
    m_allModels=std::move(cards); catalogStatus.set(std::move(value));
    if (modelMenuOpen.get() && std::none_of(m_allModels.begin(),m_allModels.end(),[&](const auto &card){return card.id==m_modelMenuId;})) closeModelMenu();
    if (modelsOverview.get()) searchEdited(searchDraft.get());
    else modelCards.set(m_allModels);
}
void NativeFilesViewModel::setModelCategories(std::vector<NativeStorageCategory> categories) {
    std::vector<NativeStorageCategory> valid;
    for (auto &category:categories) {
        if (category.id.empty() || category.name.empty() || category.id.size()>256 || category.id.find_first_of("/\\")!=std::string::npos) continue;
        if (std::none_of(valid.begin(),valid.end(),[&](const auto &row){return row.id==category.id;})) valid.push_back(std::move(category));
    }
    modelCategories.set(std::move(valid));
}
void NativeFilesViewModel::showModelMenu(const std::string &id) {
    const auto found=std::find_if(m_allModels.begin(),m_allModels.end(),[&](const auto &card){return card.id==id;});
    if (found==m_allModels.end() || !modelsOverview.get()) return;
    m_modelMenuId=id; modelMenuTitle.set(found->title); modelMenuOpen.set(true);
}
void NativeFilesViewModel::closeModelMenu() {modelMenuOpen.set(false);m_modelMenuId.clear();}
void NativeFilesViewModel::openMenuModel() {
    const auto id=m_modelMenuId; closeModelMenu();
    if (!id.empty() && modelAction) {auto action=modelAction(id);if (action) action();}
}
void NativeFilesViewModel::modelRequest(std::string_view operation,Value::Object fields) {
    const auto id=request(operation,std::move(fields));
    if (!id.empty()) m_modelRequests.emplace(id,std::pair{std::string(operation),m_container});
}
void NativeFilesViewModel::recategorizeModel(const std::string &category) {
    if (!modelMenuOpen.get() || m_modelBusy) return;
    const auto found=std::find_if(m_allModels.begin(),m_allModels.end(),[&](const auto &card){return card.id==m_modelMenuId;});
    const auto &categories=modelCategories.get();
    if (found==m_allModels.end() || found->path.empty() || !std::filesystem::path(found->path).is_absolute()
        || std::none_of(categories.begin(),categories.end(),[&](const auto &item){return item.id==category;})) return;
    modelRequest("recategorize",{{"path",Value(found->path)},{"category",Value(category)}});
    closeModelMenu();
}
void NativeFilesViewModel::cancelModelImport() {if (canCancelModelImport.get()) modelRequest("cancel");}
void NativeFilesViewModel::toggleModelHistory() {
    modelHistoryOpen.set(!modelHistoryOpen.get());
    if (modelHistoryOpen.get()) modelRequest("refreshJobs");
}
void NativeFilesViewModel::closeModelHistory() {modelHistoryOpen.set(false);}
void NativeFilesViewModel::selectModelJob(const std::string &id) {
    const auto &jobs=modelJobs.get();
    if (std::any_of(jobs.begin(),jobs.end(),[&](const auto &job){return job.id==id;})) modelRequest("selectJob",{{"jobId",Value(id)}});
}
void NativeFilesViewModel::retryModelJob(const std::string &id) {
    const auto &jobs=modelJobs.get();
    if (std::any_of(jobs.begin(),jobs.end(),[&](const auto &job){return job.id==id && job.canRetry;})) modelRequest("retryFailed",{{"jobId",Value(id)}});
}
void NativeFilesViewModel::loadMoreModelItems() {if (hasMoreModelItems.get()) modelRequest("loadMoreJobItems");}
void NativeFilesViewModel::setStorageTargets(std::vector<NativeStorageTarget> devices,
                                             std::vector<NativeStorageTarget> guilds,
                                             std::vector<NativeStorageTarget> organizations) {
    hasDevices.set(!devices.empty()); hasGuilds.set(!guilds.empty()); hasOrganizations.set(!organizations.empty());
    deviceTargets.set(std::move(devices)); guildTargets.set(std::move(guilds)); organizationTargets.set(std::move(organizations));
    updateControls();
}
void NativeFilesViewModel::activateDevice(const std::string &id) {
    auto targets=deviceTargets.get();
    const auto found=std::find_if(targets.begin(),targets.end(),[&](const auto &target){return target.id==id;});
    if (found==targets.end()) return;
    m_remoteDevice=id; m_remotePeer=found->peer; m_remoteCursor.clear();
    remoteTitle.set(found->name); remotePath.set(""); remoteEntries.set({}); remoteCanUp.set(false); remoteCanMore.set(false); remoteCanPrevious.set(false);
    remoteActive.set(true); updateOverview("");
    auto sections=storageSections.get(); for (auto &section:sections) section.selected=false; storageSections.set(std::move(sections));
    for (auto &target:targets) target.selected=target.id==id; deviceTargets.set(std::move(targets));
    m_remoteNeedsBrowse=!m_remotePeer.empty();
    if (m_remoteNeedsBrowse && !m_remoteBusy) {
        const auto requestId=request("storageNetworkBrowse",{{"peer",Value(m_remotePeer)},{"path",Value("")},{"cursor",Value("")}});
        if (!requestId.empty()) {m_remoteRequests.emplace(requestId,"browse");m_remoteNeedsBrowse=false;}
        remoteStatus.set("Connecting to device");
    } else remoteStatus.set(m_remotePeer.empty()?"Keep Society open on both devices to connect automatically":"Waiting for device connection");
}
void NativeFilesViewModel::applyNetwork(const Value &network) {
    if (string(network,"container")!=m_container) {
        setStorageTargets({},{},{}); remoteEntries.set({}); nearbyTargets.set({}); deviceSignedIn.set(false);
        m_remoteBusy=false;
        m_pairingQr.clear(); pairingHasQr.set(false); pairingImage.set({});
        if (remoteActive.get()) remoteStatus.set("Device connections are unavailable");
        return;
    }
    std::vector<NativeStorageTarget> targets;
    if (const auto *value=field(network,"devices")) if (auto array=value->get<Value::Array>()) {
        for (const auto &row:array->get()) {
            auto id=string(row,"id"),name=string(row,"name"),icon=string(row,"icon"),peer=string(row,"peer");
            if (id.empty() || name.empty() || id.size()>256 || name.size()>1024 || peer.size()>256) continue;
            if (icon!="screens" && icon!="iPhoneDevice" && icon!="nodesdataColumn") icon="screens";
            targets.push_back({id,name,icon,string(row,"status"),peer,id==m_remoteDevice});
        }
    }
    setStorageTargets(targets,{},{});
    m_remoteBusy=boolean(network,"busy").value_or(false);
    deviceSignedIn.set(boolean(network,"signedIn").value_or(false));
    deviceStatus.set(string(network,"status"));
    if (!devicesPanelOpen.get()) serverDraft.set(string(network,"relay"));
    std::vector<NativeStorageTarget> nearby;
    if (const auto *value=field(network,"nearby")) if (auto array=value->get<Value::Array>()) {
        for (const auto &row:array->get()) {
            const auto id=string(row,"id"),name=string(row,"name"),kind=string(row,"kind");
            if (id.empty() || name.empty() || id.size()>256 || name.size()>1024 || boolean(row,"connected")==true) continue;
            nearby.push_back({id,name,kind=="phone"?"iPhoneDevice":kind=="tablet"?"nodesdataColumn":"screens",{}, {}});
        }
    }
    nearbyTargets.set(std::move(nearby));
    if (const auto *pairing=field(network,"pairing")) {
        pairingStatus.set(string(*pairing,"message")); pairingVerification.set(string(*pairing,"verification"));
        pairingCanConfirm.set(boolean(*pairing,"canConfirm").value_or(false));
        pairingInvited.set(string(*pairing,"phase")=="invited");
        const auto seconds=number(*pairing,"seconds").value_or(0);
        pairingExpiry.set(seconds?std::to_string(seconds)+" seconds remaining":std::string{});
        const auto qr=string(*pairing,"qr");
        if (qr!=m_pairingQr) {
            m_pairingQr=qr; pairingHasQr.set(!qr.empty());
            if (onPairingQrChanged) onPairingQrChanged(qr);
        }
    }
    if (!remoteActive.get()) return;
    const auto selected=std::find_if(targets.begin(),targets.end(),[&](const auto &target){return target.id==m_remoteDevice;});
    const auto peer=selected==targets.end()?std::string{}:selected->peer;
    if (peer!=m_remotePeer) {m_remotePeer=peer;m_remoteNeedsBrowse=!peer.empty();remoteEntries.set({});remotePath.set("");}
    if (peer.empty()) {remoteStatus.set("Keep Society open on both devices to connect automatically");remoteCanMore.set(false);remoteCanPrevious.set(false);return;}
    const bool busy=m_remoteBusy;
    if (m_remoteNeedsBrowse && !busy) {
        const auto requestId=request("storageNetworkBrowse",{{"peer",Value(peer)},{"path",Value("")},{"cursor",Value("")}});
        if (!requestId.empty()) {m_remoteRequests.emplace(requestId,"browse");m_remoteNeedsBrowse=false;}
    }
    if (string(network,"host")!=peer || m_remoteNeedsBrowse) {remoteStatus.set("Connecting to device");return;}
    const auto current=string(network,"path");
    if (!current.empty() && !validRelative(current)) return;
    std::vector<NativeStorageRemoteEntry> entries;
    if (const auto *value=field(network,"entries")) if (auto array=value->get<Value::Array>()) {
        for (const auto &row:array->get()) {
            const auto name=string(row,"name"); const auto directory=boolean(row,"directory");
            if (!directory || name.empty() || name=="." || name==".." || name.find_first_of("/\\")!=std::string::npos) continue;
            const auto path=current.empty()?name:current+"/"+name;
            if (!validRelative(path) && name.front()!='.') continue;
            entries.push_back({path,name,fileIcon(*directory,{},name),*directory});
        }
    }
    remotePath.set(current); remoteEntries.set(std::move(entries)); m_remoteCursor=string(network,"cursor");
    m_remoteOffset=number(network,"offset").value_or(0); m_remoteCount=number(network,"total").value_or(remoteEntries.get().size());
    remoteCanUp.set(!current.empty() && !busy);
    remoteCanPrevious.set(m_remoteOffset>0 && !busy);
    remoteCanMore.set((m_remoteOffset+256<m_remoteCount || !m_remoteCursor.empty()) && !busy);
    auto text=string(network,"status");
    remoteStatus.set(text);
}
void NativeFilesViewModel::activateRemoteEntry(const std::string &id) {
    if (!remoteActive.get() || m_remotePeer.empty()) return;
    const auto &entries=remoteEntries.get();
    const auto found=std::find_if(entries.begin(),entries.end(),[&](const auto &entry){return entry.id==id;});
    if (found==entries.end()) return;
    const auto operation=found->directory?"storageNetworkBrowse":"storageNetworkDownload";
    const auto requestId=request(operation,{{"peer",Value(m_remotePeer)},{"path",Value(id)},{"cursor",Value("")}});
    if (!requestId.empty()) m_remoteRequests.emplace(requestId,found->directory?"browse":"download");
}
void NativeFilesViewModel::remoteUp() {
    if (!remoteCanUp.get()) return;
    const auto &path=remotePath.get(); const auto slash=path.find_last_of('/');
    const auto parent=slash==std::string::npos?std::string{}:path.substr(0,slash);
    const auto id=request("storageNetworkBrowse",{{"peer",Value(m_remotePeer)},{"path",Value(parent)},{"cursor",Value("")}});
    if (!id.empty()) m_remoteRequests.emplace(id,"browse");
}
void NativeFilesViewModel::remoteMore() {
    if (!remoteCanMore.get()) return;
    const bool cached=m_remoteOffset+256<m_remoteCount;
    const auto id=cached?request("storageNetworkPage",{{"peer",Value(m_remotePeer)},{"path",Value(remotePath.get())},{"offset",Value(std::int64_t(m_remoteOffset+256))}})
                        :request("storageNetworkBrowse",{{"peer",Value(m_remotePeer)},{"path",Value(remotePath.get())},{"cursor",Value(m_remoteCursor)}});
    if (!id.empty()) m_remoteRequests.emplace(id,"browse");
}
void NativeFilesViewModel::remotePrevious() {
    if (!remoteCanPrevious.get()) return;
    const auto id=request("storageNetworkPage",{{"peer",Value(m_remotePeer)},{"path",Value(remotePath.get())},{"offset",Value(std::int64_t(m_remoteOffset-256))}});
    if (!id.empty()) m_remoteRequests.emplace(id,"browse");
}
void NativeFilesViewModel::networkAction(std::string_view operation,Value::Object fields) {
    const auto id=request(operation,std::move(fields));
    if (!id.empty()) m_remoteRequests.emplace(id,"panel");
}
void NativeFilesViewModel::openDevicesPanel() { devicesPanelOpen.set(true); }
void NativeFilesViewModel::closeDevicesPanel() {
    if (!devicesPanelOpen.get()) return;
    devicesPanelOpen.set(false); pairingDraft.set("");
    networkAction("storageNetworkPairCancel");
}
void NativeFilesViewModel::openDeviceAccount() { closeDevicesPanel(); if (onAccountRequested) onAccountRequested(); }
void NativeFilesViewModel::syncDevices() { networkAction("storageNetworkSync"); }
void NativeFilesViewModel::serverEdited(const std::string &value) {serverDraft.set(value);}
void NativeFilesViewModel::connectServer() {networkAction("storageNetworkServer",{{"address",Value(serverDraft.get())}});}
void NativeFilesViewModel::useNearbyDevices() {serverDraft.set("");connectServer();}
void NativeFilesViewModel::showPairingQr() {networkAction("storageNetworkPairStart");}
void NativeFilesViewModel::acceptPairing() {if (pairingInvited.get()) networkAction("storageNetworkPairAccept");}
void NativeFilesViewModel::confirmPairing() {if (pairingCanConfirm.get()) networkAction("storageNetworkPairConfirm");}
void NativeFilesViewModel::cancelPairing() {networkAction("storageNetworkPairCancel");}
void NativeFilesViewModel::pairingEdited(const std::string &value) {pairingDraft.set(value);}
void NativeFilesViewModel::joinPairing() {
    if (!pairingDraft.get().empty() && pairingDraft.get().size()<=8192)
        networkAction("storageNetworkPairScan",{{"code",Value(pairingDraft.get())}});
}
void NativeFilesViewModel::copyPairingLink() {if (!m_pairingQr.empty() && onCopyPairingLink) onCopyPairingLink(m_pairingQr);}
void NativeFilesViewModel::inviteNearby(const std::string &id) {
    const auto &rows=nearbyTargets.get();
    if (std::any_of(rows.begin(),rows.end(),[&](const auto &row){return row.id==id;}))
        networkAction("storageNetworkPairInvite",{{"device",Value(id)}});
}
void NativeFilesViewModel::navigateModelFolder(const std::string &relative) {
    if (m_root!="Models" || !validRelative(relative) || (relative!="Models" && !relative.starts_with("Models/"))) return;
    if (!m_container.empty()) open(relative);
}
void NativeFilesViewModel::showRename() { if (canRename.get()) renameOpen.set(true); }
void NativeFilesViewModel::closeRename() { renameOpen.set(false); }
void NativeFilesViewModel::renameEdited(const std::string &value) { renameDraft.set(value); }
void NativeFilesViewModel::renameSelected() {
    const auto &name=renameDraft.get();
    if (!canRename.get() || !validName(name)) return;
    submitOperation("rename",name); renameOpen.set(false);
}
void NativeFilesViewModel::trashSelected() { if (canTrash.get()) submitSelection("trash"); }
void NativeFilesViewModel::restoreSelected() { if (canRestore.get()) submitSelection("restore"); }
void NativeFilesViewModel::duplicateSelected() { if (canDuplicate.get()) submitSelection("duplicate"); }
void NativeFilesViewModel::showMove() {
    if (!canMove.get()) return;
    m_moveTargets=m_selectedPaths; moveDraft.set(m_root); moveOpen.set(true);
}
void NativeFilesViewModel::closeMove() { moveOpen.set(false); m_moveTargets.clear(); }
void NativeFilesViewModel::moveEdited(const std::string &value) { moveDraft.set(value); }
void NativeFilesViewModel::moveSelected() {
    if (!moveOpen.get() || !canMove.get() || m_selectedPaths!=m_moveTargets || !validRelative(moveDraft.get())) return;
    const auto paths=m_moveTargets;
    const auto destination=moveDraft.get();
    for (const auto &path:paths) submitOperation("move",destination,path);
    closeMove();
}
void NativeFilesViewModel::showCreateFolder() { if (canCreateFolder.get()) { folderDraft.set(""); folderOpen.set(true); } }
void NativeFilesViewModel::closeCreateFolder() { folderOpen.set(false); }
void NativeFilesViewModel::folderEdited(const std::string &value) { folderDraft.set(value); }
void NativeFilesViewModel::createFolder() {
    if (!folderOpen.get() || !canCreateFolder.get() || !validName(folderDraft.get())) return;
    submitOperation("create-directory",folderDraft.get(),m_wantedPath); closeCreateFolder();
}
void NativeFilesViewModel::showRemove() {
    if (!canRemove.get()) return;
    m_removeTargets=m_selectedPaths;
    removePrompt.set(m_removeTargets.size()==1 ? "Delete permanently: "+m_removeTargets.front()+"?"
                                              : "Delete "+std::to_string(m_removeTargets.size())+" selected items permanently?");
    removeOpen.set(true);
}
void NativeFilesViewModel::closeRemove() { removeOpen.set(false); m_removeTargets.clear(); }
void NativeFilesViewModel::removeSelected() {
    if (!removeOpen.get() || !canRemove.get() || m_selectedPaths!=m_removeTargets) return;
    submitSelection("remove"); closeRemove();
}
void NativeFilesViewModel::submitSelection(const std::string &action) {
    const auto paths=m_selectedPaths;
    for (const auto &path:paths) submitOperation(action,{},path);
}
bool NativeFilesViewModel::submitOperation(const std::string &action,const std::string &argument,const std::string &source) {
    const auto target=source.empty()?m_selected:source;
    if (m_operationRequests.size()+m_jobs.size()>=128) {
        activity.set("Too many file operations are pending"); recordError(target,activity.get()); return false;
    }
    Value::Object args{{"action",Value(action)},{"path",Value(target)}};
    if (!argument.empty()) args.emplace("argument",Value(argument));
    const auto id=request("fileOperation",std::move(args));
    if (!id.empty()) { m_operationRequests.emplace(id,m_container); m_requestTargets.emplace(id,target); activity.set("Submitting file operation"); return true; }
    recordError(target,"Could not send file operation"); return false;
}
void NativeFilesViewModel::recordError(const std::string &path,const std::string &message) {
    const auto entry=path.empty()?message:path+": "+message;
    if (entry.empty()) return;
    if (std::find(m_errors.begin(),m_errors.end(),entry)==m_errors.end()) m_errors.push_back(entry);
    if (m_errors.size()>128) { m_errors.erase(m_errors.begin()); ++m_omittedErrors; }
    m_errorCursor=m_errors.size()-1;
    updateErrors();
    m_notificationQueue.push(entry);
    notificationMessage.set(std::string(m_notificationQueue.current()));
    if (onNotificationChanged) onNotificationChanged();
}
void NativeFilesViewModel::dismissNotification() {
    m_notificationQueue.dismiss();
    notificationMessage.set(std::string(m_notificationQueue.current()));
    if (onNotificationChanged) onNotificationChanged();
}
void NativeFilesViewModel::updateErrors() {
    std::string joined=m_omittedErrors ? std::to_string(m_omittedErrors)+" older errors omitted" : std::string{};
    for (const auto &error:m_errors) { if (!joined.empty()) joined+="\n"; joined+=error; }
    errors.set(joined); hasErrors.set(!m_errors.empty());
    currentError.set(m_errors.empty()?std::string{}:m_errors[m_errorCursor]);
    errorCountLabel.set(m_errors.empty()?std::string{}:std::to_string(m_errorCursor+1)+" / "+std::to_string(m_errors.size())
                        +(m_omittedErrors?" ("+std::to_string(m_omittedErrors)+" older omitted)":""));
    canPreviousError.set(!m_errors.empty() && m_errorCursor>0);
    canNextError.set(!m_errors.empty() && m_errorCursor+1<m_errors.size());
}
void NativeFilesViewModel::clearErrors() { m_errors.clear(); m_omittedErrors=0; m_errorCursor=0; updateErrors(); }
void NativeFilesViewModel::previousError() { if (canPreviousError.get()) { --m_errorCursor; updateErrors(); } }
void NativeFilesViewModel::nextError() { if (canNextError.get()) { ++m_errorCursor; updateErrors(); } }
void NativeFilesViewModel::updateJob(const Value &job,const std::string &id) {
    const auto state=string(job,"state"), error=string(job,"error"), result=string(job,"path");
    if (state=="succeeded") { activity.set(result.empty()?"File operation completed":"File operation completed: "+result); m_jobs.erase(id); }
    else if (state=="attention") {
        const auto message=error.empty()?"File job "+id+" needs verification":error+" (job "+id+")";
        activity.set(result.empty()?message:"Result: "+result+". "+message);
        recordError(m_jobTargets[id],message);
    }
    else if (state=="failed" || state=="partial" || state=="cancelled") {
        const auto message=error.empty()?"File operation needs attention":error;
        activity.set(result.empty()?message:"Result: "+result+". "+message);
        recordError(m_jobTargets[id],message+" (job "+id+")"); m_jobs.erase(id); m_jobTargets.erase(id);
    } else activity.set("File job "+state);
}
void NativeFilesViewModel::disconnected() {
    if (!m_operationRequests.empty()) activity.set("A submitted operation may still be running; check its result before retrying");
    else if (!m_activateRequest.empty()) activity.set("File preparation was interrupted; reconnect and try again");
    for (const auto &[id,target]:m_requestTargets) { (void)id; recordError(target,"Submission outcome unknown; verify before retrying"); }
    if (!m_importRequest.empty()) {
        recordError("Model import","Submission outcome unknown; verify before retrying"); m_importRequest.clear();
        m_importRequestContainer.clear();
    }
    if (!m_importJob.empty()) modelImportStatus.set("Model import "+m_importJob+" may still be running; reconnect to check");
    m_modelBusy=false;
    m_operationRequests.clear(); m_requestTargets.clear(); m_jobQueries.clear();
    const bool hadContainer=!m_container.empty();
    m_container.clear(); activeContainer.set(""); m_generation.clear(); m_directoryRevision.clear(); m_openRequest.clear(); m_pageRequest.clear(); m_stateRequest.clear(); m_activateRequest.clear(); m_openingFile.clear();
    m_remoteRequests.clear(); m_remoteDevice.clear(); m_remotePeer.clear(); remoteActive.set(false); remoteEntries.set({}); setStorageTargets({},{},{});
    m_remoteBusy=false; m_remoteNeedsBrowse=false;
    m_modelRequests.clear(); closeModelMenu(); modelJobs.set({}); modelJobItems.set({}); hasModelJobs.set(false);
    hasMoreModelItems.set(false); canCancelModelImport.set(false); m_modelCurrentJob.clear(); m_modelSelectedJob.clear();
    nearbyTargets.set({}); deviceSignedIn.set(false); m_pairingQr.clear(); pairingHasQr.set(false); pairingImage.set({});
    if (hadContainer && onContainerChanged) onContainerChanged("");
    m_directoryReady=false; closeCreateFolder();
    clearRows(); updateControls(); canReconnect.set(true); status.set("Society backend disconnected");
}
void NativeFilesViewModel::backendError(std::string message) {
    disconnected();
    if (message.empty()) message="Society backend error";
    status.set(message);recordError({},message);
}
void NativeFilesViewModel::resize(double width, double height) {
    const auto &tokens=lvui::default_style_tokens();
    const auto pad=tokens.number("--lvrs-theme-metrics-space-18").value();
    const auto row=tokens.number("--lvrs-theme-metrics-size-56").value();
    const auto minimum=tokens.number("--lvrs-theme-metrics-size-140").value();
    const auto side=tokens.number("--lvrs-theme-metrics-size-256").value()-2*tokens.number("--lvrs-theme-metrics-space-12").value();
    navigationWidth.set(side);
    tableWidth.set(std::max(minimum,width-side-3*pad)); tableHeight.set(std::max(minimum,height-2*pad-3*row));
}
void NativeFilesViewModel::resizeStorage(double width, double height) {
    const auto footer = lvui::default_style_tokens().number("--lvrs-theme-metrics-space-32").value();
    storageWidth.set(std::max(0.0, width));
    storageHeight.set(std::max(0.0, height));
    navigationWidth.set(std::min(228.0, storageWidth.get()));
    tableWidth.set(std::max(0.0, storageWidth.get() - navigationWidth.get()));
    tableHeight.set(std::max(0.0, storageHeight.get() - footer));
    remoteListWidth.set(std::max(0.0,tableWidth.get()-24));
    remoteListHeight.set(std::max(0.0,tableHeight.get()-120));
    modelListHeight.set(std::max(0.0,tableHeight.get()-3*footer));
}
