#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <functional>

// Adapts the Helper's authenticated drive protocol to RemoteFiles' bounded
// list/stat/read interface. The caller owns the transport, account scope and
// host selection; neither filesystem paths nor credentials cross this boundary.
// All calls and callbacks run on the owning network event-loop thread.
class RemoteContainerAccess final : public QObject {
    Q_OBJECT
public:
    // Send one request on the caller's authenticated peer transport; an empty
    // identifier means that the transport refused the request.
    using Send = std::function<QString(const QString &, const QJsonObject &)>;
    // Preserve the established adapter contract for existing callers while
    // allowing consumers of the current host protocol to reject a cursor that
    // cannot be tied to a returned child. Neither policy changes ownership.
    enum class PagePolicy { AllowLegacyEmptyContinuations, RequireReturnedChild };
    // A logical request may contain several pending polls. The default gives
    // the host's 120-second job and transport round trips a bounded budget;
    // callers may inject a shorter positive deadline when appropriate. The
    // adapter owns its timer and never retains the caller's transport object.
    explicit RemoteContainerAccess(Send send, QObject *parent = nullptr, int requestDeadlineMs = 300000);
    // Select a page contract explicitly. The legacy constructor above keeps
    // its existing empty-continuation behavior for compatible callers.
    RemoteContainerAccess(Send send, PagePolicy policy, QObject *parent = nullptr, int requestDeadlineMs = 300000);
    // Accept one list/stat/read request; the returned id is completed later.
    // The host response must match the supplied container and, for file
    // metadata and reads, the exact requested logical path. A continuation
    // must use the previous page's cursor and its peer, scope and container.
    // Child names must advance strictly in the host's QString order. Root
    // sections use the container version, fit in one page, and must have
    // unique names. Invalid pages leave the previous cursor intact and
    // publish no partial entries. Legacy policy allows a distinct valid cursor
    // on an empty page; strict policy requires the last returned child for
    // every continuation. Repeating a cursor is rejected under either policy.
    // An unpinned first listing may retry a bounded number of directory-change
    // errors; a continuation never substitutes a different directory version.
    QString request(const QString &peer, const QJsonObject &fileRequest,
                    const QString &scope, const QString &container);
    // Accept transport replies, retry pending/busy work and discard unrelated ids.
    void receive(const QString &transportId, const QJsonObject &response, const QString &transport);
    // Invalidate outstanding work and pinned directory versions on disconnect.
    void reset();

signals:
    // Returns one bounded response under the public request id and transport.
    void completed(QString requestId, QJsonObject response, QString transport);

private:
    struct Request {
        QString peer, container, operation, path, transport, transportId;
        QJsonObject envelope;
        int delay = 10, directoryRetries = 0;
    };
    void transmit(const QString &id); // Send the current idempotent envelope.
    void finish(const QString &id, QJsonObject response); // Retire before delivering.
    void retry(const QString &id, bool freshToken); // Preserve or replace its token as required.
    Send send_;
    int requestDeadlineMs_;
    PagePolicy pagePolicy_;
    QTimer deadline_;
    QHash<QString, Request> requests_;
    QHash<QString, QString> transports_;
    // This state belongs to one completed listing, not to the transport or
    // account globally. Failed pages leave the last accepted cursor intact.
    QString listingPeer_, listingScope_, listingContainer_, listingPath_, listingVersion_, listingCursor_;
    // Bounded history prevents a host response from cycling indefinitely.
    // It is discarded when the listing ends, restarts, or is reset.
    QSet<QString> listingCursors_;
};
