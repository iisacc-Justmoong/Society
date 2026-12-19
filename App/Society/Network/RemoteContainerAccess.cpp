#include "RemoteContainerAccess.h"
#include <QJsonArray>
#include <QSet>
#include <QTimer>
#include <QUuid>
#include <utility>

namespace {
constexpr int maximumFirstPageDirectoryRetries = 4;
// Bound memory even if a peer emits unending distinct empty pages. A full
// host page can contain 128 entries; reaching the bound is an explicit error.
constexpr qsizetype maximumListingCursors = 100000;
QJsonObject failure(const QString &error) { return {{"ok", false}, {"error", error}}; }
QString token() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// A drive.list cursor identifies a child name in the pinned directory.
// Validate it with the same portable component rules used for returned rows.
bool validChildName(const QString &name) {
    return !name.isEmpty() && name != "." && name != ".." && name.isValidUtf16() && name.toUtf8().size() <= 255
        && !name.contains('/') && !name.contains('\\') && !name.contains(':') && !name.contains(QChar::Null);
}
}

RemoteContainerAccess::RemoteContainerAccess(Send send, QObject *parent, int requestDeadlineMs)
    : RemoteContainerAccess(std::move(send), PagePolicy::AllowLegacyEmptyContinuations, parent, requestDeadlineMs) {}

RemoteContainerAccess::RemoteContainerAccess(Send send, PagePolicy policy, QObject *parent, int requestDeadlineMs)
    : QObject(parent), send_(std::move(send)), requestDeadlineMs_(requestDeadlineMs), pagePolicy_(policy) {
    // At most one logical request is active. Reusing its owned timer prevents
    // completed chunk requests from accumulating deferred callbacks while a
    // larger download is in progress, and follows this object's thread.
    deadline_.setParent(this);
    deadline_.setSingleShot(true);
    deadline_.setTimerType(Qt::PreciseTimer);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        if (requests_.isEmpty()) return;
        const auto id = requests_.cbegin().key();
        finish(id, failure("host_request_timeout"));
    });
}

QString RemoteContainerAccess::request(const QString &peer, const QJsonObject &fileRequest,
                                       const QString &scope, const QString &container) {
    const auto operation = fileRequest.value("op").toString();
    if (!send_ || requestDeadlineMs_ <= 0 || !requests_.isEmpty() || peer.isEmpty() || scope.isEmpty() || QUuid(container).isNull()
        || (operation != "list" && operation != "stat" && operation != "read")) return {};
    QJsonObject message = fileRequest;
    message.remove("op"); message.insert("action", "drive." + operation); message.insert("container", container);
    const auto path = fileRequest.value("path").toString();
    if (operation == "list") {
        if (fileRequest.contains("cursor") && !fileRequest.value("cursor").isString()) return {};
        const auto cursor = fileRequest.value("cursor").toString();
        if (cursor.isEmpty()) {
            listingPeer_ = peer; listingScope_ = scope; listingContainer_ = container;
            listingPath_ = path; listingVersion_.clear(); listingCursor_.clear(); listingCursors_.clear();
        } else if (listingPeer_ != peer || listingScope_ != scope || listingContainer_ != container
                   || listingPath_ != path || listingVersion_.isEmpty() || listingCursor_ != cursor) return {};
        else message.insert("version", listingVersion_);
    }
    const auto id = token();
    Request request;
    request.peer = peer; request.container = container; request.operation = operation; request.path = path;
    request.envelope = {{"op", "society.sync"}, {"protocol", 2}, {"namespaceVersion", 1},
        {"scope", scope}, {"token", token()}, {"message", message}};
    requests_.insert(id, std::move(request));
    // RemoteFiles stores the returned id before a completion is delivered.
    QTimer::singleShot(0, this, [this, id] { transmit(id); });
    deadline_.start(requestDeadlineMs_);
    return id;
}

void RemoteContainerAccess::transmit(const QString &id) {
    auto it = requests_.find(id); if (it == requests_.end()) return;
    const auto transport = send_(it->peer, it->envelope);
    if (transport.isEmpty()) { finish(id, failure("host_transport_unavailable")); return; }
    it->transportId = transport; transports_.insert(transport, id);
}

void RemoteContainerAccess::retry(const QString &id, bool freshToken) {
    auto it = requests_.find(id); if (it == requests_.end()) return;
    if (freshToken) it->envelope.insert("token", token());
    const auto delay = it->delay; it->delay = qMin(250, delay * 2);
    QTimer::singleShot(delay, this, [this, id] { transmit(id); });
}

void RemoteContainerAccess::receive(const QString &transportId, const QJsonObject &response, const QString &transport) {
    const auto id = transports_.take(transportId);
    auto it = requests_.find(id); if (id.isEmpty() || it == requests_.end()) return;
    it->transportId.clear(); it->transport = transport;
    const auto retryable = [](const QJsonObject &value) {
        const auto error = value.value("error").toString();
        return error == "sync_store_busy" || error == "sync_endpoint_busy"
            || error == "sync_container_unavailable" || error == "sync_peer_not_authorized";
    };
    if (!response.value("ok").toBool()) {
        if (retryable(response)) retry(id, true); else finish(id, response);
        return;
    }
    if (response.value("pending").toBool() && !response.contains("result")) { retry(id, false); return; }
    auto result = response.value("result").toObject();
    if (!result.value("ok").toBool()) {
        const auto message = it->envelope.value("message").toObject();
        const bool changedFirstPage = it->operation == "list" && message.value("cursor").toString().isEmpty()
            && !message.contains("version") && result.value("error") == "drive_directory_changed";
        // A first page has not exposed a directory version yet. Re-read it
        // with a fresh idempotency token, but never splice a changed directory
        // into a continuation whose cursor and version were already observed.
        if (changedFirstPage && it->directoryRetries < maximumFirstPageDirectoryRetries) {
            ++it->directoryRetries; retry(id, true);
        } else if (retryable(result)) retry(id, true);
        else finish(id, result.isEmpty() ? failure("invalid_host_response") : result);
        return;
    }
    if (result.value("container").toString() != it->container) { finish(id, failure("host_container_changed")); return; }
    if (it->operation == "list") {
        const auto version = result.value("version").toString();
        if (!result.value("entries").isArray() || version.isEmpty()
            || version.size() > 256 || result.value("entries").toArray().size() > 128
            || (result.contains("nextCursor") && !result.value("nextCursor").isString())
            || (!listingVersion_.isEmpty() && listingVersion_ != version)) {
            finish(id, failure("invalid_host_listing")); return;
        }
        QJsonArray entries; QString lastName;
        const bool root = it->path.isEmpty();
        auto previousName = it->envelope.value("message").toObject().value("cursor").toString();
        // The host publishes all root sections as one container-identity
        // page. A continuation or different version cannot represent it.
        if (root && (version != it->container || !previousName.isEmpty()
                     || !result.value("nextCursor").toString().isEmpty())) {
            finish(id, failure("invalid_host_listing")); return;
        }
        QSet<QString> rootSections;
        for (const auto &value : result.value("entries").toArray()) {
            const auto row = value.toObject(); const auto kind = row.value("kind").toString();
            const auto name = it->path.isEmpty() ? row.value("path").toString() : row.value("name").toString();
            const auto expectedPath = it->path.isEmpty() ? name : it->path + '/' + name;
            bool validSize = false; const auto size = row.value("size").toString().toLongLong(&validSize);
            if (!value.isObject() || (kind != "directory" && kind != "file") || (it->path.isEmpty() && kind != "directory")
                || !validChildName(name)
                || !row.value("size").isString() || !validSize || size < 0 || (kind == "directory" && size != 0)
                || (row.contains("path") && (!row.value("path").isString() || row.value("path").toString() != expectedPath))) {
                // Never publish only the valid-looking subset of a page: its
                // cursor could otherwise hide the discarded entries forever.
                finish(id, failure("invalid_host_listing")); return;
            }
            // Children use the same QString ordering as the host's listing.
            // A root response has its own section order, so only uniqueness
            // applies there. Do not advance the cursor on either failure.
            if ((root && rootSections.contains(name)) || (!root && name <= previousName)) {
                finish(id, failure("invalid_host_listing")); return;
            }
            if (root) rootSections.insert(name); else previousName = name;
            lastName = name;
            entries.append(QJsonObject{{"name", name}, {"directory", kind == "directory"}, {"size", row.value("size")}});
        }
        const auto cursor = result.value("nextCursor").toString();
        if (!cursor.isEmpty() && ((entries.isEmpty() && pagePolicy_ == PagePolicy::RequireReturnedChild)
            || !validChildName(cursor) || listingCursors_.contains(cursor)
            || listingCursors_.size() >= maximumListingCursors || (!entries.isEmpty() && cursor != lastName))) {
            finish(id, failure("invalid_host_listing")); return;
        }
        // Advance only after a well-formed response. An invalid page leaves
        // the prior cursor available for retry against the same authority.
        listingVersion_ = version; listingCursor_ = cursor;
        if (cursor.isEmpty()) listingCursors_.clear(); else listingCursors_.insert(cursor);
        result.insert("entries", entries);
    } else {
        // The host must identify the exact logical file requested for both
        // metadata and every data chunk. A response for another path must not
        // be handed to RemoteFiles as if it belonged to the selected file.
        if (!result.value("path").isString() || result.value("path").toString() != it->path) {
            finish(id, failure("invalid_host_path")); return;
        }
        if (result.value("kind") != "file") {
            finish(id, failure("not_file")); return;
        }
    }
    finish(id, result);
}

void RemoteContainerAccess::finish(const QString &id, QJsonObject response) {
    const auto it = requests_.find(id); if (it == requests_.end()) return;
    const auto transport = it->transport;
    deadline_.stop();
    transports_.remove(it->transportId); requests_.erase(it);
    emit completed(id, std::move(response), transport);
}

void RemoteContainerAccess::reset() {
    deadline_.stop();
    requests_.clear(); transports_.clear(); listingPeer_.clear(); listingScope_.clear(); listingContainer_.clear();
    listingPath_.clear(); listingVersion_.clear(); listingCursor_.clear(); listingCursors_.clear();
}
