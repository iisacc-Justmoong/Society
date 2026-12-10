#pragma once

#include <iiPhotoLibrary/PhotoLibrary.h>
#include <functional>
#include <memory>
#include <mutex>

namespace society::native {
/// Adapts the SDK library's authorization contract to the native UI executor.
/// Each store retirement cancels its current provider and replaces it so a
/// later gallery session does not reuse a permanently cancelled provider.
class NativePhotoLibrary final : public iiPhotoLibrary::PhotoLibrary {
public:
    using Factory = std::function<std::shared_ptr<iiPhotoLibrary::PhotoLibrary>()>;
    using Dispatch = std::function<bool(std::function<void()>)>;
    using Authorize = std::function<void(std::shared_ptr<iiPhotoLibrary::PhotoLibrary>, std::function<void()>)>;
    NativePhotoLibrary(Factory, Dispatch, Authorize);
    QString name() const override;
    iiPhotoLibrary::Access access() const override;
    void authorize(std::function<void()>) override;
    void cancel() override;
    iiPhotoLibrary::Snapshot scan(QString *) override;
    bool resolveIdentifiers(iiPhotoLibrary::Snapshot &, QString *) override;
    bool preview(const QString &, const QString &, QString *) override;
    bool exportResource(const QString &, const QString &, const QString &, QString *) override;
    QString import(const QJsonObject &, const QStringList &, QString *) override;
    bool trash(const QString &, QString *) override;
private:
    std::shared_ptr<iiPhotoLibrary::PhotoLibrary> current() const;
    Factory factory_;
    Dispatch dispatch_;
    Authorize authorize_;
    mutable std::mutex mutex_;
    std::shared_ptr<iiPhotoLibrary::PhotoLibrary> library_;
};
/// Invoked only on the iiGUI host thread; completion may arrive on any thread.
void authorizeNativePhotoLibrary(std::shared_ptr<iiPhotoLibrary::PhotoLibrary>, std::function<void()>);
}
