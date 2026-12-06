#include <iiGUI/Host.h>
#include <iiSDKCore/Runtime/Execution.h>

#include <cstddef>
#include <cstdio>
#include <memory>
#include <new>

// A submission returned across iiGUI's binary boundary must fit the layout
// that the consumer compiled against. The stopped executor needs no window,
// service, network access or application lifetime.
struct GuardedSubmission final {
    alignas(ii::runtime::Submission) std::byte storage[sizeof(ii::runtime::Submission)];
    volatile unsigned char guard[32];
};
static_assert(offsetof(GuardedSubmission, guard) == sizeof(ii::runtime::Submission));

int main() {
    GuardedSubmission result{};
    for (auto &value : result.guard) value = 0xa5;
    ii::gui::UiExecutor executor;
    // Direct initialization deliberately places the returned value next to
    // the guard so an older, larger return ABI is detected deterministically.
    auto *submission = ::new (result.storage) ii::runtime::Submission(executor.post([] {}));
    bool intact = true;
    for (const auto &value : result.guard) intact = intact && value == 0xa5;
    const bool stopped = submission->error == ii::runtime::SubmitError::stopped;
    std::destroy_at(submission);
    if (!intact || !stopped) {
        std::fputs("iiGUI and iiSDKCore use incompatible submission layouts\n", stderr);
        return 1;
    }
    return 0;
}
