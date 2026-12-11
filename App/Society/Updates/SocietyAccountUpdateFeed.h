#pragma once

#include <iiUpdateManager/NativeUpdateManager.h>
#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

namespace iisacc::accounts { class AccountManager; }
class QNetworkReply;

/// Adapts the caller-owned Society account session to the native update feed.
/// Requests and completions run on the account's Qt thread. The account owns
/// its cookies; this adapter does not read credentials or log signed URLs. The
/// feed completion delivers the response to its caller for grant validation.
class SocietyAccountUpdateFeed final : public QObject,
        public iisacc::updates::native::UpdateFeed,
        public iisacc::updates::native::IncrementalUpdateFeed,
        public iisacc::updates::native::ApplicationDeltaUpdateFeed,
        public iisacc::updates::native::ProductDirectoryDeltaUpdateFeed {
public:
    explicit SocietyAccountUpdateFeed(iisacc::accounts::AccountManager *account, QObject *parent = nullptr,
                                      bool productDirectory = false);
    /// Abort an outstanding request; no completion survives destruction.
    ~SocietyAccountUpdateFeed() override;
    /// Request a bounded check response through the current authenticated session.
    void check(std::string product, std::string platform, std::string current, Completion done) override;
    /// Request one full-package grant for the checked product and version.
    void grant(std::string product, std::string platform, std::string version,
               std::string requestId, Completion done) override;
    /// Request an optional patch bound to the exact installed base version.
    void grantIncremental(std::string product, std::string platform, std::string version,
                          std::string baseVersion, std::string requestId, Completion done) override;
    /// Request an application-tree delta without an installer fallback.
    void grantApplicationDelta(std::string product, std::string platform, std::string version,
                               std::string baseVersion, std::string requestId, Completion done) override;
    void grantProductDirectoryDelta(std::string product, std::string platform, std::string version,
                                    std::string baseVersion, std::string requestId, Completion done) override;
    /// Abort and discard an in-flight response without invoking its completion.
    void cancel() noexcept override;
private:
    /// Validate session continuity and deliver at most one response or error.
    void request(std::string product, std::string platform, std::string action,
                 std::string version, std::string baseVersion, std::string format, std::string requestId, Completion done);
    QPointer<iisacc::accounts::AccountManager> account_;
    QPointer<QNetworkReply> reply_;
    Completion completion_;
    QByteArray body_;
    QVariantMap binding_;
    bool oversized_ = false;
    bool productDirectory_ = false;
};
