#pragma once
#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QString>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#if QT_CONFIG(process)
class QProcess;
#endif

namespace society::native {
/// Decode one bounded, daemon-resolved image without changing the source or
/// its cache. The caller runs this operation in the disposable worker process.
[[nodiscard]] QByteArray decodeThumbnailPng(const QString &path);

// The process-backed worker is only part of platforms that can start a child.
// Mobile views use their existing cooperative, in-process thumbnail path.
#if QT_CONFIG(process)
/// Own one read-only decoder process and a bounded queue on the GUI thread.
/// Cancellation discards queued work and terminates the active decoder before
/// starting a newer request. The callback receives only current successful
/// results and must not assume the originating view is still alive.
class ThumbnailWorker final : public QObject {
public:
    using Item = std::pair<std::string, std::string>;
    using Completion = std::function<void(const std::string &, const QImage &)>;
    ThumbnailWorker(QString executable, Completion completion, QObject *parent = nullptr);
    ~ThumbnailWorker() override;
    void enqueue(std::vector<Item> items);
    void cancel();
private:
    void startNext();
    void finish(QProcess *process, bool successful);
    QString m_executable;
    Completion m_completion;
    std::deque<Item> m_queue;
    QProcess *m_process = nullptr;
    Item m_active;
    quint64 m_epoch = 0, m_activeEpoch = 0;
};
#endif
}
