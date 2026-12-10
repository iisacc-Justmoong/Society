#include "NativeStorageServices.h"
#include "NativePhotoPreparation.h"
#include "Society/Account/AccountController.h"
#include <SocietyDrive.h>
#include <QAbstractItemModel>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QTimer>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <limits>

namespace {
std::string text(const QString &value) { return value.toUtf8().toStdString(); }
QString qt(std::string_view value) { return QString::fromUtf8(value.data(),qsizetype(value.size())); }
iiPhotoLibrary::presentation::PhotoEntry entry(const QVariant &input) {
    const auto row=input.toMap();
    iiPhotoLibrary::presentation::PhotoEntry result;
    result.id=text(row.value("id").toString()); result.galleryKey=text(row.value("galleryKey").toString());
    result.name=text(row.value("name").toString()); result.created=text(row.value("created").toString());
    result.previewRevision=text(row.value("previewStamp").toString());
    if (!result.previewRevision.empty()) result.preview=text(row.value("preview").toUrl().toString(QUrl::FullyEncoded));
    result.video=row.value("media").toString()=="video";
    for (const auto &resource:row.value("resources").toList()) {
        const auto size=resource.toMap().value("size").toLongLong();
        if (size>0) { const auto bytes=std::uint64_t(size); result.bytes=bytes>UINT64_MAX-result.bytes?UINT64_MAX:result.bytes+bytes; }
    }
    return result;
}
}
NativeStorageServices::NativeStorageServices(AccountController *account,Publish publish,ModelReady ready,
                                             PhotoReady photoReady,society::native::NativePhotoLibrary::Dispatch hostDispatch,QObject *parent)
    :QObject(parent),account_(account),models_(new iiSocietyContainer::StorageModelCatalog(this)),
     photos_(new iiPhotoLibrary::PhotoController([](const QString &,const QJsonObject &){return QString();},this,
         std::make_shared<society::native::NativePhotoLibrary>([] {return iiPhotoLibrary::nativePhotoLibrary();},
             std::move(hostDispatch),society::native::authorizeNativePhotoLibrary))),
     loader_(new society::native::PhotoPreviewLoader({.sourceBytes=32ull*1024*1024,.sourcePixels=64ull*1024*1024,
                                                     .maxInFlight=2,.maxQueued=254},this)),
     publish_(std::move(publish)),ready_(std::move(ready)),photoReady_(std::move(photoReady)) {
    connect(models_,&iiSocietyContainer::StorageModelCatalog::modelsChanged,this,[this]{schedule();});
    connect(models_,&iiSocietyContainer::StorageModelCatalog::loadingChanged,this,[this]{schedule();});
    connect(models_,&iiSocietyContainer::StorageModelCatalog::downloadStatusChanged,this,[this]{schedule();});
    connect(models_,&iiSocietyContainer::StorageModelCatalog::objectReady,this,[this](const QString &path,bool directory) {
        const auto drive=iiSocietyContainer::SocietyDrive::inspect(container_);
        if (!drive || !drive->isReady()) return;
        const auto relative=drive->relativePath(path);
        if (relative!="Models" && !relative.startsWith("Models/")) return;
        if (ready_) ready_(text(container_),text(directory?relative:path),directory);
    });
    connect(photos_,&iiPhotoLibrary::PhotoController::changed,this,[this]{schedule();});
    auto *gallery=photos_->galleryModel();
    connect(gallery,&QAbstractItemModel::modelReset,this,[this]{schedule();});
    connect(gallery,&QAbstractItemModel::rowsInserted,this,[this]{schedule();});
    connect(gallery,&QAbstractItemModel::rowsRemoved,this,[this]{schedule();});
    connect(gallery,&QAbstractItemModel::rowsMoved,this,[this]{schedule();});
    connect(gallery,&QAbstractItemModel::layoutChanged,this,[this]{schedule();});
    connect(gallery,&QAbstractItemModel::dataChanged,this,[this]{schedule();});
    connect(account_,&AccountController::changed,this,[this]{configurePhotos();schedule();});
    schedule();
}
void NativeStorageServices::setContainer(const std::string &container) {
    const auto next=qt(container);
    if (container_==next) return;
    ++photoGeneration_; photoMessage_.clear();
    container_=next;
    const auto drive=iiSocietyContainer::SocietyDrive::inspect(container_);
    models_->setDirectory(drive && drive->isReady()?drive->resolvePath("Models"):QString());
    configurePhotos(); schedule();
}
void NativeStorageServices::setPhotoVisible(bool visible) {
    if (photoVisible_==visible) return;
    ++photoGeneration_; photoMessage_.clear(); photoVisible_=visible; configurePhotos();
}
void NativeStorageServices::configurePhotos() {
    // The daemon owns network synchronization. This short-lived local gallery
    // reads the same process-locked photo store and never starts a peer cycle.
    photos_->configure(container_,photoVisible_ && account_->signedIn());
    photos_->setApplicationActive(photoVisible_);
}
void NativeStorageServices::schedule() {
    if (scheduled_) return;
    scheduled_=true;
    QTimer::singleShot(0,this,[this]{scheduled_=false;publish();});
}
void NativeStorageServices::publish() {
    Snapshot snapshot;
    snapshot.container=text(container_);
    snapshot.status=text(!models_->errorString().isEmpty()?models_->errorString():models_->loading()?tr("Loading models…"):models_->downloadStatus());
    const auto groups=models_->groups();
    for (auto group=groups.cbegin();group!=groups.cend();++group) for (const auto &value:group.value().toList()) {
        const auto row=value.toMap();
        const auto id=text(row.value("relativePath").toString());
        if (id.empty()) continue;
        snapshot.models.push_back({.id=id,.title=text(row.value("name").toString()),.description=text(row.value("type").toString()),
            .footnote=text(row.value("sizeText").toString()),.status={},
            .rows={{"Architecture",text(row.value("architecture").toString())},{"Format",text(row.value("format").toString())},
                   {"Precision",text(row.value("precision").toString())}},.available=true,.path=text(row.value("path").toString())});
    }
    for (const auto &value:models_->categories()) {
        const auto row=value.toMap();
        snapshot.categories.push_back({text(row.value("key").toString()),text(row.value("title").toString())});
    }
    auto &state=snapshot.photos;
    state.active=photos_->active(); state.busy=photos_->busy() || preparingPhoto_; state.canShare=false;
    state.access=text(photos_->access()); state.status=text(photoMessage_.isEmpty()?photos_->status():photoMessage_);
    auto *gallery=photos_->galleryModel(); state.entries.reserve(std::size_t(gallery->rowCount()));
    for (int row=0;row<gallery->rowCount();++row) state.entries.push_back(entry(gallery->data(gallery->index(row,0),Qt::UserRole)));
    if (publish_) publish_(std::move(snapshot));
}
void NativeStorageServices::photoConnect() { photoMessage_.clear(); photos_->connectLibrary(); }
void NativeStorageServices::photoRefresh() { photoMessage_.clear(); photos_->refresh(); }
void NativeStorageServices::photoAdd(const std::vector<std::string> &paths) {
    QList<QUrl> urls;
    for (const auto &path:paths) {
        const auto value=qt(path); const auto url=QUrl::fromEncoded(QByteArray(path.data(),qsizetype(path.size())));
        if (url.isLocalFile()) urls.push_back(url);
        else if (QDir::isAbsolutePath(value)) urls.push_back(QUrl::fromLocalFile(value));
    }
    if (!urls.isEmpty()) { photoMessage_.clear(); photos_->addFiles(urls); }
}
void NativeStorageServices::photoUse(iiPhotoLibrary::presentation::PhotoUse action,const std::string &id) {
    const auto value=qt(id);
    using iiPhotoLibrary::presentation::PhotoUse;
    if (!photoVisible_ || !photos_->active() || photos_->busy() || preparingPhoto_ || value.isEmpty()) return;
    bool present=false; auto *gallery=photos_->galleryModel();
    for (int row=0;row<gallery->rowCount();++row)
        if (gallery->data(gallery->index(row,0),Qt::UserRole).toMap().value("id").toString()==value) { present=true; break; }
    if (!present) return;
    photoMessage_.clear();
    switch(action) {
    case PhotoUse::open:
    case PhotoUse::copy: {
        using Preparation=society::native::NativePhotoPreparation;
        const auto container=container_; const auto generation=photoGeneration_;
        const auto purpose=action==PhotoUse::open?Preparation::Purpose::open:Preparation::Purpose::copy;
        auto *watcher=new QFutureWatcher<Preparation::Result>(this);
        preparingPhoto_=true; photoMessage_=tr("Preparing the photo original…"); schedule();
        connect(watcher,&QFutureWatcher<Preparation::Result>::finished,this,[this,watcher,container,generation,action] {
            Preparation::Result result;
            try { result=watcher->result(); } catch (...) { result.error=tr("Could not prepare the photo original."); }
            watcher->deleteLater(); preparingPhoto_=false;
            if (generation!=photoGeneration_ || container!=container_ || !photoVisible_ || !photos_->active()) { schedule(); return; }
            photoMessage_=result.error;
            if (result.error.isEmpty() && !result.paths.isEmpty() && photoReady_) {
                std::vector<std::string> paths; paths.reserve(std::size_t(result.paths.size()));
                for (const auto &path:result.paths) paths.push_back(text(path));
                photoReady_(text(container),action,std::move(paths));
            }
            schedule();
        });
        try {
            watcher->setFuture(QtConcurrent::run([container,value,purpose] {
                return Preparation::execute(container,value,purpose,iiPhotoLibrary::nativePhotoLibrary());
            }));
        } catch (...) {
            watcher->deleteLater(); preparingPhoto_=false; photoMessage_=tr("Could not prepare the photo original."); schedule();
        }
        break;
    }
    case PhotoUse::duplicate: photos_->duplicatePhoto(value); break;
    case PhotoUse::share: photoMessage_=tr("Sharing is not available in this window."); schedule(); break;
    case PhotoUse::trash: photos_->trashPhoto(value); break;
    }
}
void NativeStorageServices::photoPrioritize(const std::vector<std::string> &keys) {
    QStringList values; for (const auto &key:keys) values.push_back(qt(key)); photos_->prioritizeVisible(values);
}
void NativeStorageServices::loadPreview(std::string source,std::uint32_t width,std::uint32_t height,
                                        society::native::PhotoPreviewResolver::Completion completion) {
    loader_->load(std::move(source),width,height,std::move(completion));
}
void NativeStorageServices::activateModel(const std::string &id) {
    const auto wanted=qt(id);
    const auto groups=models_->groups();
    for (auto group=groups.cbegin();group!=groups.cend();++group) for (const auto &value:group.value().toList()) {
        const auto row=value.toMap();
        if (row.value("relativePath").toString()==wanted) {models_->activatePath(row.value("path").toString(),true);return;}
    }
}
