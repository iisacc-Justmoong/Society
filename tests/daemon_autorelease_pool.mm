#include "Daemon/DaemonApplication.h"
#include "Daemon/RecentBackend.h"
#include "Shared/AutoreleasePool.h"
#include "Society/Services/SyncOwnership.h"

#include <QEvent>
#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QRunnable>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>
#include <iiSocietyContainer>
#import <Foundation/Foundation.h>

#include <atomic>
#include <iostream>
#include <memory>
#include <thread>

// A probe observes object lifetime without reading another process's heap.
// Its counter outlives every autorelease pool used by the fixture.
@interface SocietyLifetimeProbe : NSObject {
    std::atomic<int> *counter_;
}
- (id)initWithCounter:(std::atomic<int> *)counter;
@end
@implementation SocietyLifetimeProbe
- (id)initWithCounter:(std::atomic<int> *)counter {
    if ((self = [super init])) counter_ = counter;
    return self;
}
- (void)dealloc {
    counter_->fetch_add(1, std::memory_order_relaxed);
    [super dealloc];
}
@end

class Receiver final : public QObject {
public:
    explicit Receiver(std::atomic<int> &counter) : counter_(counter) {}
    bool event(QEvent *event) override {
        if (event->type() != QEvent::User) return QObject::event(event);
        (void)QFileInfo(QStringLiteral("/tmp")).isSymLink();
        [[[SocietyLifetimeProbe alloc] initWithCounter:&counter_] autorelease];
        return true;
    }
private:
    std::atomic<int> &counter_;
};

class Worker final : public QThread {
public:
    explicit Worker(std::atomic<int> &counter) : counter_(counter) {}
    bool drainedBeforeOuterPool = false;
    void run() override {
        @autoreleasepool {
            Receiver receiver(counter_);
            for (int i = 0; i < 256; ++i) {
                QEvent event(QEvent::User);
                QCoreApplication::sendEvent(&receiver, &event);
            }
            drainedBeforeOuterPool = counter_.load(std::memory_order_relaxed) == 256;
        }
    }
private:
    std::atomic<int> &counter_;
};

// Exercise the actual 250 ms ownership-validation worker against an isolated
// container. The validator's object must die while the daemon stays alive.
bool validationWorkerDrains() {
    QTemporaryDir root(QString::fromUtf8(SOCIETY_TEST_DIRECTORY) +
                       QStringLiteral("/autorelease-validation-XXXXXX.societycontainer"));
    if (!root.isValid() || !iiSocietyContainer::SocietyDrive::create(root.path())) return false;
    qputenv("SOCIETY_CONTAINER_PATH", root.path().toUtf8());
    const auto released = std::make_shared<std::atomic<int>>(0);
    SyncOwnership owner(root.filePath(QStringLiteral(".society-runtime/sync")), true, nullptr,
        [released](const QString &) {
            [[[SocietyLifetimeProbe alloc] initWithCounter:released.get()] autorelease];
            return true;
        });
    if (!owner.start()) return false;
    QElapsedTimer deadline; deadline.start();
    while (released->load(std::memory_order_relaxed) < 2 && deadline.elapsed() < 5000) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    owner.stop();
    return released->load(std::memory_order_relaxed) >= 2;
}

// Recent runs on the reusable Qt thread pool, outside notify(). Its injected
// scan does no I/O and must release temporary Objective-C objects per task.
bool recentWorkerDrains() {
    const auto released = std::make_shared<std::atomic<int>>(0);
    RecentBackend recent(nullptr, [released](const QString &, const QVector<society::recent::Activity> &, int) {
        [[[SocietyLifetimeProbe alloc] initWithCounter:released.get()] autorelease];
        return society::recent::Snapshot{};
    });
    recent.selectContainer(QDir::tempPath());
    recent.activate();
    QElapsedTimer deadline; deadline.start();
    while (released->load(std::memory_order_relaxed) == 0 && deadline.elapsed() < 3000) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return released->load(std::memory_order_relaxed) > 0;
}

int main(int argc, char **argv) {
    std::atomic<int> mainReleased{0}, workerReleased{0}, nativeReleased{0}, pooledReleased{0};
    @autoreleasepool {
        DaemonApplication app(argc, argv);
        Receiver receiver(mainReleased);
        for (int i = 0; i < 256; ++i) {
            QEvent event(QEvent::User);
            QCoreApplication::sendEvent(&receiver, &event);
        }
        const bool mainDrained = mainReleased.load(std::memory_order_relaxed) == 256;
        Worker worker(workerReleased);
        worker.start();
        worker.wait();
        bool nativeDrained = false;
        std::thread native([&] {
            @autoreleasepool {
                for (int i = 0; i < 256; ++i) society::withAutoreleasePool([&] {
                    (void)QFileInfo(QStringLiteral("/tmp")).isSymLink();
                    [[[SocietyLifetimeProbe alloc] initWithCounter:&nativeReleased] autorelease];
                });
                nativeDrained = nativeReleased.load(std::memory_order_relaxed) == 256;
            }
        });
        native.join();
        std::atomic_bool pooledDrained{false};
        QThreadPool pool;
        pool.setMaxThreadCount(1);
        pool.start(QRunnable::create([&] {
            @autoreleasepool {
                int sum = 0;
                for (int i = 0; i < 256; ++i) sum += society::withAutoreleasePoolValue([&] {
                    [[[SocietyLifetimeProbe alloc] initWithCounter:&pooledReleased] autorelease];
                    return 1;
                });
                pooledDrained.store(sum == 256 && pooledReleased.load(std::memory_order_relaxed) == 256);
            }
        }));
        pool.waitForDone();
        if (!mainDrained || !worker.drainedBeforeOuterPool || !nativeDrained || !pooledDrained ||
            !validationWorkerDrains() || !recentWorkerDrains()) {
            std::cerr << "Daemon event or native-worker callbacks retain autoreleased objects\n";
            return 1;
        }
    }
    std::cout << "DAEMON_AUTORELEASE_POOL_OK\n";
    return 0;
}
