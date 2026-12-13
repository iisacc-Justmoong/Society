#include "Society/Native/ThumbnailWorker.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <functional>
#include <iostream>

namespace {
bool waitFor(const std::function<bool()> &condition, int milliseconds = 5000) {
    QElapsedTimer timer; timer.start();
    while (!condition() && timer.elapsed() < milliseconds) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return condition();
}
bool writeFile(const QString &path, const QByteArray &data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

// A real PNG reader consumes the first bytes, then blocks before a later read.
// The device never returns an artificial short read: a released control can
// finish decoding, while the marker proves cancellation happens inside read().
class GatedPngInput final : public QBuffer {
public:
    GatedPngInput(QByteArray *data, QString marker, QString release)
        : QBuffer(data), marker_(std::move(marker)), release_(std::move(release)) {}
protected:
    qint64 readData(char *data, qint64 maximum) override {
        if (!released_ && delivered_ > 0 && (delivered_ >= 64 || maximum > 64 - delivered_)) {
            if (!writeFile(marker_, QByteArray::number(delivered_))) return -1;
            while (!QFile::exists(release_)) QThread::msleep(10);
            released_ = true;
        }
        const auto count = QBuffer::readData(data, maximum);
        if (count > 0) delivered_ += count;
        return count;
    }
private:
    QString marker_;
    QString release_;
    qint64 delivered_ = 0;
    bool released_ = false;
};

int child(const QString &path) {
    if (path.endsWith(QStringLiteral("/slow"))) {
        if (!writeFile(path + ".started", "started")) return 1;
        QThread::sleep(20);
        (void)writeFile(path + ".finished", "finished");
        return 0;
    }
    if (path.endsWith(QStringLiteral(".png"))) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return 1;
        auto bytes = file.readAll();
        GatedPngInput input(&bytes, path + ".decoding", path + ".release");
        if (!input.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) return 1;
        QImageReader reader(&input, "png");
        const auto image = reader.read();
        if (image.isNull()) {
            (void)writeFile(path + ".error", reader.errorString().toUtf8());
            return 1;
        }
        (void)writeFile(path + ".finished", "decoder returned");
        QByteArray output; QBuffer buffer(&output); buffer.open(QIODevice::WriteOnly);
        if (!image.scaled(400, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(&buffer, "PNG")) return 1;
        return std::fwrite(output.constData(), 1, size_t(output.size()), stdout) == size_t(output.size()) ? 0 : 1;
    }
    QImage image(2, 2, QImage::Format_RGBA8888); image.fill(Qt::red);
    QByteArray bytes; QBuffer buffer(&bytes); buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG")) return 1;
    return std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout) == size_t(bytes.size()) ? 0 : 1;
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
    if (arguments.size() == 3 && arguments[1] == "--thumbnail-worker") return child(arguments[2]);
    // CTest owns and cleans this workspace under resources/.state. The build
    // directory contains generated outputs, never input images for an app run.
    const auto fixtureRoot = qEnvironmentVariable("SOCIETY_TEST_OUTPUT_DIR");
    if (!QDir::isAbsolutePath(fixtureRoot) || !QDir(fixtureRoot).exists()) return 1;
    QTemporaryDir temporary(QDir(fixtureRoot).filePath(QStringLiteral("thumbnail-XXXXXX")));
    if (!temporary.isValid()) return 1;
    const auto slow = temporary.filePath("slow"), fast = temporary.filePath("fast");
    QStringList completed;
    society::native::ThumbnailWorker worker(QCoreApplication::applicationFilePath(),
        [&](const std::string &id, const QImage &image) {
            if (!image.isNull()) completed.append(QString::fromStdString(id));
        });
    worker.enqueue({{"slow", slow.toStdString()}});
    if (!waitFor([&] { return QFile::exists(slow + ".started"); })) {
        std::cerr << "The slow decoder did not start.\n"; return 1;
    }
    QElapsedTimer timer; timer.start();
    worker.cancel();
    worker.enqueue({{"fast", fast.toStdString()}});
    if (!waitFor([&] { return completed.contains("fast"); }) || timer.elapsed() >= 5000
        || completed.contains("slow") || QFile::exists(slow + ".finished")) {
        std::cerr << "Cancelling an active decode did not stop it before the next request.\n"; return 1;
    }
    QImage source(1200, 600, QImage::Format_RGB32); source.fill(Qt::blue);
    const auto imagePath = temporary.filePath("image.png");
    if (!source.save(imagePath)) return 1;
    const auto encoded = society::native::decodeThumbnailPng(imagePath);
    const auto result = QImage::fromData(encoded, "PNG");
    if (result.isNull() || result.width() > 400 || result.height() > 400) {
        std::cerr << "The read-only thumbnail decoder did not produce a bounded image.\n"; return 1;
    }
    const auto controlPath = temporary.filePath("control.png");
    if (!QFile::copy(imagePath, controlPath)) return 1;
    worker.enqueue({{"released-decoder", controlPath.toStdString()}});
    if (!waitFor([&] { return QFile::exists(controlPath + ".decoding"); })) {
        std::cerr << "The control PNG decoder did not reach the gated image read.\n"; return 1;
    }
    if (!writeFile(controlPath + ".release", "continue")) return 1;
    if (!waitFor([&] { return completed.contains("released-decoder") || QFile::exists(controlPath + ".error"); })
        || !completed.contains("released-decoder") || !QFile::exists(controlPath + ".finished")) {
        QFile error(controlPath + ".error"); error.open(QIODevice::ReadOnly);
        std::cerr << "The gated PNG decoder did not finish after its input was released: "
                  << error.readAll().constData() << "\n"; return 1;
    }
    worker.enqueue({{"real-decoder", imagePath.toStdString()}});
    if (!waitFor([&] { return QFile::exists(imagePath + ".decoding"); })) {
        std::cerr << "The PNG decoder did not reach the gated image read.\n"; return 1;
    }
    timer.restart(); worker.cancel();
    worker.enqueue({{"after-real-decoder", fast.toStdString()}});
    if (!waitFor([&] { return completed.contains("after-real-decoder"); }) || timer.elapsed() >= 5000
        || completed.contains("real-decoder") || QFile::exists(imagePath + ".finished")) {
        std::cerr << "The active PNG decoder was not terminated before the next request.\n"; return 1;
    }
    return 0;
}
