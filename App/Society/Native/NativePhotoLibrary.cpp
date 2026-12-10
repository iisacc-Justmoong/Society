#include "NativePhotoLibrary.h"
#include <utility>

namespace society::native {
NativePhotoLibrary::NativePhotoLibrary(Factory factory, Dispatch dispatch, Authorize authorize)
    : factory_(std::move(factory)), dispatch_(std::move(dispatch)), authorize_(std::move(authorize)), library_(factory_()) {}
std::shared_ptr<iiPhotoLibrary::PhotoLibrary> NativePhotoLibrary::current() const {
    const std::lock_guard lock(mutex_); return library_;
}
QString NativePhotoLibrary::name() const { return current()->name(); }
iiPhotoLibrary::Access NativePhotoLibrary::access() const { return current()->access(); }
void NativePhotoLibrary::authorize(std::function<void()> finished) {
    auto library=current(); auto authorize=authorize_;
    auto completion=std::make_shared<std::function<void()>>(std::move(finished));
    if (!dispatch_([library=std::move(library),authorize=std::move(authorize),completion] {
        authorize(library,[completion] { if (*completion) (*completion)(); });
    }) && *completion) (*completion)();
}
void NativePhotoLibrary::cancel() {
    std::shared_ptr<iiPhotoLibrary::PhotoLibrary> old;
    { const std::lock_guard lock(mutex_); old=std::exchange(library_,factory_()); }
    if (old) old->cancel();
}
iiPhotoLibrary::Snapshot NativePhotoLibrary::scan(QString *error) { return current()->scan(error); }
bool NativePhotoLibrary::resolveIdentifiers(iiPhotoLibrary::Snapshot &value,QString *error) { return current()->resolveIdentifiers(value,error); }
bool NativePhotoLibrary::preview(const QString &id,const QString &path,QString *error) { return current()->preview(id,path,error); }
bool NativePhotoLibrary::exportResource(const QString &id,const QString &token,const QString &path,QString *error) { return current()->exportResource(id,token,path,error); }
QString NativePhotoLibrary::import(const QJsonObject &record,const QStringList &paths,QString *error) { return current()->import(record,paths,error); }
bool NativePhotoLibrary::trash(const QString &id,QString *error) { return current()->trash(id,error); }
}
