#include "Daemon/AccountRecordWatcher.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <cstddef>
#include <memory>

namespace {
// Reuse exactly the same storage to make the session replacement race
// deterministic. Each watcher is destroyed before a new QObject is created.
class WatcherSlot final {
public:
    explicit WatcherSlot(QString directory) : directory_(std::move(directory)) { replace(); }
    ~WatcherSlot() { if (current) std::destroy_at(current); }
    void replace() {
        if (current) std::destroy_at(current);
        current = std::construct_at(reinterpret_cast<AccountRecordWatcher *>(bytes_), directory_,
                                    [] { return QByteArray("revision"); }, nullptr);
    }
    AccountRecordWatcher *current = nullptr;
private:
    QString directory_;
    alignas(AccountRecordWatcher) std::byte bytes_[sizeof(AccountRecordWatcher)];
};
}

class AccountRecordReloadTests final : public QObject {
    Q_OBJECT
private slots:
    void selfWritesDoNotReloadButExternalWritesAndRemovalDo() {
        const auto root = qEnvironmentVariable("SOCIETY_TEST_OUTPUT_DIR");
        QVERIFY(QDir::isAbsolutePath(root));
        QTemporaryDir directory(QDir(root).filePath("account-own-record-XXXXXX"));
        QVERIFY(directory.isValid());
        QByteArray revision("original"), owned;
        AccountRecordWatcher watcher(directory.path(), [&] { return revision; }, nullptr,
            [&](const QByteArray &value) { return !value.isEmpty() && value == owned; });
        QSignalSpy changes(&watcher, &AccountRecordWatcher::revisionChanged);
        const auto change = [&](const QString &name) {
            QFile file(directory.filePath(name)); QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write("x"), qint64(1));
        };
        revision = owned = "self-write"; change("one");
        QTest::qWait(200); QCOMPARE(changes.size(), 0);
        revision = "external-write"; change("two");
        QTRY_COMPARE_WITH_TIMEOUT(changes.size(), 1, 3000);
        revision.clear(); change("three");
        QTRY_COMPARE_WITH_TIMEOUT(changes.size(), 2, 3000);
    }
    void staleReloadCannotActOnReplacementAtTheSameAddress() {
        const auto root = qEnvironmentVariable("SOCIETY_TEST_OUTPUT_DIR");
        QVERIFY(QDir::isAbsolutePath(root));
        QTemporaryDir directory(QDir(root).filePath("account-reload-XXXXXX"));
        QVERIFY(directory.isValid());
        QObject runtime;
        WatcherSlot slot(directory.path());
        const auto original = slot.current;
        int reloads = 0;
        const auto current = [&] { return slot.current; };
        const auto reload = [&] { ++reloads; slot.replace(); };
        QVERIFY(scheduleAccountRecordReload(&runtime, original, current, reload));
        QVERIFY(scheduleAccountRecordReload(&runtime, original, current, reload));
        QCoreApplication::processEvents();
        QCOMPARE(slot.current, original);
        QCOMPARE(reloads, 1);
        QVERIFY(scheduleAccountRecordReload(&runtime, slot.current, current, reload));
        QCoreApplication::processEvents();
        QCOMPARE(reloads, 2);
    }
};
QTEST_GUILESS_MAIN(AccountRecordReloadTests)
#include "account_record_reload.moc"
