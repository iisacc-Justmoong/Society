#include "NativeFilesViewModel.h"
#include <LVUI>
#include <iiNetwork>
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iterator>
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
    return {{"name","Name",0,true,false}, {"modified","Date modified",196,true,false},
            {"kind","Kind",188,true,false}, {"size","Size",120,true,false}};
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
// Retire only replies tied to the previous remote view; pairing and uploads
// remain tracked independently when the displayed device or provider changes.
void retireRemoteViewRequests(std::unordered_map<std::string,std::string> &requests) {
    std::erase_if(requests,[](const auto &request){return request.second=="browse" || request.second=="download";});
}
// The icon identity follows the existing Storage file-kind presentation;
// the actual artwork remains in the shared LVUI icon catalog.
// Raster formats the host decoder accepts for grid previews.
bool previewable(std::string suffix) {
    std::transform(suffix.begin(),suffix.end(),suffix.begin(),[](unsigned char c){return char(std::tolower(c));});
    return suffix=="png" || suffix=="jpg" || suffix=="jpeg" || suffix=="gif" || suffix=="webp" || suffix=="bmp"
        || suffix=="tif" || suffix=="tiff" || suffix=="heic" || suffix=="heif" || suffix=="avif";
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
// The daemon transmits byte counts as decimal strings to avoid JSON precision
// loss. Preserve nonnumeric values supplied by older providers unchanged.
std::string displaySize(const std::string &text) {
    std::uint64_t bytes=0;
    const auto result=std::from_chars(text.data(),text.data()+text.size(),bytes);
    if (text.empty() || result.ec!=std::errc{} || result.ptr!=text.data()+text.size()) return text;
    if (bytes<1024) return std::to_string(bytes)+" B";
    static constexpr const char *units[]={"KB","MB","GB","TB","PB","EB"};
    double value=static_cast<double>(bytes)/1024.0;
    std::size_t unit=0;
    while (value>=1024.0 && unit+1<std::size(units)) { value/=1024.0; ++unit; }
    if (value<10.0) {
        const auto rounded=static_cast<std::uint64_t>(value*10.0+0.5);
        return std::to_string(rounded/10)+"."+std::to_string(rounded%10)+" "+units[unit];
    }
    return std::to_string(static_cast<std::uint64_t>(value+0.5))+" "+units[unit];
}
// Use the former Files labels while keeping unknown extensions truthful.
std::string displayKind(bool directory, std::string suffix, const std::string &name) {
    if (directory) return "Folder";
    if (suffix.empty()) {
        const auto dot=name.find_last_of('.');
        if (dot!=std::string::npos && dot+1<name.size()) suffix=name.substr(dot+1);
    }
    std::transform(suffix.begin(),suffix.end(),suffix.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if (suffix=="pdf") return "PDF document";
    if (suffix=="md") return "Markdown";
    if (suffix=="txt") return "Text document";
    if (suffix=="csv") return "CSV document";
    if (suffix=="png") return "PNG image";
    if (suffix=="jpg" || suffix=="jpeg") return "JPEG image";
    if (suffix=="svg") return "SVG image";
    if (suffix=="webp") return "WebP image";
    if (suffix=="gif") return "GIF image";
    if (suffix=="mov") return "QuickTime movie";
    if (suffix=="mp4") return "MPEG-4 video";
    if (suffix=="docx") return "Word document";
    if (suffix=="fig") return "Figma document";
    if (suffix=="zip") return "ZIP archive";
    if (suffix.empty()) return "File";
    std::transform(suffix.begin(),suffix.end(),suffix.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
    return suffix+" file";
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
    ribbonAction=[this](const std::string &id){return [this,id]{invokeRibbon(id);};};
    historyContextAction=[this](const std::string &id){return [this,id]{selectHistoryContext(id);};};
    fileContextAction=[this](const std::string &id){return [this,id]{selectFileContext(id);};};
    guildAction=[](const std::string &){return []{};};
    organizationAction=[](const std::string &){return []{};};
    rebuildRibbon();
}

std::string NativeFilesViewModel::request(std::string_view op, Value::Object fields) {
    if (!onRequest || m_container.empty()) { status.set("Society backend unavailable"); filesSummary.set(status.get()); return {}; }
    const auto id=m_requestPrefix+std::to_string(++m_sequence);
    fields.emplace("id",Value(id)); fields.emplace("op",Value(op)); fields.emplace("container",Value(m_container));
    if (!onRequest(Value(std::move(fields)))) { status.set("Could not send request to Society"); filesSummary.set(status.get()); return {}; }
    return id;
}

void NativeFilesViewModel::open(std::string value, bool retainSelection) {
    // A query or sort reopens the same directory. Keep its selected locators
    // only until the new, validated page proves that those entries still exist.
    auto restore=retainSelection && value==m_wantedPath ? (m_selectedPaths.empty() ? m_restoreSelection : m_selectedPaths)
                                                        : std::vector<std::string>{};
    if (value!=m_wantedPath) {
        m_search.clear(); searchDraft.set("");
        if (onSearchChanged) onSearchChanged("");
    }
    m_wantedPath=std::move(value); updateOverview(m_wantedPath); path.set(m_wantedPath); m_generation.clear(); m_directoryRevision.clear();
    m_directoryReady=false; closeCreateFolder();
    m_loadedRevision.clear(); m_pageRequest.clear(); m_stateRequest.clear(); m_activateRequest.clear(); m_openingFile.clear(); m_offset=m_windowOffset=m_count=0;
    clearRows(); status.set("Loading files"); filesSummary.set(status.get()); updateControls();
    m_restoreSelection=std::move(restore);
    m_openRequest=request("directoryOpen",{{"path",Value(m_wantedPath)},{"query",Value(m_search)},
                                          {"sort",Value(m_sort)},{"descending",Value(m_descending)}});
    if (m_openRequest.empty()) m_restoreSelection.clear();
}

void NativeFilesViewModel::receive(const Value &message) {
    const auto type=string(message,"type");
    if (type=="state") {
        const auto *state=field(message,"state"); if (!state) return;
        const auto container=string(*state,"selectedContainer");
        canReconnect.set(false);
        updateStorageLayout();
        if (container==m_container) {
            applyModelState(*state);
            if (container.empty()) status.set("No Society drive selected"); return;
        }
        m_container=container; activeContainer.set(container); m_openRequest.clear(); m_pageRequest.clear(); m_stateRequest.clear();
        m_remoteDevice.clear(); m_remotePeer.clear(); m_remoteRootRequest.clear(); remoteActive.set(false); remoteEntries.set({});
        retireRemoteViewRequests(m_remoteRequests);
        setStorageTargets({},{},{});
        closeModelMenu(); modelJobs.set({}); modelJobItems.set({}); hasModelJobs.set(false);
        hasMoreModelItems.set(false); m_modelCurrentJob.clear(); m_modelSelectedJob.clear();
        m_modelRequests.clear();
        if (onContainerChanged) onContainerChanged(m_container);
        if (!m_importJob.empty() && m_importContainer!=container)
            modelImportStatus.set("Model import "+m_importJob+" belongs to another Society drive");
        if (m_container.empty()) { disconnected(); canReconnect.set(false); updateStorageLayout(); status.set("No Society drive selected"); return; }
        open(m_root,false);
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
    if (!id.empty() && id==m_inspectRequest) {
        m_inspectRequest.clear();
        if (id!=m_inspectToken || m_inspectPath!=m_selected || m_inspectGeneration!=m_generation ||
            m_inspectRevision!=m_directoryRevision || boolean(message,"accepted")!=true || !onInspectFile ||
            string(message,"generation")!=m_inspectGeneration || string(message,"revision")!=m_inspectRevision) return;
        const auto *value=field(message,"paths");
        if (!value) return;
        const auto paths=value->get<Value::Array>();
        if (!paths || paths->get().size()!=1) return;
        const auto path=paths->get().front().get<std::string>();
        if (!path || path->get().empty() || path->get().size()>4096 || path->get().find('\0')!=std::string::npos ||
            !std::filesystem::path(path->get()).is_absolute() ||
            std::filesystem::path(path->get()).lexically_normal()!=std::filesystem::path(path->get())) return;
        onInspectFile(id,path->get());
        return;
    }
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
        const auto callback=onThumbnails;
        requestThumbnails();
        callback(std::move(items));
        return;
    }
    if (!id.empty() && id==m_resolveRequest) {
        m_resolveRequest.clear();
        const auto failResolve=[&](const std::string &reason) {
            m_resolveAction.clear(); m_resolveSelection.clear(); m_resolvedPaths.clear(); m_resolveCursor=0;
            if (!reason.empty()) activity.set(reason);
            updateControls();
        };
        if (m_resolveGeneration!=m_generation || m_resolveRevision!=m_directoryRevision || m_resolveSelection!=m_selectedPaths) {
            failResolve({}); return;
        }
        if (boolean(message,"accepted")!=true) {
            const auto error=string(message,"error"); failResolve(error.empty()?"Could not prepare the selection":error); return;
        }
        const auto *value=field(message,"paths");
        if (!value) { failResolve("The selected files changed"); return; }
        const auto paths=value->get<Value::Array>();
        const auto expected=std::min<std::size_t>(64,m_resolveSelection.size()-m_resolveCursor);
        if (string(message,"generation")!=m_resolveGeneration || string(message,"revision")!=m_resolveRevision || !paths
            || paths->get().size()!=expected) { failResolve("The selected files changed"); return; }
        for (const auto &item:paths->get()) {
            const auto path=item.get<std::string>();
            if (!path || path->get().empty() || path->get().size()>4096 || path->get().find('\0')!=std::string::npos
                || !std::filesystem::path(path->get()).is_absolute()
                || std::filesystem::path(path->get()).lexically_normal()!=std::filesystem::path(path->get())) {
                failResolve("The selected file path is invalid"); return;
            }
            m_resolvedPaths.push_back(path->get());
        }
        m_resolveCursor+=expected;
        if (m_resolveCursor<m_resolveSelection.size()) {
            requestResolveBatch();
            if (m_resolveRequest.empty()) failResolve("Could not prepare the selection");
            else updateControls();
            return;
        }
        const auto action=std::exchange(m_resolveAction,{});
        auto resolved=std::exchange(m_resolvedPaths,{});
        m_resolveSelection.clear(); m_resolveCursor=0; updateControls();
        std::optional<std::string> error;
        if (action=="copy" && onCopyFiles) error=onCopyFiles(resolved);
        else if (action=="copy-path" && onCopyPaths) error=onCopyPaths(resolved);
        else if (action=="reveal" && resolved.size()==1 && onRevealFile) error=onRevealFile(resolved.front());
        else if (action=="share" && onShareFiles) error=onShareFiles(resolved);
        else if (action=="send" && !m_sendPeer.empty()) {
            Value::Array files; for (const auto &file:resolved) files.emplace_back(file);
            const auto id=request("storageNetworkUpload",{{"peer",Value(std::exchange(m_sendPeer,{}))},{"files",Value(std::move(files))}});
            if (!id.empty()) m_remoteRequests.emplace(id,"upload");
            activity.set(id.empty()?"Could not send the files":"Sending files to the device");
            return;
        }        else { activity.set("This file action is unavailable"); return; }
        activity.set(error?*error:(action=="copy"?"Files copied":action=="copy-path"?"File paths copied":action=="share"?"Choose where to share the files"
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
        if (id==m_remoteRootRequest) m_remoteRootRequest.clear();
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
        filesSummary.set(status.get()); updateControls(); return;
    }
    if (opened || stateReply) { if (const auto *state=field(message,"directory")) applyState(*state); return; }
    const auto offset=number(message,"offset"), count=number(message,"count");
    const auto *entries=field(message,"entries"); if (!entries) return;
    auto array=entries->get<Value::Array>();
    if (string(message,"generation")!=m_generation || string(message,"revision")!=m_directoryRevision
        || !offset || *offset!=m_offset || !count || *count!=m_count || m_offset>m_count || !array
        || m_windowOffset>m_count || m_offset<m_windowOffset || array->get().size()>64 ||
        array->get().size()>m_count-m_offset) return;
    const auto end=m_windowOffset+std::min<std::size_t>(lvui::table_maximum_rows,m_count-m_windowOffset);
    const auto expected=std::min<std::size_t>(64,end-m_offset);
    if (array->get().size()!=expected) { status.set("The Society backend returned an incomplete directory page"); return; }
    std::vector<lvui::TableRow> rows; std::vector<Entry> parsed; std::vector<NativeFileGridRow> grid;
    for (const auto &entry : array->get()) {
        auto name=string(entry,"name"), locator=string(entry,"path"), size=string(entry,"size");
        auto directory=boolean(entry,"directory"); const auto prefix=m_wantedPath+"/";
        if (!directory || name.empty() || name.size()>4096 || locator!=prefix+name || name.find('/')!=std::string::npos) {
            status.set("The Society backend returned an invalid directory entry"); return;
        }
        const auto suffix=string(entry,"suffix");
        auto imageSuffix=suffix;
        if (imageSuffix.empty()) {
            const auto dot=name.find_last_of('.');
            if (dot!=std::string::npos) imageSuffix=name.substr(dot+1);
        }
        const bool hasPreview=!*directory && previewable(imageSuffix);
        if (generationOverview.get() && !hasPreview) continue;
        const auto kind=*directory ? "Folder" : (suffix.empty() ? "File" : suffix);
        const auto visibleKind=displayKind(*directory,suffix,name);
        const auto visibleSize=*directory ? std::string{} : displaySize(size);
        const auto modified=formatFileDate(string(entry,"modified"));
        rows.push_back({.key=locator, .cells={{name,fileIcon(*directory,suffix,name),true,false},{modified,"text",true,false},
            {visibleKind,"text",true,false},{visibleSize,"text",true,false}}});
        grid.push_back({id+"-"+std::to_string(grid.size()),locator,name,visibleKind,visibleSize,
                        fileIcon(*directory,suffix,name)});
        parsed.push_back({std::move(locator),*directory,name,kind,*directory ? std::string{} : size,
                          modified,hasPreview,boolean(entry,"resident")});
    }
    m_pendingRows.insert(m_pendingRows.end(),std::make_move_iterator(rows.begin()),std::make_move_iterator(rows.end()));
    m_pendingEntries.insert(m_pendingEntries.end(),std::make_move_iterator(parsed.begin()),std::make_move_iterator(parsed.end()));
    m_pendingGrid.insert(m_pendingGrid.end(),std::make_move_iterator(grid.begin()),std::make_move_iterator(grid.end()));
    if (m_offset+expected<end) { m_offset+=expected; requestPage(); return; }
    m_offset=m_windowOffset;
    auto old=source->snapshot(); if (!old) { status.set("Could not read the table state"); return; }
    auto replaced=source->replace(columns(),std::move(m_pendingRows),(*old)->revision);
    m_pendingRows.clear();
    if (!replaced) { m_pendingEntries.clear(); m_pendingGrid.clear(); status.set(replaced.error().message); return; }
    auto pending=std::exchange(m_restoreSelection,{});
    const std::unordered_set<std::string> pendingPaths(pending.begin(),pending.end());
    std::vector<std::string> restored;
    for (const auto &entry:m_pendingEntries)
        if (pendingPaths.contains(entry.path)) restored.push_back(entry.path);
    m_entries=std::move(m_pendingEntries); m_selected.clear(); m_selectedPaths.clear(); gridRows.set(std::move(m_pendingGrid));
    m_pendingEntries.clear(); m_pendingGrid.clear();
    m_inspectRequest.clear(); m_inspectToken.clear(); m_inspectPath.clear();
    inspectorCreated.set("—"); inspectorContents.set(""); inspectorExtraRows.set({});
    inspectorPreview.set({}); inspectorHasPreview.set(false);
    m_loadedRevision=m_directoryRevision; status.set(m_count ? std::to_string(m_count)+" items" : "No items"); updateControls();
    if (const auto table=controller.get()) {
        (void)table->clear_selection();
        if (!restored.empty() && restored.size()==m_entries.size()) (void)table->select_all();
        else for (const auto &selected:restored) (void)table->select({selected,"name"},false,true);
    }
    // Publish the new page only after restoring its table selection, so the
    // mounted table paints and activates the same row as the view model.
    revision.set(static_cast<std::int64_t>(*replaced));
    if (onRestoreGridSelection) {
        std::vector<std::string> keys;
        const std::unordered_set<std::string> selectedPaths(restored.begin(),restored.end());
        for (const auto &row:gridRows.get())
            if (selectedPaths.contains(row.path)) keys.push_back(row.id);
        onRestoreGridSelection(keys);
    }
    setSelection(std::move(restored));
    m_thumbnailRequest.clear(); requestThumbnails();
}

void NativeFilesViewModel::applyState(const Value &state) {
    const auto incomingPath=string(state,"path"), generation=string(state,"generation"), rev=string(state,"revision");
    const auto count=number(state,"count");
    if (incomingPath!=m_wantedPath || generation.empty() || rev.empty() || !count) return;
    if (!m_generation.empty() && generation!=m_generation) return;
    const bool changed=m_generation!=generation || m_directoryRevision!=rev;
    m_generation=generation; m_directoryRevision=rev; m_count=*count;
    if (changed) {
        if (m_restoreSelection.empty()) m_restoreSelection=m_selectedPaths;
        m_loadedRevision.clear(); m_pageRequest.clear(); m_offset=m_windowOffset=0; clearRows();
    }
    m_directoryReady=string(state,"status")=="ready";
    if (!m_directoryReady) { status.set("Loading files"); filesSummary.set(status.get()); updateControls(); return; }
    if (m_loadedRevision==rev) { status.set(m_count ? std::to_string(m_count)+" items" : "No items"); updateInspector(); }
    else if (m_pageRequest.empty()) requestPage();
    updateControls();
}

void NativeFilesViewModel::requestPage() {
    if (m_generation.empty() || m_directoryRevision.empty()) return;
    m_pageRequest=request("directoryPage",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},
                                           {"offset",Value(m_offset)},{"limit",Value(64)}});
}
void NativeFilesViewModel::clearRows() {
    cancelThumbnails();
    previewOpen.set(false);
    historyInfoOpen.set(false); generationPrompt.set(""); hasGenerationDetails.set(false); canCopyPrompt.set(false);
    m_pendingRows.clear(); m_pendingEntries.clear(); m_pendingGrid.clear();
    m_visibleGridKeys.clear(); m_thumbnailAttempted.clear();
    m_entries.clear(); m_selected.clear(); m_selectedPaths.clear(); m_resolveRequest.clear(); m_resolveSelection.clear();
    m_resolvedPaths.clear(); m_resolveCursor=0;
    if (onRestoreGridSelection) onRestoreGridSelection({});
    m_resolveAction.clear(); gridRows.set({}); renameOpen.set(false); closeMove(); closeRemove();
    m_thumbnailRequest.clear(); m_thumbnailRows.clear(); m_thumbnailPaths.clear();
    m_inspectRequest.clear(); m_inspectToken.clear(); m_inspectPath.clear(); inspectorCreated.set("—"); inspectorContents.set("");
    inspectorExtraRows.set({}); inspectorPreview.set({}); inspectorHasPreview.set(false);
    updateInspector();
    if (auto old=source->snapshot()) if (auto replaced=source->replace(columns(),{},(*old)->revision)) revision.set(static_cast<std::int64_t>(*replaced));
    canOpen.set(false);
}
void NativeFilesViewModel::updateControls() {
    canUp.set(!m_generation.empty() && m_wantedPath!=m_root && m_wantedPath.starts_with(m_root+"/"));
    canPrevious.set(!m_generation.empty() && m_windowOffset>0 && m_pageRequest.empty() && m_loadedRevision==m_directoryRevision);
    canNext.set(!m_generation.empty() && m_windowOffset<m_count && m_count-m_windowOffset>lvui::table_maximum_rows &&
                m_pageRequest.empty() && m_loadedRevision==m_directoryRevision);
    if (m_storageSized) updateStorageLayout();
    const bool selected=!m_selectedPaths.empty(), single=m_selectedPaths.size()==1;
    const bool boundedSelection=selected && m_selectedPaths.size()<=64;
    canOpen.set(single && m_activateRequest.empty());
    const bool deleted=m_wantedPath=="Deleted" || m_wantedPath.starts_with("Deleted/");
    canRename.set(single); canTrash.set(boundedSelection && !deleted); canRestore.set(boundedSelection && deleted);
    canDuplicate.set(boundedSelection && !deleted); canMove.set(boundedSelection && !deleted); canRemove.set(boundedSelection && deleted);
    canCreateFolder.set(m_directoryReady && !m_generation.empty() && !deleted);
    canImportModels.set(modelsActive.get() && !m_container.empty() && !m_choosingModels && m_importRequest.empty() && !m_modelBusy);
    canImportFiles.set(filesActive.get() && m_directoryReady && !m_container.empty() && !m_generation.empty()
                       && !m_choosingFiles && m_operationRequests.size()+m_jobs.size()<128);
    canCopyFiles.set(selected && !deleted && m_directoryReady && m_resolveRequest.empty() && bool(onCopyFiles));
    canRevealFile.set(single && m_directoryReady && m_resolveRequest.empty() && bool(onRevealFile));
    auto openAction=inspectorOpenAction.get(); openAction.enabled=canOpen.get(); inspectorOpenAction.set(openAction);
    auto revealAction=inspectorRevealAction.get(); revealAction.enabled=canRevealFile.get(); inspectorRevealAction.set(revealAction);
    canShareFiles.set(selected && !deleted && m_directoryReady && m_resolveRequest.empty() && bool(onShareFiles));
    canPasteFiles.set(canImportFiles.get() && !deleted && bool(onReadFiles));
    const auto &devices=deviceTargets.get();
    canSendToDevice.set(boundedSelection && !deleted && m_directoryReady && m_resolveRequest.empty()
                        && std::any_of(devices.begin(),devices.end(),[](const auto &device){return !device.peer.empty();}));
    if (!canSendToDevice.get() && m_resolveAction!="send") sendOpen.set(false);
    canSelectAll.set(!gridActive.get() && filesActive.get() && m_directoryReady && !m_entries.empty() &&
                     m_selectedPaths.size()<m_entries.size());
    rebuildRibbon();
}
void NativeFilesViewModel::selectRibbonTab(int index) {
    if (index<0 || index>5) return;
    ribbonTabIndex.set(index); ribbonSearchActive.set(index==5); rebuildRibbon();
}
void NativeFilesViewModel::resetRibbonSearch() {
    if (!searchDraft.get().empty()) fileSearchEdited("");
}
void NativeFilesViewModel::rebuildRibbon() {
    using G=NativeStorageRibbonGroup;
    const bool active=filesActive.get() && !remoteActive.get();
    const bool selected=!m_selectedPaths.empty();
    const bool rows=active && m_directoryReady && !m_entries.empty();
    const auto entry=std::find_if(m_entries.begin(),m_entries.end(),[&](const auto &row){return row.path==m_selected;});
    const bool preview=entry!=m_entries.end() && !entry->directory && entry->resident.value_or(false);
    const bool gridSelection=gridActive.get() && bool(onRestoreGridSelection);
    // TableController has no bulk replacement API; bound the number of
    // individual toggles until its selection interface can replace a row set.
    const bool invert=rows && (gridSelection || (!gridActive.get() && m_entries.size()<=256));
    std::vector<G> groups;
    switch (ribbonTabIndex.get()) {
    case 0: groups={
        {"clipboard","Clipboard",{{"paste","Paste","generalpaste",active && canPasteFiles.get()},{"cut","Cut","generalcut",false},{"copy","Copy","generalcopy",active && canCopyFiles.get()},{"copy-path","Copy path","generalcopy",active && selected && m_directoryReady && m_resolveRequest.empty() && bool(onCopyPaths)}}},
        {"organize","Organize",{{"move","Move to","move",active && canMove.get()},{"copy-to","Copy to","copyOfFolder",false},{"rename","Rename","rename-asset",active && canRename.get()},{"delete","Delete","generaldelete",active && canTrash.get()}}},
        {"new","New",{{"new-folder","New folder","nodesnewFolder",active && canCreateFolder.get()},{"import","Import","import-document",active && canImportFiles.get() && bool(onChooseFiles)},{"duplicate","Duplicate","save-copy",active && canDuplicate.get()}}},
        {"open","Open",{{"open","Open","open-document",active && canOpen.get()},{"open-with","Open with","panel-file-open",false},{"properties","Properties","document-properties",false}}},
        {"select","Select",{{"select-all","Select all","selectAll",rows && m_selectedPaths.size()<m_entries.size() && (!gridActive.get() || gridSelection)},{"clear","Clear","generalclose",active && selected},{"invert","Invert","direct-select",invert}}}
    }; break;
    case 1: groups={
        {"share","Share",{{"share","Share","cwmShare",active && canShareFiles.get()},{"copy-link","Copy link","generalcopy",false},{"send-copy","Send copy","linked-document",active && canSendToDevice.get()},{"recipients","Recipients","cwmAccess",false}}},
        {"access","Access",{{"manage-access","Manage access","lock",false},{"add-people","Add people","cwmAccess",false},{"permissions","Permissions","cwmPermissionsGranted",false},{"revoke","Revoke access","generalclose",false}}},
        {"publish","Publication",{{"publish","Publish post","generalupload",false},{"view-posts","View posts","generalopen",false},{"license","License","panel-license-version",false}}},
        {"release","Release",{{"release","Create release","package-file",false},{"export-package","Export package","package-file",false},{"export-files","Export files","generalexport",false}}},
        {"review","Review",{{"resource-id","Resource ID","panel-metadata",false},{"activity","Activity","document-history",false},{"details","Details","document-properties",false}}}
    }; break;
    case 2: groups={
        {"layout","Layout",{{"details-layout","Details","panel-eye-detail",active},{"list","List","list",active},{"grid","Grid","grid",active},{"compact","Compact","list",false}}},
        {"arrange","Arrange",{{"sort","Sort by","sort-assets",active},{"group","Group by","group",false},{"filter","Filter","filter-assets",false},{"refresh","Refresh","generalrefresh",active && !m_generation.empty()}}},
        {"panels","Panels",{{"preview","Preview","asset-preview",active && preview},{"inspector","Inspector","webInspector",false},{"agent","Agent","codeAssistantGlobal",false}}},
        {"display","Display",{{"extensions","Extensions","document-properties",false},{"locations","Locations","asset-location",false},{"status","Status","cwmVerified",false}}},
        {"navigate","Navigate",{{"back","Back","generalchevronLeft",false},{"forward","Forward","generalchevronRight",false},{"up","Up","generalchevronUp",active && canUp.get()}}}
    }; break;
    case 3: groups={
        {"resource","Resource",{{"properties","Properties","document-properties",false},{"metadata","Metadata","panel-metadata",false},{"copy-id","Copy ID","generalcopy",false},{"open-with","Open with","generalopen",false}}},
        {"revision","Revision",{{"history","View history","document-history",false},{"compare","Compare","document-history",false},{"commit","Commit revision","generalsave",false},{"restore","Restore revision","generalundo",false}}},
        {"copies","Copies",{{"locations","View locations","asset-location",false},{"replicate","Replicate","cloud-save",false},{"offline","Keep offline","cloud-save",false}}},
        {"integrity","Integrity",{{"verify","Verify","cwmVerified",false},{"reindex","Reindex","generalrefresh",false},{"rebuild-preview","Rebuild preview","asset-preview",false}}},
        {"workflow","Workflow",{{"release","Create release","package-file",false},{"project","Add to project","projectProperties",false},{"activity","Activity","document-history",false}}}
    }; break;
    case 4: groups={
        {"create","Create",{{"new-folder","New folder","nodesnewFolder",active && canCreateFolder.get()},{"new-project","New project","projectModels",false},{"new-canvas","New canvas","generaladd",false}}},
        {"add-import","Import",{{"add-import-files","Import files…","import-document",active && canImportFiles.get() && bool(onChooseFiles)},{"add-import-folder","Import folder…","nodesfolder",false},{"add-import-models","Import models…","projectModels",false},{"paste","Paste","generalpaste",active && canPasteFiles.get()}}},
        {"reference","Reference",{{"link-resource","Link resource…","linked-document",false},{"link-external","Link external file…","asset-location",false},{"link-url","Link URL…","linked-document",false}}},
        {"project","Project",{{"project-add-selection","Add selection…","projectModels",false},{"project-add-resource","Add resource…","linked-document",false},{"project-create-relation","Create relation…","panel-metadata",false}}}
    }; break;
    case 5: groups={
        {"search-media","Media",{{"search-images","Images","fileTypesimage",false},{"search-media","Audio & video","audio-track",false}}},
        {"search-type","Type",{{"search-all","All files","filter-assets",false},{"search-documents","Documents","fileTypestext",false},{"search-other","Other","fileTypesunknown",false}}}
    }; break;
    default: break;
    }
    for (std::size_t index=0;index<groups.size();++index) groups[index].divider=index>0 || ribbonSearchActive.get();
    ribbonGroups.set(std::move(groups));
}
void NativeFilesViewModel::invokeRibbon(const std::string &id) {
    const auto &groups=ribbonGroups.get();
    if (!fileControlsVisible.get() || !std::any_of(groups.begin(),groups.end(),[&](const auto &group){
        return std::any_of(group.actions.begin(),group.actions.end(),[&](const auto &action){return action.id==id && action.enabled;});
    })) return;
    if (id=="paste") pasteFiles(); else if (id=="copy") copySelected(); else if (id=="copy-path") resolveSelection("copy-path");
    else if (id=="move") showMove(); else if (id=="rename") showRename(); else if (id=="delete") trashSelected();
    else if (id=="new-folder") showCreateFolder(); else if (id=="import" || id=="add-import-files") chooseFiles();
    else if (id=="duplicate") duplicateSelected(); else if (id=="open") openSelected();
    else if (id=="select-all") ribbonSelectAll(); else if (id=="clear") ribbonClearSelection(); else if (id=="invert") ribbonInvertSelection();
    else if (id=="share") shareSelected(); else if (id=="send-copy") showSendToDevice();
    else if (id=="details-layout" || id=="list") showList(); else if (id=="grid") showGrid();
    else if (id=="sort") onSortMenu(); else if (id=="refresh") refresh(); else if (id=="up") up();
    else if (id=="preview") previewOpen.set(!previewOpen.get());
}
void NativeFilesViewModel::ribbonSelectAll() {
    if (!gridActive.get() && !generationOverview.get()) { selectAll(); return; }
    if (!onRestoreGridSelection) return;
    std::vector<std::string> keys; keys.reserve(gridRows.get().size());
    for (const auto &row:gridRows.get()) keys.push_back(row.id);
    onRestoreGridSelection(keys); gridSelected(keys);
}
void NativeFilesViewModel::ribbonClearSelection() {
    if (const auto table=controller.get()) (void)table->clear_selection();
    if (onRestoreGridSelection) onRestoreGridSelection({});
    setSelection({});
}
void NativeFilesViewModel::ribbonInvertSelection() {
    const std::unordered_set<std::string> selected(m_selectedPaths.begin(),m_selectedPaths.end());
    if (gridActive.get()) {
        if (!onRestoreGridSelection) return;
        std::vector<std::string> keys;
        for (const auto &row:gridRows.get()) if (!selected.contains(row.path)) keys.push_back(row.id);
        onRestoreGridSelection(keys); gridSelected(keys); return;
    }
    const auto table=controller.get(); if (!table) return;
    (void)table->clear_selection();
    for (const auto &entry:m_entries) if (!selected.contains(entry.path)) (void)table->select({entry.path,"name"},false,true);
    if (const auto selection=table->selection(); selection && *selection) this->selected(**selection);
    else setSelection({});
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
        const std::unordered_set<std::string> selectedKeys(rows.begin(),rows.end());
        for (const auto &entry:m_entries)
            if (selectedKeys.contains(entry.path)) paths.push_back(entry.path);
    }
    setSelection(std::move(paths));
}
void NativeFilesViewModel::setSelection(std::vector<std::string> paths) {
    const bool changed=paths!=m_selectedPaths;
    if (changed) {
        previewOpen.set(false);
        historyInfoOpen.set(false); generationPrompt.set(""); hasGenerationDetails.set(false); canCopyPrompt.set(false);
        closeMove(); closeRemove(); renameOpen.set(false);
        m_resolveRequest.clear(); m_resolveAction.clear(); m_resolveSelection.clear(); m_resolvedPaths.clear(); m_resolveCursor=0;
        m_inspectRequest.clear(); m_inspectToken.clear(); m_inspectPath.clear(); inspectorCreated.set("—"); inspectorContents.set("");
        inspectorExtraRows.set({}); inspectorPreview.set({}); inspectorHasPreview.set(false);
    }
    m_selectedPaths=std::move(paths);
    m_selected=m_selectedPaths.size()==1 ? m_selectedPaths.front() : std::string{};
    const auto slash=m_selected.find_last_of('/'); renameDraft.set(slash==std::string::npos?m_selected:m_selected.substr(slash+1));
    updateControls(); updateInspector();
    if (changed) requestInspectorDetails();
}
void NativeFilesViewModel::updateInspector() {
    inspectorVisible.set(!m_selectedPaths.empty());
    inspectorSingle.set(m_selectedPaths.size()==1);
    if (m_directoryReady && m_loadedRevision==m_directoryRevision) {
        auto summary=std::to_string(m_count)+" items";
        if (m_entries.size()==m_count) {
            const auto folders=std::count_if(m_entries.begin(),m_entries.end(),[](const auto &entry){return entry.directory;});
            summary+=" · "+std::to_string(folders)+" folders · "+std::to_string(m_entries.size()-folders)+" files";
        } else summary+=" · "+std::to_string(m_entries.size())+" on this page";
        summary+=" · "+std::to_string(m_selectedPaths.size())+" selected";
        if (m_selectedPaths.size()>64) summary+=" · Select up to 64 for file changes";
        filesSummary.set(std::move(summary));
    } else filesSummary.set(status.get());
    if (m_selectedPaths.size()!=1) {
        inspectorTitle.set(m_selectedPaths.empty() ? std::string{} : std::to_string(m_selectedPaths.size())+" items selected");
        inspectorKind.set(""); inspectorSize.set(""); inspectorModified.set(""); inspectorPath.set("");
        inspectorDisplaySize.set(""); inspectorDisplayKind.set(""); inspectorLocation.set(""); inspectorLocality.set(""); inspectorAvailability.set("");
        return;
    }
    const auto entry=std::find_if(m_entries.begin(),m_entries.end(),[&](const auto &e){return e.path==m_selected;});
    if (entry==m_entries.end()) { inspectorVisible.set(false); inspectorSingle.set(false); return; }
    inspectorTitle.set(entry->name); inspectorKind.set(entry->kind); inspectorSize.set(entry->size);
    inspectorModified.set(entry->modified); inspectorPath.set(entry->path);
    inspectorIcon.set(fileIcon(entry->directory,"",entry->name));
    inspectorDisplayKind.set(displayKind(entry->directory,entry->kind=="File" ? std::string{} : entry->kind,entry->name));
    if (inspectorContents.get().empty()) inspectorContents.set(inspectorDisplayKind.get());
    inspectorDisplaySize.set(entry->directory ? "—" : displaySize(entry->size));
    inspectorLocation.set(filesLocation.get());
    inspectorLocality.set(entry->resident ? (*entry->resident ? "Local" : "Remote") : "Unknown");
    inspectorAvailability.set(entry->resident ? (*entry->resident ? "Available locally" : entry->directory ? "Open folder" : "Download on open") : "Availability unknown");
}
void NativeFilesViewModel::requestInspectorDetails() {
    if (!onInspectFile || (!filesActive.get() && !generationOverview.get()) || remoteActive.get() || !m_directoryReady || m_selected.empty() || m_generation.empty() || m_directoryRevision.empty()) return;
    const auto entry=std::find_if(m_entries.begin(),m_entries.end(),[&](const auto &row){return row.path==m_selected;});
    if (entry==m_entries.end() || entry->directory || !entry->resident.value_or(false)) return;
    m_inspectPath=m_selected; m_inspectGeneration=m_generation; m_inspectRevision=m_directoryRevision;
    m_inspectRequest=request("directoryResolve",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},
                                                {"paths",Value(Value::Array{Value(m_selected)})}});
    m_inspectToken=m_inspectRequest;
}
void NativeFilesViewModel::setInspectorDetails(const std::string &token, const std::string &created, const std::string &contents,
                                               std::vector<NativeFileInformationRow> rows,
                                               std::shared_ptr<const ii::gui::RasterImage> preview) {
    if (token.empty() || token!=m_inspectToken || m_inspectPath!=m_selected ||
        m_inspectGeneration!=m_generation || m_inspectRevision!=m_directoryRevision) return;
    inspectorCreated.set(created.empty()?"—":created);
    if (!contents.empty()) inspectorContents.set(contents);
    if (generationOverview.get()) {
        bool details=false; std::string prompt;
        for (const auto &row:rows) {
            auto name=row.label;
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            if (row.value.empty()) continue;
            if (name=="prompt" || name=="generation prompt" || name=="positive prompt") prompt=row.value;
            if (name=="prompt" || name=="generation prompt" || name=="positive prompt" || name=="negative prompt" ||
                name=="seed" || name=="model" || name=="steps" || name=="cfg") details=true;
        }
        generationPrompt.set(std::move(prompt)); hasGenerationDetails.set(details);
        canCopyPrompt.set(!generationPrompt.get().empty() && bool(onCopyText));
    }
    inspectorExtraRows.set(std::move(rows)); inspectorHasPreview.set(bool(preview)); inspectorPreview.set(std::move(preview));
}
void NativeFilesViewModel::inspectorAction(const std::string &action, const lvui::ListFooterSlot &) {
    if (action=="primary") openSelected();
    else if (action=="secondary") revealSelected();
}
void NativeFilesViewModel::requestThumbnails() {
    if ((!gridActive.get() && !generationOverview.get()) || !onThumbnails || !m_thumbnailRequest.empty() || m_generation.empty()
        || m_loadedRevision!=m_directoryRevision) return;
    std::vector<std::string> rows, paths;
    const auto &grid=gridRows.get();
    const std::unordered_set<std::string> visible(m_visibleGridKeys.begin(),m_visibleGridKeys.end());
    for (std::size_t index=0;index<grid.size() && index<m_entries.size() && rows.size()<64;++index)
        if (!grid[index].hasThumbnail && m_entries[index].previewable && !m_thumbnailAttempted.contains(grid[index].id) &&
            (visible.empty() || visible.contains(grid[index].id))) {
            rows.push_back(grid[index].id); paths.push_back(m_entries[index].path);
        }
    if (rows.empty()) return;
    Value::Array values; for (const auto &path:paths) values.emplace_back(path);
    m_thumbnailRequest=request("directoryResolve",{{"generation",Value(m_generation)},{"revision",Value(m_directoryRevision)},
                                                   {"paths",Value(std::move(values))}});
    if (m_thumbnailRequest.empty()) return;
    m_thumbnailAttempted.insert(rows.begin(),rows.end());
    m_thumbnailRows=std::move(rows); m_thumbnailPaths=std::move(paths);
    m_thumbnailGeneration=m_generation; m_thumbnailRevision=m_directoryRevision;
}
void NativeFilesViewModel::cancelThumbnails() {
    if (onCancelThumbnails) onCancelThumbnails();
    m_thumbnailRequest.clear(); m_thumbnailRows.clear(); m_thumbnailPaths.clear();
    m_thumbnailGeneration.clear(); m_thumbnailRevision.clear(); m_thumbnailAttempted.clear();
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
    cancelThumbnails();
    if (const auto table=controller.get()) {
        (void)table->clear_selection();
        if (!m_selectedPaths.empty() && m_selectedPaths.size()==m_entries.size()) (void)table->select_all();
        else for (const auto &selected:m_selectedPaths) (void)table->select({selected,"name"},false,true);
    }
    m_visibleGridKeys.clear(); m_thumbnailAttempted.clear(); gridActive.set(false); updateControls();
}
void NativeFilesViewModel::showGrid() {
    if (gridActive.get()) return;
    std::vector<std::string> keys;
    const std::unordered_set<std::string> selectedPaths(m_selectedPaths.begin(),m_selectedPaths.end());
    for (const auto &row:gridRows.get())
        if (selectedPaths.contains(row.path)) keys.push_back(row.id);
    if (onRestoreGridSelection) onRestoreGridSelection(keys);
    gridActive.set(true); updateControls(); requestThumbnails();
}
void NativeFilesViewModel::gridSelected(const std::vector<std::string> &keys) {
    if (!gridActive.get() && !generationOverview.get()) return;
    std::vector<std::string> paths;
    const std::unordered_set<std::string> selectedKeys(keys.begin(),keys.end());
    for (const auto &row:gridRows.get())
        if (selectedKeys.contains(row.id)) paths.push_back(row.path);
    setSelection(std::move(paths));
}
void NativeFilesViewModel::gridActivated(const std::string &key) {
    if (!gridActive.get() && !generationOverview.get()) return;
    const auto &rows=gridRows.get();
    const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto &item){return item.id==key;});
    if (row==rows.end() || !canOpen.get() || m_selected!=row->path) return;
    openSelected();
}
void NativeFilesViewModel::gridVisibleChanged(const std::vector<std::string> &keys) {
    if (m_visibleGridKeys==keys) return;
    // Let a pending daemon resolution finish so it can schedule the new
    // viewport; the host filters its now-offscreen rows before decoding.
    if (onCancelThumbnails) onCancelThumbnails();
    m_thumbnailAttempted.clear(); m_visibleGridKeys=keys; requestThumbnails();
}
bool NativeFilesViewModel::thumbnailVisible(const std::string &key) const {
    if (key.empty() || (!gridActive.get() && !generationOverview.get())) return false;
    if (!m_visibleGridKeys.empty() && std::find(m_visibleGridKeys.begin(),m_visibleGridKeys.end(),key)==m_visibleGridKeys.end()) return false;
    const auto &rows=gridRows.get();
    return std::any_of(rows.begin(),rows.end(),[&](const auto &row){return row.id==key;});
}
void NativeFilesViewModel::setHistoryThumbnailSize(double value) {
    if (!std::isfinite(value)) return;
    historyThumbnailSize.set(std::clamp(value,56.0,400.0));
    if (generationOverview.get()) updateStorageLayout();
}
void NativeFilesViewModel::selectFileContext(const std::string &key) {
    if (!gridActive.get() || generationOverview.get() || !filesActive.get() || remoteActive.get() ||
        !m_directoryReady || m_loadedRevision!=m_directoryRevision) return;
    const auto &rows=gridRows.get();
    const auto found=std::find_if(rows.begin(),rows.end(),[&](const auto &row){return row.id==key;});
    if (found==rows.end() || std::find(m_selectedPaths.begin(),m_selectedPaths.end(),found->path)!=m_selectedPaths.end()) return;
    const auto selectedPath=found->path;
    if (onRestoreGridSelection) onRestoreGridSelection({key});
    setSelection({selectedPath});
}
void NativeFilesViewModel::selectHistoryContext(const std::string &key) {
    if (!generationOverview.get()) return;
    const auto &rows=gridRows.get();
    const auto found=std::find_if(rows.begin(),rows.end(),[&](const auto &row){return row.id==key;});
    if (found==rows.end()) return;
    const auto selectedPath=found->path;
    if (onRestoreGridSelection) onRestoreGridSelection({key});
    setSelection({selectedPath});
}
void NativeFilesViewModel::showHistoryInformation() {
    if (generationOverview.get() && inspectorSingle.get()) historyInfoOpen.set(true);
}
void NativeFilesViewModel::closeHistoryInformation() { historyInfoOpen.set(false); }
void NativeFilesViewModel::copyGenerationPrompt() {
    if (!generationOverview.get() || !canCopyPrompt.get() || !onCopyText) return;
    if (const auto error=onCopyText(generationPrompt.get())) { activity.set(*error); recordError(m_selected,*error); }
    else activity.set("Prompt copied");
}
void NativeFilesViewModel::selectAllHistory() {
    if (generationOverview.get()) ribbonSelectAll();
}
bool NativeFilesViewModel::fileBrowserInput(const ii::gui::WidgetInput &input) {
    if (input.kind!=ii::gui::WidgetInputKind::key_down || input.key!=ii::gui::WidgetKey::space ||
        input.text_input_active || input.native_control_active || input.native_navigation_active ||
        input.alt || input.control || input.meta || input.shift || (!filesActive.get() && !generationOverview.get()) || remoteActive.get()) return false;
    const auto entry=std::find_if(m_entries.begin(),m_entries.end(),[&](const auto &row){return row.path==m_selected;});
    if (entry==m_entries.end() || entry->directory || !entry->resident.value_or(false)) return false;
    previewOpen.set(!previewOpen.get()); return true;
}
void NativeFilesViewModel::closePreview() { previewOpen.set(false); }
void NativeFilesViewModel::openPreviewFile() { closePreview(); openSelected(); }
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
void NativeFilesViewModel::activateTableRow(const std::string &row) {
    if (!gridActive.get() && row==m_selected && canOpen.get()) openSelected();
}
void NativeFilesViewModel::resolveSelection(const std::string &action) {
    if ((action=="copy" && !canCopyFiles.get()) || (action=="reveal" && !canRevealFile.get())
        || (action=="copy-path" && (m_selectedPaths.empty() || !m_directoryReady || !m_resolveRequest.empty() || !onCopyPaths))
        || (action=="share" && !canShareFiles.get()) || (action=="send" && !canSendToDevice.get())) return;
    m_resolveSelection=m_selectedPaths; m_resolveGeneration=m_generation; m_resolveRevision=m_directoryRevision; m_resolveAction=action;
    m_resolvedPaths.clear(); m_resolveCursor=0; requestResolveBatch();
    if (m_resolveRequest.empty()) { m_resolveSelection.clear(); m_resolveAction.clear(); m_resolvedPaths.clear(); }
    else activity.set("Preparing the selected files");
    updateControls();
}
void NativeFilesViewModel::requestResolveBatch() {
    Value::Array paths;
    const auto end=m_resolveCursor+std::min<std::size_t>(64,m_resolveSelection.size()-m_resolveCursor);
    for (auto index=m_resolveCursor;index<end;++index) paths.emplace_back(m_resolveSelection[index]);
    m_resolveRequest=request("directoryResolve",{{"generation",Value(m_resolveGeneration)},{"revision",Value(m_resolveRevision)},
                                                {"paths",Value(std::move(paths))}});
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
void NativeFilesViewModel::previous() { if (canPrevious.get()) { m_restoreSelection.clear(); m_windowOffset-=std::min<std::size_t>(m_windowOffset,lvui::table_maximum_rows); m_offset=m_windowOffset; m_loadedRevision.clear(); clearRows(); requestPage(); updateControls(); } }
void NativeFilesViewModel::next() { if (canNext.get()) { m_restoreSelection.clear(); m_windowOffset+=lvui::table_maximum_rows; m_offset=m_windowOffset; m_loadedRevision.clear(); clearRows(); requestPage(); updateControls(); } }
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
    canReconnect.set(false); updateStorageLayout(); status.set("Connecting to Society"); onReconnect();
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
void NativeFilesViewModel::fileSearchEdited(const std::string &value) {
    searchEdited(value);
    if (onSearchChanged) onSearchChanged(value);
    search();
}
void NativeFilesViewModel::search() {
    if (searchDraft.get().size()>1024) { status.set("Search text is too long"); filesSummary.set(status.get()); return; }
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
    remoteActive.set(false); m_remoteDevice.clear(); m_remotePeer.clear(); m_remoteRootRequest.clear(); remoteEntries.set({});
    retireRemoteViewRequests(m_remoteRequests);
    auto devices=deviceTargets.get(); for (auto &device:devices) device.selected=false; deviceTargets.set(std::move(devices));
    m_root=std::move(root); filesActive.set(m_root=="Files"); modelsActive.set(m_root=="Models"); deletedActive.set(m_root=="Deleted");
    if (m_container.empty()) {
        if (m_wantedPath!=m_root) {
            m_search.clear(); searchDraft.set("");
            if (onSearchChanged) onSearchChanged("");
        }
        m_restoreSelection.clear(); m_wantedPath=m_root; updateOverview(m_wantedPath); path.set(m_root); clearRows(); updateControls(); return;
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
    generationOverview.set(value=="Generation History" && m_root=="Generation History");
    auto location=std::string("Society");
    for (const auto character:value) location+=character=='/' ? " / " : std::string(1,character);
    if (!value.empty()) location.insert(7," / ");
    filesLocation.set(std::move(location));
    ribbonSearchScope.set("Current view: "+value);
    updateStorageLayout();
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
    // A late reply to the previously displayed device must not update the
    // newly selected view, even when both requests use the same transport.
    retireRemoteViewRequests(m_remoteRequests);
    m_remoteDevice=id; m_remotePeer=found->peer; m_remoteCursor.clear(); m_remoteRootRequest.clear(); m_remoteOffset=m_remoteCount=0;
    remoteTitle.set(found->name); remotePath.set(""); remoteEntries.set({}); remoteCanUp.set(false); remoteCanMore.set(false); remoteCanPrevious.set(false);
    remoteActive.set(true); updateOverview("");
    auto sections=storageSections.get(); for (auto &section:sections) section.selected=false; storageSections.set(std::move(sections));
    for (auto &target:targets) target.selected=target.id==id; deviceTargets.set(std::move(targets));
    m_remoteNeedsBrowse=!m_remotePeer.empty();
    if (m_remoteNeedsBrowse && !m_remoteBusy) {
        const auto requestId=request("storageNetworkBrowse",{{"peer",Value(m_remotePeer)},{"path",Value("")},{"cursor",Value("")}});
        if (!requestId.empty()) {m_remoteRequests.emplace(requestId,"browse");m_remoteRootRequest=requestId;m_remoteNeedsBrowse=false;}
        remoteStatus.set("Connecting to device");
    } else remoteStatus.set(m_remotePeer.empty()?"Keep Society open on both devices to connect automatically":"Waiting for device connection");
}
void NativeFilesViewModel::applyNetwork(const Value &network) {
    if (string(network,"container")!=m_container) {
        setStorageTargets({},{},{}); remoteEntries.set({}); nearbyTargets.set({}); deviceSignedIn.set(false);
        // A replacement provider can rediscover the same peer ID. Retire the
        // previous request and paging state so its Files listing cannot be
        // mistaken for the new provider's logical container root.
        m_remoteBusy=false; m_remoteNeedsBrowse=false; m_remotePeer.clear(); m_remoteCursor.clear(); m_remoteRootRequest.clear();
        m_remoteOffset=m_remoteCount=0; remotePath.set("");
        remoteCanUp.set(false); remoteCanMore.set(false); remoteCanPrevious.set(false);
        retireRemoteViewRequests(m_remoteRequests);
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
    if (peer!=m_remotePeer) {
        m_remotePeer=peer; m_remoteNeedsBrowse=!peer.empty(); m_remoteCursor.clear(); m_remoteRootRequest.clear(); m_remoteOffset=m_remoteCount=0;
        remoteEntries.set({}); remotePath.set(""); remoteCanUp.set(false); remoteCanMore.set(false); remoteCanPrevious.set(false);
        retireRemoteViewRequests(m_remoteRequests);
    }
    if (peer.empty()) {remoteStatus.set("Keep Society open on both devices to connect automatically");remoteCanUp.set(false);remoteCanMore.set(false);remoteCanPrevious.set(false);return;}
    const bool busy=m_remoteBusy;
    // Snapshots sent before the root request may still be queued on the local
    // channel. Its acknowledgement follows those snapshots on that channel.
    if (!m_remoteRootRequest.empty()) {remoteStatus.set("Connecting to device");return;}
    if (m_remoteNeedsBrowse && !busy) {
        const auto requestId=request("storageNetworkBrowse",{{"peer",Value(peer)},{"path",Value("")},{"cursor",Value("")}});
        if (!requestId.empty()) {m_remoteRequests.emplace(requestId,"browse");m_remoteRootRequest=requestId;m_remoteNeedsBrowse=false;}
        // This snapshot predates the request just submitted. Wait for the
        // provider's next snapshot instead of rendering those stale entries.
        remoteStatus.set("Connecting to device"); return;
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
    if (m_storageSized) updateStorageLayout();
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
    m_restoreSelection.clear();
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
    m_remoteRequests.clear(); m_remoteDevice.clear(); m_remotePeer.clear(); m_remoteRootRequest.clear(); remoteActive.set(false); remoteEntries.set({}); setStorageTargets({},{},{});
    updateStorageLayout();
    m_remoteBusy=false; m_remoteNeedsBrowse=false;
    m_modelRequests.clear(); closeModelMenu(); modelJobs.set({}); modelJobItems.set({}); hasModelJobs.set(false);
    hasMoreModelItems.set(false); canCancelModelImport.set(false); m_modelCurrentJob.clear(); m_modelSelectedJob.clear();
    nearbyTargets.set({}); deviceSignedIn.set(false); m_pairingQr.clear(); pairingHasQr.set(false); pairingImage.set({});
    if (hadContainer && onContainerChanged) onContainerChanged("");
    m_directoryReady=false; closeCreateFolder();
    clearRows(); canReconnect.set(true); updateControls(); status.set("Society backend disconnected"); filesSummary.set(status.get());
}
void NativeFilesViewModel::backendError(std::string message) {
    disconnected();
    if (message.empty()) message="Society backend error";
    status.set(message); filesSummary.set(status.get()); recordError({},message);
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
    m_storageSized=true; storageWidth.set(std::max(0.0, width));
    storageHeight.set(std::max(0.0, height));
    quickPreviewWidth.set(std::min(520.0,std::max(0.0,storageWidth.get()-48.0)));
    quickPreviewImageWidth.set(std::max(1.0,quickPreviewWidth.get()-48.0));
    quickPreviewImageHeight.set(std::min(512.0,std::max(160.0,storageHeight.get()*0.55)));
    navigationWidth.set(std::min(228.0, storageWidth.get()));
    tableWidth.set(std::max(0.0, storageWidth.get() - navigationWidth.get()));
    tableHeight.set(std::max(0.0, storageHeight.get() - footer));
    remoteListWidth.set(std::max(0.0,tableWidth.get()-24));
    remoteListHeight.set(std::max(0.0,tableHeight.get()-120));
    modelListHeight.set(std::max(0.0,tableHeight.get()-3*footer));
    updateStorageLayout();
}
void NativeFilesViewModel::updateStorageLayout() {
    const auto &tokens=lvui::default_style_tokens();
    const auto inset=tokens.number("--lvrs-theme-metrics-space-24").value();
    const auto row=tokens.number("--lvrs-theme-metrics-space-32").value();
    if (m_storageSized) {
        const bool gallery=photosOverview.get() || generationOverview.get();
        const bool historyLoading=generationOverview.get() && (!m_directoryReady || m_loadedRevision!=m_directoryRevision);
        storageFooterHeight.set(gallery && !canReconnect.get() && !canPrevious.get() && !canNext.get() &&
                                !hasErrors.get() && !historyLoading ? 0.0 : row);
        tableHeight.set(std::max(0.0,storageHeight.get()-storageFooterHeight.get()));
    }
    const bool files=filesActive.get() && !remoteActive.get();
    const bool inspector=files && tableWidth.get()>=1000.0;
    const auto panel=inspector ? inspectorOuterWidth.get() : 0.0;
    const auto outer=std::max(0.0,tableWidth.get()-panel);
    const auto padding=files ? inset : 0.0;
    // Figma: 40-pixel tabs, 2-pixel gaps around a 106-pixel command row,
    // a one-pixel divider, and the 8-pixel gap before the file content.
    const auto ribbon=files ? 159.0 : 0.0;
    fileControlsVisible.set(files); showInspectorPanel.set(inspector); fileInset.set(padding);
    ribbonWidth.set(std::max(1.0,tableWidth.get()-2*padding)); ribbonHeight.set(ribbon);
    storageContentHeight.set(std::max(0.0,tableHeight.get()-ribbon));
    browserOuterWidth.set(outer); browserWidth.set(std::max(0.0,outer-2*padding));
    browserHeight.set(std::max(0.0,storageContentHeight.get()-padding-(files ? row+inset : 0.0)));
    fileSearchWidth.set(std::max(1.0,std::min(205.0,browserWidth.get()-151.0)));
    const auto columns=std::max(1.0,std::floor(browserWidth.get()/160.0));
    gridTileSize.set(std::max(1.0,browserWidth.get()/columns-inset/2));
    const auto historyColumns=std::max(1.0,std::floor((browserWidth.get()+2.0)/(historyThumbnailSize.get()+2.0)));
    const auto historySize=std::max(1.0,(browserWidth.get()-2.0*(historyColumns-1.0))/historyColumns);
    gridDisplaySize.set(generationOverview.get()?historySize:gridTileSize.get());
    gridDisplaySpacing.set(generationOverview.get()?2.0:12.0);
    historyGridHeight.set(std::max(0.0,browserHeight.get()-56.0));
    gallerySliderWidth.set(std::max(40.0,std::min(220.0,browserWidth.get()-320.0)));
    if (onPhotoViewportSize) onPhotoViewportSize(tableWidth.get(),tableHeight.get());
}
