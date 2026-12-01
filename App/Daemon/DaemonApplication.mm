#include "DaemonApplication.h"

bool DaemonApplication::notify(QObject *receiver, QEvent *event) {
    // QCoreApplication uses the Unix dispatcher in this headless process. A
    // per-event pool gives Foundation's temporary bridge objects a bounded
    // lifetime on both the main event loop and Qt worker event-loop threads.
    @autoreleasepool {
        return QCoreApplication::notify(receiver, event);
    }
}
