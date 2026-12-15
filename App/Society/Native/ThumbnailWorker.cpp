#include "ThumbnailWorker.h"
#include <iiFileProviderPresentation.h>
#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>
#if QT_CONFIG(process)
#include <QProcess>
#endif
#include <algorithm>
#include <filesystem>

namespace society::native {
namespace {
constexpr qsizetype MaximumOutput = 4 * 1024 * 1024;
constexpr std::size_t MaximumQueued = 65536;

QImage presentationPreview(const QString &path) {
    try {
        const auto record = iiFileProvider::native::Presentation::load(std::filesystem::path(path.toStdU16String()));
        if (!record || record->preview.kind == "information" || record->preview.bytes.size() > 2 * 1024 * 1024) return {};
        const auto &source = record->preview.bytes;
        QByteArray bytes(reinterpret_cast<const char *>(source.data()), qsizetype(source.size()));
        QBuffer buffer(&bytes); if (!buffer.open(QIODevice::ReadOnly)) return {};
        QImageReader reader(&buffer);
        const auto dimensions = reader.size();
        if (!dimensions.isValid() || dimensions.width() > 512 || dimensions.height() > 512) return {};
        return reader.read();
    } catch (...) { return {}; }
}
}

QByteArray decodeThumbnailPng(const QString &path) {
    const QFileInfo before(path);
    if (!QDir::isAbsolutePath(path) || !before.isFile() || before.isSymLink() || before.isJunction()
        || before.size() < 0 || before.size() > 64ll * 1024 * 1024) return {};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto dimensions = reader.size();
    if (!dimensions.isValid() || dimensions.width() > 16384 || dimensions.height() > 16384
        || qint64(dimensions.width()) * dimensions.height() > 32ll * 1024 * 1024) return {};
    auto image = presentationPreview(path);
    if (image.isNull()) {
        reader.setScaledSize(dimensions.scaled(QSize(400, 400), Qt::KeepAspectRatio));
        image = reader.read();
    }
    const QFileInfo after(path);
    if (image.isNull() || !after.isFile() || after.isSymLink() || after.isJunction()
        || before.size() != after.size() || before.lastModified() != after.lastModified()) return {};
    image = image.scaled(400, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
    QByteArray encoded; QBuffer buffer(&encoded);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG") || encoded.size() > MaximumOutput) return {};
    return encoded;
}

#if QT_CONFIG(process)
ThumbnailWorker::ThumbnailWorker(QString executable, Completion completion, QObject *parent)
    : QObject(parent), m_executable(std::move(executable)), m_completion(std::move(completion)) {}
ThumbnailWorker::~ThumbnailWorker() { cancel(); }

void ThumbnailWorker::enqueue(std::vector<Item> items) {
    for (auto &item : items) {
        if (m_queue.size() >= MaximumQueued) break;
        if (!item.first.empty() && !item.second.empty()) m_queue.push_back(std::move(item));
    }
    startNext();
}
void ThumbnailWorker::cancel() {
    ++m_epoch;
    m_queue.clear();
    if (m_process) m_process->kill();
}
void ThumbnailWorker::startNext() {
    if (m_process || m_queue.empty() || m_executable.isEmpty()) return;
    m_active = std::move(m_queue.front()); m_queue.pop_front(); m_activeEpoch = m_epoch;
    auto *process = new QProcess(this);
    m_process = process;
    process->setStandardErrorFile(QProcess::nullDevice());
    connect(process, &QProcess::started, this, [this, process] {
        if (process == m_process && m_activeEpoch != m_epoch) process->kill();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(process, false);
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this, process](int code, QProcess::ExitStatus status) { finish(process, status == QProcess::NormalExit && code == 0); });
    process->start(m_executable, {QStringLiteral("--thumbnail-worker"), QString::fromStdString(m_active.second)}, QIODevice::ReadOnly);
}
void ThumbnailWorker::finish(QProcess *process, bool successful) {
    if (m_process != process) return;
    m_process = nullptr;
    const auto id = std::move(m_active.first);
    const bool current = m_activeEpoch == m_epoch;
    const auto bytes = process->readAllStandardOutput();
    process->deleteLater();
    if (current && successful && !bytes.isEmpty() && bytes.size() <= MaximumOutput && m_completion) {
        QBuffer buffer; buffer.setData(bytes); buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "PNG");
        const auto dimensions = reader.size();
        if (dimensions.isValid() && dimensions.width() <= 400 && dimensions.height() <= 400) {
            const auto image = reader.read();
            if (!image.isNull()) {
                const QPointer<ThumbnailWorker> guard(this);
                m_completion(id, image);
                if (!guard) return;
            }
        }
    }
    startNext();
}
#endif
}
