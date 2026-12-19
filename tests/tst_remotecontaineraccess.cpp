#include "Society/Network/RemoteContainerAccess.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QUuid>

// Tests use only an in-memory transport and synthetic account/container IDs.
// The event loop belongs to this test; no live Society process is contacted.
class RemoteContainerAccessTests : public QObject {
    Q_OBJECT
private slots:
    // A page belongs after its requested cursor and must use the host's
    // QString ordering. Reject a whole malformed page without advancing the
    // accepted cursor, so an omitted file cannot be hidden by pagination.
    void outOfOrderOrRepeatedRowsDoNotAdvanceTheListing() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto row = [](const QString &name) {
            return QJsonObject{{"path", "files/" + name}, {"name", name}, {"kind", "file"}, {"size", "1"}};
        };
        const auto response = [&](const QJsonArray &entries, const QString &cursor) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "stable-v1"}, {"entries", entries}, {"nextCursor", cursor}}}};
        };
        const QJsonObject first{{"op", "list"}, {"path", "files"}};
        const QJsonObject next{{"op", "list"}, {"path", "files"}, {"cursor", "a"}};
        QVERIFY(!router.request("host", first, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 1);
        router.receive("1", response(QJsonArray{row("a")}, "a"), "local");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        const QList<QJsonArray> invalid{
            QJsonArray{row("b"), row("b")}, QJsonArray{row("c"), row("b")},
            QJsonArray{row("a"), row("b")}, QJsonArray{row("0"), row("b")}};
        int serial = 1;
        for (const auto &entries : invalid) {
            QVERIFY(!router.request("host", next, "scope", container).isEmpty());
            ++serial; QTRY_COMPARE(sent.size(), serial);
            QCOMPARE(sent.last().value("message").toObject().value("version").toString(), QStringLiteral("stable-v1"));
            router.receive(QString::number(serial), response(entries, "b"), "local");
            const auto rejected = replies.last()[1].toJsonObject();
            QVERIFY(!rejected.value("ok").toBool());
            QCOMPARE(rejected.value("error").toString(), QStringLiteral("invalid_host_listing"));
            QVERIFY(!rejected.contains("entries"));
        }
        // UTF-16 QString order intentionally differs from UTF-8 binary order.
        const auto emoji = QString::fromUtf8("\xf0\x9f\x98\x80"), privateUse = QString(QChar(0xe000));
        QVERIFY(!router.request("host", next, "scope", container).isEmpty());
        ++serial; QTRY_COMPARE(sent.size(), serial);
        router.receive(QString::number(serial), response(QJsonArray{row(emoji), row(privateUse)}, ""), "local");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies.last()[1].toJsonObject().value("entries").toArray().size(), 2);
    }

    // Section roots are not sorted by name, but duplicate section identities
    // would still misrepresent the host's public container layout.
    void duplicateRootSectionsAreRejectedWithoutReorderingValidSections() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto section = [](const QString &path) { return QJsonObject{{"path", path}, {"kind", "directory"}, {"size", "0"}}; };
        const auto response = [&](const QJsonArray &entries) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", container}, {"entries", entries}, {"nextCursor", ""}}}};
        };
        const QJsonObject request{{"op", "list"}, {"path", ""}};
        QVERIFY(!router.request("host", request, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 1);
        router.receive("1", response(QJsonArray{section("models"), section("models")}), "local");
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
        QVERIFY(!replies.last()[1].toJsonObject().contains("entries"));
        QVERIFY(!router.request("host", request, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 2);
        router.receive("2", response(QJsonArray{section("models"), section("files")}), "local");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies.last()[1].toJsonObject().value("entries").toArray().size(), 2);
    }

    // The host's root sections are one complete page pinned to the
    // container identity; they cannot be continued under another version.
    void rootPageCannotClaimAnotherVersionOrContinuation() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto other = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const QJsonObject request{{"op", "list"}, {"path", ""}};
        const auto response = [&](const QString &version, const QString &cursor) {
            const QJsonObject section{{"path", "models"}, {"kind", "directory"}, {"size", "0"}};
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", version}, {"entries", QJsonArray{section}}, {"nextCursor", cursor}}}};
        };
        QVERIFY(!router.request("host", request, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 1);
        router.receive("1", response(other, ""), "local");
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
        QVERIFY(!replies.last()[1].toJsonObject().contains("entries"));
        QVERIFY(!router.request("host", request, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 2);
        router.receive("2", response(container, "models"), "local");
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
        QVERIFY(!replies.last()[1].toJsonObject().contains("entries"));
        QVERIFY(!router.request("host", request, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 3);
        router.receive("3", response(container, ""), "local");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QVERIFY(router.request("host", {{"op", "list"}, {"path", ""}, {"cursor", "models"}}, "scope", container).isEmpty());
    }

    // Host rows can use the platform's full UTF-8 component length; an
    // oversized row still rejects the page rather than publishing a subset.
    void nativeLengthHostNamesAreListedWithoutAcceptingOversizedRows() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto row = [](const QString &name) {
            return QJsonObject{{"path", "files/" + name}, {"name", name}, {"kind", "file"}, {"size", "1"}};
        };
        const auto result = [&](const QJsonArray &entries) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "stable-v1"}, {"entries", entries}, {"nextCursor", ""}}}};
        };
        const QString ascii(255, 'n'), unicode(85, QChar(0x4e00));
        QCOMPARE(ascii.toUtf8().size(), 255); QCOMPARE(unicode.toUtf8().size(), 255);
        QVERIFY(!router.request("host", {{"op", "list"}, {"path", "files"}}, "scope", container).isEmpty());
        QTRY_COMPARE(sent.size(), 1); router.receive("1", result(QJsonArray{row(ascii), row(unicode)}), "local");
        QCOMPARE(replies.size(), 1); QVERIFY(replies[0][1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies[0][1].toJsonObject().value("entries").toArray().size(), 2);
        QVERIFY(!router.request("host", {{"op", "list"}, {"path", "files"}}, "scope", container).isEmpty());
        QTRY_COMPARE(sent.size(), 2); router.receive("2", result(QJsonArray{row(QString(256, 'n'))}), "local");
        QCOMPARE(replies.size(), 2);
        QCOMPARE(replies[1][1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
    }
    // A bad row or continuation in a successful host reply must not publish a
    // partial page or consume a previously accepted cursor.
    void malformedRowsRejectTheWholePageAndPreserveTheCursor() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const QJsonObject first{{"op", "list"}, {"path", "files"}};
        const QJsonObject next{{"op", "list"}, {"path", "files"}, {"cursor", "first"}};
        const auto response = [&](const QJsonArray &entries, const QJsonValue &cursor) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "stable-v1"}, {"entries", entries}, {"nextCursor", cursor}}}};
        };
        const QJsonObject good{{"path", "files/first"}, {"name", "first"}, {"kind", "file"}, {"size", "1"}};
        const QJsonObject second{{"path", "files/second"}, {"name", "second"}, {"kind", "file"}, {"size", "2"}};
        QVERIFY(!router.request("host", first, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 1);
        router.receive("1", response(QJsonArray{good}, QStringLiteral("first")), "local");
        QCOMPARE(replies.size(), 1); QVERIFY(replies[0][1].toJsonObject().value("ok").toBool());

        const QList<QJsonArray> malformed{
            QJsonArray{second, QJsonValue(7)},
            QJsonArray{second, QJsonObject{{"path", "files/escape"}, {"name", "../escape"}, {"kind", "file"}, {"size", "1"}}},
            QJsonArray{QJsonObject{{"path", "files/other"}, {"name", "second"}, {"kind", "file"}, {"size", "2"}}},
            QJsonArray{QJsonObject{{"path", "files/second"}, {"name", "second"}, {"kind", "file"}, {"size", "-1"}}}};
        int transport = 1;
        for (const auto &page : malformed) {
            QVERIFY(!router.request("host", next, "scope", container).isEmpty()); ++transport; QTRY_COMPARE(sent.size(), transport);
            router.receive(QString::number(transport), response(page, QStringLiteral("second")), "local");
            const auto rejected = replies.last()[1].toJsonObject();
            QVERIFY(!rejected.value("ok").toBool()); QCOMPARE(rejected.value("error").toString(), QStringLiteral("invalid_host_listing"));
            QVERIFY(!rejected.contains("entries"));
        }
        // A cursor that does not identify the final returned row is also not
        // safe to advance, even though the rows themselves are well formed.
        QVERIFY(!router.request("host", next, "scope", container).isEmpty()); ++transport; QTRY_COMPARE(sent.size(), transport);
        router.receive(QString::number(transport), response(QJsonArray{second}, QStringLiteral("other")), "local");
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
        QVERIFY(!router.request("host", next, "scope", container).isEmpty()); ++transport; QTRY_COMPARE(sent.size(), transport);
        QCOMPARE(sent.last().value("message").toObject().value("version").toString(), QStringLiteral("stable-v1"));
        router.receive(QString::number(transport), response(QJsonArray{second}, QStringLiteral("")), "local");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies.last()[1].toJsonObject().value("entries").toArray().size(), 1);
    }

    // A directory may change during a first-page read. A fresh request can
    // safely observe a later snapshot; an already pinned continuation cannot.
    void changedFirstPageRetriesButChangedContinuationDoesNot() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const QJsonObject first{{"op", "list"}, {"path", "files"}};
        const auto id = router.request("host", first, "scope", container); QVERIFY(!id.isEmpty());
        QTRY_COMPARE(sent.size(), 1);
        const QJsonObject changed{{"ok", true}, {"result", QJsonObject{{"ok", false}, {"error", "drive_directory_changed"}}}};
        router.receive("1", changed, "local");
        QCOMPARE(replies.size(), 0); QTRY_COMPARE(sent.size(), 2);
        QVERIFY(sent[0].value("token").toString() != sent[1].value("token").toString());
        QCOMPARE(sent[0].value("message"), sent[1].value("message"));
        const QJsonObject page{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
            {"version", "stable-v1"}, {"entries", QJsonArray{QJsonObject{{"name", "first"},
                {"kind", "file"}, {"size", "1"}}}}, {"nextCursor", "first"}}}};
        router.receive("2", page, "local");
        QCOMPARE(replies.size(), 1); QCOMPARE(replies[0][0].toString(), id);
        QVERIFY(replies[0][1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies[0][1].toJsonObject().value("entries").toArray().size(), 1);

        const QJsonObject next{{"op", "list"}, {"path", "files"}, {"cursor", "first"}};
        const auto continuation = router.request("host", next, "scope", container); QVERIFY(!continuation.isEmpty());
        QTRY_COMPARE(sent.size(), 3);
        QCOMPARE(sent[2].value("message").toObject().value("version").toString(), QStringLiteral("stable-v1"));
        router.receive("3", changed, "local");
        QCOMPARE(replies.size(), 2); QCOMPARE(replies[1][0].toString(), continuation);
        QCOMPARE(replies[1][1].toJsonObject().value("error").toString(), QStringLiteral("drive_directory_changed"));
        QTest::qWait(100); QCOMPARE(sent.size(), 3);
        QVERIFY(!router.request("host", next, "scope", container).isEmpty());
        router.reset(); // A queued retry or request cannot outlive the session.
    }

    // Continuous changes are not an unbounded request. The last host error is
    // returned once, and cancellation removes any scheduled transport work.
    void continuouslyChangingFirstPageStopsAndResetCancelsRetries() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, nullptr, 2000);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const QJsonObject first{{"op", "list"}, {"path", "files"}, {"cursor", ""}};
        const auto id = router.request("host", first, "scope", container); QVERIFY(!id.isEmpty());
        const QJsonObject changed{{"ok", true}, {"result", QJsonObject{{"ok", false}, {"error", "drive_directory_changed"}}}};
        for (int i = 1; i <= 5; ++i) {
            QTRY_COMPARE(sent.size(), i); router.receive(QString::number(i), changed, "local");
            if (i < 5) QCOMPARE(replies.size(), 0);
        }
        QCOMPARE(replies.size(), 1); QCOMPARE(replies[0][0].toString(), id);
        QCOMPARE(replies[0][1].toJsonObject().value("error").toString(), QStringLiteral("drive_directory_changed"));
        QTest::qWait(100); QCOMPARE(sent.size(), 5);

        QVERIFY(!router.request("host", first, "scope", container).isEmpty());
        QTRY_COMPARE(sent.size(), 6); router.receive("6", changed, "local"); router.reset();
        QTest::qWait(100); QCOMPARE(sent.size(), 6); QCOMPARE(replies.size(), 1);
    }

    // A pagination cursor is a capability for one listing, not a position
    // that can be reused with another account, container or host. A malformed
    // page must not consume the last cursor, so the caller can retry it.
    void continuationStaysBoundToItsListingAndSurvivesMalformedPages() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto otherContainer = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        });
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const QJsonObject first{{"op", "list"}, {"path", "models"}};
        const QJsonObject next{{"op", "list"}, {"path", "models"}, {"cursor", "next"}};
        QVERIFY(!router.request("host-a", first, "scope-a", container).isEmpty());
        QTRY_COMPARE(sent.size(), 1);
        const auto response = [&](const QJsonValue &cursor) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "directory-v1"}, {"entries", QJsonArray{}}, {"nextCursor", cursor}}}};
        };
        router.receive("1", response(QStringLiteral("next")), "local");
        QCOMPARE(replies.size(), 1);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());

        QVERIFY(router.request("host-b", next, "scope-a", container).isEmpty());
        QVERIFY(router.request("host-a", next, "scope-b", container).isEmpty());
        QVERIFY(router.request("host-a", next, "scope-a", otherContainer).isEmpty());
        QVERIFY(router.request("host-a", {{"op", "list"}, {"path", "other"}, {"cursor", "next"}},
                               "scope-a", container).isEmpty());
        QVERIFY(router.request("host-a", {{"op", "list"}, {"path", "models"}, {"cursor", "skip"}},
                               "scope-a", container).isEmpty());
        QCOMPARE(sent.size(), 1);

        QVERIFY(!router.request("host-a", next, "scope-a", container).isEmpty());
        QTRY_COMPARE(sent.size(), 2);
        QCOMPARE(sent.last().value("message").toObject().value("version").toString(), QStringLiteral("directory-v1"));
        router.receive("2", response(17), "local");
        QCOMPARE(replies.size(), 2);
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));

        QVERIFY(!router.request("host-a", next, "scope-a", container).isEmpty());
        QTRY_COMPARE(sent.size(), 3);
        router.receive("3", response(QStringLiteral("last")), "local");
        QCOMPARE(replies.size(), 3);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QVERIFY(router.request("host-a", next, "scope-a", container).isEmpty());
        const QJsonObject last{{"op", "list"}, {"path", "models"}, {"cursor", "last"}};
        QVERIFY(!router.request("host-a", last, "scope-a", container).isEmpty());
        QTRY_COMPARE(sent.size(), 4);
        router.receive("4", response(QStringLiteral("")), "local");
        QCOMPARE(replies.size(), 4);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QVERIFY(router.request("host-a", last, "scope-a", container).isEmpty());
    }

    // Empty pages are an established response shape, but a repeated or
    // unusable continuation cannot form a finite, safe listing. Reject it
    // without consuming the last accepted cursor, and reset history only when
    // a new listing begins.
    void emptyPageRejectsCursorCyclesAndUnsafeNames() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        });
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto response = [&](const QString &cursor) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "directory-v1"}, {"entries", QJsonArray{}}, {"nextCursor", cursor}}}};
        };
        const auto page = [&](const QString &cursor) {
            QJsonObject request{{"op", "list"}, {"path", "models"}};
            if (!cursor.isEmpty()) request.insert("cursor", cursor);
            return request;
        };
        int serial = 0;
        const auto deliver = [&](const QString &requestCursor, const QString &responseCursor, bool valid) {
            QVERIFY(!router.request("host", page(requestCursor), "scope", container).isEmpty());
            ++serial; QTRY_COMPARE(sent.size(), serial);
            router.receive(QString::number(serial), response(responseCursor), "local");
            QCOMPARE(replies.size(), serial);
            const auto result = replies.last()[1].toJsonObject();
            QCOMPARE(result.value("ok").toBool(), valid);
            if (!valid) {
                QCOMPARE(result.value("error").toString(), QStringLiteral("invalid_host_listing"));
                QVERIFY(!result.contains("entries"));
            }
        };
        deliver({}, QStringLiteral("next"), true);
        if (QTest::currentTestFailed()) return;
        const QStringList invalid{QStringLiteral("next"), QStringLiteral("../escape"), QStringLiteral("bad/name"),
            QStringLiteral("bad\\name"), QStringLiteral("bad:name"), QStringLiteral("."), QStringLiteral(".."),
            QString(256, QLatin1Char('n')), QString(QChar(0)), QString(QChar(0xd800))};
        for (const auto &cursor : invalid) {
            deliver(QStringLiteral("next"), cursor, false);
            if (QTest::currentTestFailed()) return;
        }
        // Keep the existing compatibility contract for distinct empty-page
        // cursors, including the previously accepted "next" -> "last" pair.
        deliver(QStringLiteral("next"), QStringLiteral("last"), true);
        if (QTest::currentTestFailed()) return;
        deliver(QStringLiteral("last"), QStringLiteral("next"), false);
        if (QTest::currentTestFailed()) return;
        deliver(QStringLiteral("last"), QStringLiteral("z"), true);
        if (QTest::currentTestFailed()) return;
        deliver(QStringLiteral("z"), {}, true);
        if (QTest::currentTestFailed()) return;
        deliver({}, QStringLiteral("next"), true);
        if (QTest::currentTestFailed()) return;
        router.reset();
        deliver({}, QStringLiteral("next"), true);
    }

    // Even an endless sequence of distinct, otherwise valid empty pages has
    // a bounded history. Reaching that bound must fail without consuming the
    // previously accepted cursor, which can still finish the listing.
    void distinctEmptyPageHistoryHasABound() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        int sent = 0;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            return QString::number(++sent);
        });
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto response = [&](const QString &cursor) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "directory-v1"}, {"entries", QJsonArray{}}, {"nextCursor", cursor}}}};
        };
        const auto deliver = [&](const QString &requestCursor, const QString &responseCursor) {
            QJsonObject request{{"op", "list"}, {"path", "models"}};
            if (!requestCursor.isEmpty()) request.insert("cursor", requestCursor);
            const int previous = sent;
            QVERIFY(!router.request("host", request, "scope", container).isEmpty());
            QCoreApplication::processEvents();
            QCOMPARE(sent, previous + 1);
            router.receive(QString::number(sent), response(responseCursor), "local");
            QCOMPARE(replies.size(), 1);
        };
        QString previous;
        for (int i = 0; i < 100000; ++i) {
            const auto cursor = QStringLiteral("entry-") + QString::number(i);
            deliver(previous, cursor);
            if (QTest::currentTestFailed()) return;
            QVERIFY(replies.takeFirst()[1].toJsonObject().value("ok").toBool());
            previous = cursor;
        }
        deliver(previous, QStringLiteral("entry-over-limit"));
        if (QTest::currentTestFailed()) return;
        QCOMPARE(replies.takeFirst()[1].toJsonObject().value("error").toString(),
                 QStringLiteral("invalid_host_listing"));
        deliver(previous, {});
        if (QTest::currentTestFailed()) return;
        QVERIFY(replies.takeFirst()[1].toJsonObject().value("ok").toBool());
    }

    // The current account-host protocol never advances a cursor without a
    // child. Reject such a page without losing the last authenticated cursor;
    // the legacy adapter contract remains covered by the preceding tests.
    void strictListingRejectsEmptyContinuationWithoutAdvancing() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<QJsonObject> sent;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            sent.append(envelope); return QString::number(sent.size());
        }, RemoteContainerAccess::PagePolicy::RequireReturnedChild);
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto response = [&](const QJsonArray &entries, const QString &cursor) {
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "directory-v1"}, {"entries", entries}, {"nextCursor", cursor}}}};
        };
        const auto row = [](const QString &name) {
            return QJsonObject{{"path", "models/" + name}, {"name", name}, {"kind", "file"}, {"size", "1"}};
        };
        const QJsonObject first{{"op", "list"}, {"path", "models"}};
        const QJsonObject next{{"op", "list"}, {"path", "models"}, {"cursor", "first"}};
        QVERIFY(!router.request("host", first, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 1);
        router.receive("1", response(QJsonArray{}, "first"), "relay");
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
        QVERIFY(!router.request("host", first, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 2);
        router.receive("2", response(QJsonArray{row("first")}, "first"), "relay");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QVERIFY(!router.request("host", next, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 3);
        router.receive("3", response(QJsonArray{}, "later"), "relay");
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QStringLiteral("invalid_host_listing"));
        QVERIFY(!replies.last()[1].toJsonObject().contains("entries"));
        QVERIFY(!router.request("host", next, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 4);
        router.receive("4", response(QJsonArray{row("second")}, ""), "relay");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies.last()[1].toJsonObject().value("entries").toArray().size(), 1);
        QVERIFY(!router.request("host", first, "scope", container).isEmpty()); QTRY_COMPARE(sent.size(), 5);
        router.receive("5", response(QJsonArray{}, ""), "relay");
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
    }

    // A host is allowed to keep its job pending for longer than 30 seconds.
    // Every poll must retain the same token and the eventual response must be
    // delivered once, even when the simulated round trips are slow.
    void pendingHostCanCompleteAfterThirtySeconds() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QElapsedTimer elapsed; elapsed.start();
        RemoteContainerAccess *access = nullptr;
        QString firstToken;
        bool changedToken = false;
        int sends = 0;
        RemoteContainerAccess router([&](const QString &peer, const QJsonObject &envelope) {
            if (peer != QLatin1String("host")) return QString{};
            const auto currentToken = envelope.value("token").toString();
            if (firstToken.isEmpty()) firstToken = currentToken;
            else if (firstToken != currentToken) changedToken = true;
            const auto id = QString::number(++sends);
            const bool finished = elapsed.elapsed() >= 31000;
            const QJsonObject response = finished
                ? QJsonObject{{"ok", true}, {"result", QJsonObject{
                    {"ok", true}, {"container", container}, {"version", "directory-v1"},
                    {"entries", QJsonArray{}}}}}
                : QJsonObject{{"ok", true}, {"pending", true}};
            QTimer::singleShot(finished ? 0 : 1000, &router,
                [&, id, response] { access->receive(id, response, QStringLiteral("remote")); });
            return id;
        });
        access = &router;
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto request = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                            "account-scope", container);
        QVERIFY(!request.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 38000);
        QCOMPARE(replies.first()[0].toString(), request);
        const auto response = replies.first()[1].toJsonObject();
        QVERIFY2(response.value("ok").toBool(), qPrintable(response.value("error").toString()));
        QCOMPARE(replies.first()[2].toString(), QStringLiteral("remote"));
        QVERIFY(elapsed.elapsed() >= 31000);
        QVERIFY(sends > 1);
        QVERIFY(!firstToken.isEmpty());
        QVERIFY(!changedToken);
    }

    // Disconnect invalidates the logical request. A delayed reply from the
    // former transport must not complete it or a later request.
    void resetDiscardsLateResponses() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        int sends = 0;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            return QString::number(++sends);
        });
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        QVERIFY(!router.request("host", {{"op", "list"}, {"path", "Models"}},
                                "account-scope", container).isEmpty());
        QTRY_COMPARE(sends, 1);
        router.reset();
        const auto current = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                            "account-scope", container);
        QVERIFY(!current.isEmpty());
        QTRY_COMPARE(sends, 2);
        const QJsonObject response{{"ok", true}, {"result", QJsonObject{
            {"ok", true}, {"container", container}, {"version", "directory-v1"},
            {"entries", QJsonArray{}}}}};
        router.receive(QStringLiteral("1"), response, QStringLiteral("remote"));
        QCOMPARE(replies.size(), 0);
        router.receive(QStringLiteral("2"), response, QStringLiteral("remote"));
        QCOMPARE(replies.size(), 1);
        QCOMPARE(replies.first()[0].toString(), current);
        QVERIFY(replies.first()[1].toJsonObject().value("ok").toBool());
    }

    // A silent host must still fail within the injected deadline. Its late
    // response cannot complete the request twice or poison the next request.
    void timeoutRetiresRequestAndAllowsAnother() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        RemoteContainerAccess *access = nullptr;
        int sends = 0;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            const auto id = QString::number(++sends);
            if (sends == 2) {
                const QJsonObject response{{"ok", true}, {"result", QJsonObject{
                    {"ok", true}, {"container", container}, {"version", "directory-v1"},
                    {"entries", QJsonArray{}}}}};
                QTimer::singleShot(0, &router,
                    [&, id, response] { access->receive(id, response, QStringLiteral("remote")); });
            }
            return id;
        }, nullptr, 100);
        access = &router;
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto first = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                          "account-scope", container);
        QVERIFY(!first.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1000);
        QCOMPARE(replies.first()[0].toString(), first);
        QCOMPARE(replies.first()[1].toJsonObject().value("error").toString(), QStringLiteral("host_request_timeout"));
        router.receive(QStringLiteral("1"), {{"ok", true}, {"pending", true}}, QStringLiteral("remote"));
        QCOMPARE(replies.size(), 1);
        const auto second = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                           "account-scope", container);
        QVERIFY(!second.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 2, 1000);
        QCOMPARE(replies.last()[0].toString(), second);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QTest::qWait(150);
        QCOMPARE(replies.size(), 2);
    }

    // An invalid deadline is rejected before any transport is invoked.
    void rejectsNonpositiveDeadline() {
        bool sent = false;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            sent = true; return QStringLiteral("unexpected");
        }, nullptr, 0);
        QVERIFY(router.request("host", {{"op", "list"}, {"path", "Models"}}, "account-scope",
                               QUuid::createUuid().toString(QUuid::WithoutBraces)).isEmpty());
        QVERIFY(!sent);
    }
};

QTEST_GUILESS_MAIN(RemoteContainerAccessTests)
#include "tst_remotecontaineraccess.moc"
