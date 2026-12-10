#include "Society/Files/AppleModelSource.h"
#include "Society/Files/ModelImporter.h"
#include <iiSocietyContainer>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#import <Foundation/Foundation.h>

class AppleModelSourceTest : public QObject
{
    Q_OBJECT
private slots:
    void pickerUrlRemainsReadableUntilImportFinishes()
    {
        QTemporaryDir source(SOCIETY_TEST_DIRECTORY "/picker-source-XXXXXX.societycontainer");
        QTemporaryDir target(SOCIETY_TEST_DIRECTORY "/picker-target-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(target.path()));
        QFile file(source.filePath("선택한 모델.safetensors"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray payload("picked model bytes");
        const auto header = QJsonDocument(QJsonObject{{"tensor", QJsonObject{{"dtype", "U8"},
            {"shape", QJsonArray{payload.size()}}, {"data_offsets", QJsonArray{0, payload.size()}}}}})
            .toJson(QJsonDocument::Compact);
        QByteArray bytes(8, '\0'); qToLittleEndian(quint64(header.size()), bytes.data());
        bytes += header + payload;
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        ModelImportSource picked;
        @autoreleasepool {
            picked = appleModelSource([NSURL fileURLWithPath:file.fileName().toNSString()]);
        }
        ModelImporter importer;
        importer.setContainerPath(target.path());
        QSignalSpy done(&importer, &ModelImporter::finished);
        QVERIFY(importer.importSources({picked}));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 30000);
        QVERIFY2(importer.errorString().isEmpty(), qPrintable(importer.errorString()));
        QFile imported(target.filePath("Models/Other/선택한 모델.safetensors"));
        QVERIFY(imported.open(QIODevice::ReadOnly));
        QCOMPARE(imported.readAll(), bytes);
        QVERIFY(file.exists());
        QCOMPARE(QDir(target.filePath("Files")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name),
            QStringList{});
    }

    void importsWhileTheProviderGrantsAccess()
    {
        QTemporaryDir source(SOCIETY_TEST_DIRECTORY "/apple-source-XXXXXX.societycontainer");
        QTemporaryDir target(SOCIETY_TEST_DIRECTORY "/apple-drive-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(target.path()));
        const auto path = source.filePath("provider-file.tmp");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray header = R"({"layer.lora_A.weight":{"dtype":"F32","shape":[1,1],"data_offsets":[0,4]}})";
        QByteArray bytes(8, '\0');
        qToLittleEndian(quint64(header.size()), bytes.data());
        bytes += header + QByteArray(4, '\0');
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        NSItemProvider *provider = [NSItemProvider new];
        provider.suggestedName = @"mobile weights.safetensor";
        [provider registerFileRepresentationForTypeIdentifier:@"public.data"
            fileOptions:NSItemProviderFileOptionOpenInPlace visibility:NSItemProviderRepresentationVisibilityAll
            loadHandler:^NSProgress *(void (^completion)(NSURL *, BOOL, NSError *)) {
            completion([NSURL fileURLWithPath:path.toNSString()], YES, nil);
            return nil;
        }];
        ModelImporter importer;
        importer.setContainerPath(target.path());
        QSignalSpy done(&importer, &ModelImporter::finished);
        QVERIFY(importer.importSources({appleModelSource(provider)}));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 30000);
        QVERIFY2(importer.errorString().isEmpty(), qPrintable(importer.errorString()));
        QFile imported(target.filePath("Models/LoRA/mobile weights.safetensor"));
        QVERIFY(imported.open(QIODevice::ReadOnly));
        QCOMPARE(imported.readAll(), bytes);
        QVERIFY(file.exists());
        QCOMPARE(QDir(target.filePath("Files")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name),
            QStringList{});
    }

    void cancellationIgnoresALateProviderCallback()
    {
        QTemporaryDir target(SOCIETY_TEST_DIRECTORY "/apple-drive-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(target.path()));
        const auto initialModelFiles = QDir(target.filePath("Models")).entryList(QDir::Files | QDir::Hidden);
        auto requested = std::make_shared<std::atomic_bool>(false);
        __block void (^reply)(NSURL *, BOOL, NSError *) = nil;
        NSItemProvider *provider = [NSItemProvider new];
        provider.suggestedName = @"delayed.safetensors";
        [provider registerFileRepresentationForTypeIdentifier:@"public.data"
            fileOptions:NSItemProviderFileOptionOpenInPlace visibility:NSItemProviderRepresentationVisibilityAll
            loadHandler:^NSProgress *(void (^completion)(NSURL *, BOOL, NSError *)) {
            reply = [completion copy];
            requested->store(true);
            return [NSProgress progressWithTotalUnitCount:1];
        }];
        ModelImporter importer;
        importer.setContainerPath(target.path());
        QSignalSpy done(&importer, &ModelImporter::finished);
        QVERIFY(importer.importSources({appleModelSource(provider)}));
        QTRY_VERIFY(requested->load());
        importer.cancel();
        QTRY_COMPARE(done.size(), 1);
        QVERIFY(!importer.busy());
        QVERIFY(QDir(target.filePath("Models/Other")).isEmpty());
        QCOMPARE(QDir(target.filePath("Models")).entryList(QDir::Files | QDir::Hidden), initialModelFiles);
        QVERIFY(reply);
        reply(nil, NO, [NSError errorWithDomain:NSCocoaErrorDomain code:NSUserCancelledError userInfo:nil]);
        QTest::qWait(150);
        QCOMPARE(done.size(), 1);
        QVERIFY(QDir(target.filePath("Models/Other")).isEmpty());
        QCOMPARE(QDir(target.filePath("Models")).entryList(QDir::Files | QDir::Hidden), initialModelFiles);
    }
};

QTEST_GUILESS_MAIN(AppleModelSourceTest)
#include "tst_applemodelsource.moc"
