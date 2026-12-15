#include "Society/Native/NativeBackendConnection.h"
#include "Society/Native/NativeBackendConnector.h"
#include "Society/Native/NativeWindowsDaemon.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using ii::core::Value;
using society::native::BackendFrames;
using society::native::NativeBackendConnection;
using society::native::NativeBackendConnector;

static void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

static void until(ii::runtime::EventLoop &loop, const std::function<bool()> &ready) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!ready() && std::chrono::steady_clock::now() < deadline) {
        loop.poll();
        std::this_thread::sleep_for(2ms);
    }
    check(ready(), "native pipe event loop timed out");
}

struct PipeFixture final {
    std::string name;
    HANDLE pipe = INVALID_HANDLE_VALUE;
    static std::string nameFor(unsigned suffix) {
        return "iisacc-society-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(suffix);
    }
    explicit PipeFixture(unsigned suffix) : name(nameFor(suffix)) {
        const std::wstring full = L"\\\\.\\pipe\\" + std::wstring(name.begin(), name.end());
        pipe = CreateNamedPipeW(full.c_str(), PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
            1, 8192, 8192, 0, nullptr);
        check(pipe != INVALID_HANDLE_VALUE, "create isolated named pipe");
    }
    ~PipeFixture() { if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe); }
    void accept() {
        if (!ConnectNamedPipe(pipe, nullptr)) check(GetLastError() == ERROR_PIPE_CONNECTED, "accept named pipe");
    }
    bool tryAccept() {
        if (ConnectNamedPipe(pipe, nullptr)) return true;
        const auto error = GetLastError();
        check(error == ERROR_PIPE_CONNECTED || error == ERROR_PIPE_LISTENING, "accept retry pipe");
        return error == ERROR_PIPE_CONNECTED;
    }
    void write(const std::string &bytes) {
        DWORD written = 0;
        check(WriteFile(pipe, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
                  && written == bytes.size(), "write fixture pipe");
    }
    std::string read() {
        DWORD available = 0;
        check(PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr), "peek fixture pipe");
        if (!available) return {};
        std::string bytes(available, '\0');
        DWORD read = 0;
        check(ReadFile(pipe, bytes.data(), available, &read, nullptr), "read fixture pipe");
        bytes.resize(read);
        return bytes;
    }
    void disconnect() {
        check(DisconnectNamedPipe(pipe), "disconnect fixture pipe");
    }
};

static void exchangeAndReconnect() {
    ii::runtime::EventLoop loop;
    PipeFixture first(1);
    NativeBackendConnection client(loop);
    unsigned connects = 0, disconnects = 0;
    std::string error;
    std::vector<Value> messages;
    client.onConnected = [&] { ++connects; };
    client.onDisconnected = [&] { ++disconnects; error = "disconnected"; };
    client.onError = [&](std::string value) { error = std::move(value); };
    client.onMessage = [&](Value value) { messages.push_back(std::move(value)); };
    check(!client.connect("../remote"), "reject a nonlocal pipe name");
    check(bool(client.connect(first.name)), "connect to same-user pipe");
    first.accept();
    until(loop, [&] { return connects == 1 && client.connected(); });
    const auto frame = BackendFrames::encode(Value(Value::Object{{"type", Value("state")}}));
    check(bool(frame), "encode fixture response");
    first.write(frame->substr(0, 2));
    for (int i = 0; i < 20; ++i) { loop.poll(); std::this_thread::sleep_for(2ms); }
    check(messages.empty(), "partial frame must not be delivered");
    first.write(frame->substr(2));
    until(loop, [&] { return messages.size() == 1; });
    check(client.send(Value(Value::Object{{"id", Value("one")}, {"op", Value("snapshot")}})), "queue request");
    std::string received;
    until(loop, [&] { received += first.read(); return !received.empty(); });
    BackendFrames decoder;
    std::vector<Value> requests;
    check(decoder.feed(received, requests) && requests.size() == 1, "decode request");
    first.disconnect();
    until(loop, [&] { return disconnects == 1 && !client.connected(); });
    error.clear();
    PipeFixture second(2);
    check(bool(client.connect(second.name)), "reconnect to new pipe");
    second.accept();
    until(loop, [&] { return connects == 2 && client.connected(); });
    second.write(std::string(4, '\0'));
    until(loop, [&] { return !error.empty() && !client.connected(); });
    check(error.find("frame") != std::string::npos, "invalid frame must be rejected");
    check(disconnects == 2, "the specific frame error must follow the disconnection callback");
    client.close();
}

static void rejectUntrustedAndBoundWrites() {
    ii::runtime::EventLoop loop;
    PipeFixture rejectedPipe(3);
    bool sawProcess = false;
    NativeBackendConnection rejected(loop, [&](const auto &credentials) {
        sawProcess = credentials && credentials->process == GetCurrentProcessId();
        return false;
    });
    check(!rejected.connect(rejectedPipe.name), "reject a denied peer");
    check(sawProcess && !rejected.connected(), "peer verification must receive the server process");

    PipeFixture blockedPipe(4);
    NativeBackendConnection client(loop);
    check(bool(client.connect(blockedPipe.name)), "connect bounded-output fixture");
    blockedPipe.accept();
    until(loop, [&] { return client.connected(); });
    const Value large(Value::Object{{"payload", Value(std::string(512 * 1024, 'x'))}});
    const auto start = std::chrono::steady_clock::now();
    unsigned accepted = 0;
    for (int i = 0; i < 8; ++i) if (client.send(large)) ++accepted;
    check(accepted > 0 && accepted < 8, "blocked output must be bounded");
    check(std::chrono::steady_clock::now() - start < 2s, "blocked output must not hang the UI");
    client.close();
}

static void reconnectDuringError() {
    ii::runtime::EventLoop loop;
    PipeFixture first(11), second(12);
    NativeBackendConnection client(loop);
    unsigned connections = 0, errors = 0;
    client.onConnected = [&] { ++connections; };
    client.onError = [&](std::string) { ++errors; };
    client.onDisconnected = [&] { check(bool(client.connect(second.name)), "reconnect in disconnection callback"); };
    check(bool(client.connect(first.name)), "connect before callback reconnect");
    first.accept();
    until(loop, [&] { return connections == 1; });
    first.write(std::string(4, '\0'));
    bool accepted = false;
    until(loop, [&] {
        if (!accepted) accepted = second.tryAccept();
        return accepted && client.connected() && connections == 2;
    });
    check(errors == 0, "an old frame error must not be delivered to a new connection");
    client.close();
}

static void startAndRetry() {
    ii::runtime::EventLoop loop;
    NativeBackendConnection client(loop);
    std::unique_ptr<PipeFixture> server;
    unsigned launches = 0;
    NativeBackendConnector connector(loop, client, [&] {
        ++launches; server = std::make_unique<PipeFixture>(5); return true;
    });
    std::string error;
    connector.onError = [&](std::string value) { error = std::move(value); };
    connector.reconnect(PipeFixture::nameFor(5));
    check(launches == 1 && server, "start a missing backend once");
    bool accepted = false;
    until(loop, [&] {
        if (!accepted) accepted = server->tryAccept();
        return accepted && client.connected();
    });
    check(error.empty() && launches == 1, "connect after startup without another launch");
    connector.cancel();

    PipeFixture rejectedPipe(6);
    NativeBackendConnection rejected(loop, [](const auto &) { return false; });
    unsigned deniedLaunches = 0;
    NativeBackendConnector denied(loop, rejected, [&] { ++deniedLaunches; return true; });
    std::string deniedError;
    denied.onError = [&](std::string value) { deniedError = std::move(value); };
    denied.reconnect(rejectedPipe.name);
    check(!deniedError.empty() && deniedLaunches == 0, "a rejected peer must not trigger startup");

    NativeBackendConnection cancelledClient(loop);
    std::unique_ptr<PipeFixture> cancelledServer;
    NativeBackendConnector cancelled(loop, cancelledClient, [&] {
        cancelledServer = std::make_unique<PipeFixture>(7); return true;
    });
    cancelled.reconnect(PipeFixture::nameFor(7));
    check(bool(cancelledServer), "create delayed startup fixture");
    cancelled.cancel();
    const auto deadline = std::chrono::steady_clock::now() + 400ms;
    while (std::chrono::steady_clock::now() < deadline) { loop.poll(); std::this_thread::sleep_for(2ms); }
    check(!cancelledClient.connected(), "cancelled startup must not reconnect");

    NativeBackendConnection repeatedClient(loop);
    unsigned repeatedLaunches = 0;
    NativeBackendConnector repeated(loop, repeatedClient, [&] { ++repeatedLaunches; return true; });
    repeated.reconnect(PipeFixture::nameFor(9));
    repeated.reconnect(PipeFixture::nameFor(9));
    check(repeatedLaunches == 1, "repeated reconnects must not launch duplicate daemons");
    repeated.cancel();
}

static int childPipeServer(const std::string &eventName) {
    PipeFixture server(8);
    const std::wstring eventPath(eventName.begin(), eventName.end());
    const auto ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventPath.c_str());
    if (!ready) return 2;
    SetEvent(ready); CloseHandle(ready);
    const auto deadline = std::chrono::steady_clock::now() + 8s;
    while (!server.tryAccept() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(2ms);
    const auto frame = BackendFrames::encode(Value(Value::Object{{"type", Value("state")}}));
    if (!frame) return 3;
    server.write(*frame);
    while (std::chrono::steady_clock::now() < deadline) {
        if (!server.read().empty()) return 0;
        std::this_thread::sleep_for(2ms);
    }
    return 4;
}

static void crossProcessIdentity() {
    std::array<wchar_t, 32768> module{};
    const auto length = GetModuleFileNameW(nullptr, module.data(), static_cast<DWORD>(module.size()));
    check(length && length < module.size(), "locate cross-process fixture");
    const std::wstring executable(module.data(), length);
    const std::string eventName = "Local\\iisacc-native-pipe-ready-" + std::to_string(GetCurrentProcessId());
    const std::wstring eventPath(eventName.begin(), eventName.end());
    const auto ready = CreateEventW(nullptr, TRUE, FALSE, eventPath.c_str());
    check(ready != nullptr, "create cross-process readiness event");
    struct Child final {
        HANDLE ready, process = nullptr, thread = nullptr;
        ~Child() {
            if (process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
                TerminateProcess(process, 1); WaitForSingleObject(process, 5000);
            }
            if (thread) CloseHandle(thread);
            if (process) CloseHandle(process);
            if (ready) CloseHandle(ready);
        }
    } child{ready};
    auto command = L"\"" + executable + L"\" --pipe-server " + eventPath;
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    check(CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                         CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info), "start pipe server process");
    child.process = info.hProcess; child.thread = info.hThread;
    check(WaitForSingleObject(ready, 5000) == WAIT_OBJECT_0, "pipe server process ready");
    const auto pipeName = "iisacc-society-test-" + std::to_string(info.dwProcessId) + "-8";
    ii::runtime::EventLoop loop;
    bool verified = false;
    NativeBackendConnection client(loop, [&](const auto &credentials) {
        verified = credentials && credentials->process == info.dwProcessId;
        return verified;
    });
    std::vector<Value> messages;
    client.onMessage = [&](Value value) { messages.push_back(std::move(value)); };
    check(bool(client.connect(pipeName)), "connect to separate server process");
    until(loop, [&] { return client.connected(); });
    check(verified, "server PID must come from the actual pipe");
    until(loop, [&] { return !messages.empty(); });
    check(client.send(Value(Value::Object{{"id", Value("cross-process")}, {"op", Value("snapshot")}})),
          "send to separate server process");
    until(loop, [&] { return WaitForSingleObject(child.process, 0) == WAIT_OBJECT_0; });
    DWORD code = 1;
    check(GetExitCodeProcess(child.process, &code) && code == 0, "separate server completed the exchange");
    client.close();
}

struct Environment final {
    std::wstring name, previous;
    bool existed = false;
    explicit Environment(std::wstring key) : name(std::move(key)) {
        SetLastError(ERROR_SUCCESS);
        const auto size = GetEnvironmentVariableW(name.c_str(), nullptr, 0);
        existed = size || GetLastError() != ERROR_ENVVAR_NOT_FOUND;
        if (size) {
            previous.resize(size);
            const auto count = GetEnvironmentVariableW(name.c_str(), previous.data(), size);
            previous.resize(count);
        }
    }
    ~Environment() { SetEnvironmentVariableW(name.c_str(), existed ? previous.c_str() : nullptr); }
};

static void launchBundledFixture() {
    std::array<wchar_t, 32768> module{};
    const auto length = GetModuleFileNameW(nullptr, module.data(), static_cast<DWORD>(module.size()));
    check(length && length < module.size(), "locate test executable");
    const auto self = std::filesystem::canonical(std::filesystem::path(std::wstring(module.data(), length)));
    const std::filesystem::path resourceRoot(SOCIETY_NATIVE_LAUNCH_RESOURCES);
    check(resourceRoot.is_absolute(), "launch fixture resource root must be absolute");
    std::filesystem::create_directories(resourceRoot);
    const auto parent = std::filesystem::canonical(resourceRoot);
    const auto fixture = parent / (L"native-launch-test-한글 " + std::to_wstring(GetCurrentProcessId()));
    check(std::filesystem::create_directory(fixture), "create isolated launch fixture");
    check(std::filesystem::canonical(fixture).parent_path() == parent, "launch fixture stays inside resources");
    struct Cleanup final {
        std::filesystem::path path, parent;
        ~Cleanup() {
            std::error_code error;
            if (std::filesystem::canonical(path, error).parent_path() != parent || error) return;
            for (int i = 0; i < 40 && std::filesystem::exists(path); ++i) {
                std::filesystem::remove_all(path, error);
                if (!error) break;
                error.clear(); std::this_thread::sleep_for(50ms);
            }
        }
    } cleanup{fixture, parent};
    const auto daemon = fixture / L"SocietyDaemon.exe", marker = fixture / L"started.txt";
    std::filesystem::copy_file(self, daemon);
    Environment markerEnv(L"SOCIETY_NATIVE_LAUNCH_TEST_MARKER"), outputEnv(L"SOCIETY_TEST_OUTPUT_DIR"),
        brokerEnv(L"SOCIETY_LOCAL_BROKER_DIR"), skipEnv(L"SOCIETY_SKIP_DAEMON_AUTOSTART"),
        disableEnv(L"SOCIETY_DISABLE_BACKEND_AUTOSTART");
    SetEnvironmentVariableW(L"SOCIETY_NATIVE_LAUNCH_TEST_MARKER", marker.c_str());
    SetEnvironmentVariableW(L"SOCIETY_TEST_OUTPUT_DIR", fixture.c_str());
    SetEnvironmentVariableW(L"SOCIETY_LOCAL_BROKER_DIR", fixture.c_str());
    SetEnvironmentVariableW(L"SOCIETY_DISABLE_BACKEND_AUTOSTART", nullptr);
    SetEnvironmentVariableW(L"SOCIETY_SKIP_DAEMON_AUTOSTART", L"1");
    check(!society::native::startWindowsBackend(fixture), "disabled startup must not launch");
    SetEnvironmentVariableW(L"SOCIETY_SKIP_DAEMON_AUTOSTART", nullptr);
    check(!society::native::startWindowsBackend(fixture / L"missing"), "missing daemon must fail");
    check(society::native::startWindowsBackend(fixture), "launch bundled daemon fixture");
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!std::filesystem::exists(marker) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(10ms);
    check(std::filesystem::is_regular_file(marker), "daemon fixture must receive the sync argument");

    // The native Storage connection can start independently of the general
    // Qt client, so exercise the actual split product layout through this
    // launcher rather than only testing the shared path resolver.
    const auto appDirectory = fixture / L"Society.exe" / L"bin";
    const auto daemonDirectory = fixture / L"Daemon.exe" / L"bin";
    std::filesystem::create_directories(appDirectory);
    std::filesystem::create_directories(daemonDirectory);
    std::filesystem::copy_file(self, daemonDirectory / L"Daemon.exe");
    const auto siblingMarker = fixture / L"sibling-started.txt";
    SetEnvironmentVariableW(L"SOCIETY_NATIVE_LAUNCH_TEST_MARKER", siblingMarker.c_str());
    const auto unrelated = fixture / L"Other.exe" / L"bin";
    std::filesystem::create_directories(unrelated);
    check(!society::native::startWindowsBackend(unrelated), "unrelated product must not launch the sibling daemon");
    check(society::native::startWindowsBackend(appDirectory), "launch the separately packaged daemon fixture");
    const auto siblingDeadline = std::chrono::steady_clock::now() + 5s;
    while (!std::filesystem::exists(siblingMarker) && std::chrono::steady_clock::now() < siblingDeadline)
        std::this_thread::sleep_for(10ms);
    check(std::filesystem::is_regular_file(siblingMarker), "sibling daemon must receive the sync argument");
}

int main(int argc, char **argv) {
    if (argc == 3 && std::string(argv[1]) == "--pipe-server") {
        try { return childPipeServer(argv[2]); } catch (...) { return 5; }
    }
    if (argc == 2 && std::string(argv[1]) == "--sync") {
        std::array<wchar_t, 32768> marker{};
        const auto size = GetEnvironmentVariableW(L"SOCIETY_NATIVE_LAUNCH_TEST_MARKER", marker.data(), static_cast<DWORD>(marker.size()));
        if (!size || size >= marker.size()) return 2;
        const auto file = CreateFileW(marker.data(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return 3;
        DWORD written = 0;
        const auto ok = WriteFile(file, "sync", 4, &written, nullptr);
        CloseHandle(file);
        return ok && written == 4 ? 0 : 4;
    }
    try { exchangeAndReconnect(); rejectUntrustedAndBoundWrites(); reconnectDuringError(); startAndRetry(); crossProcessIdentity(); launchBundledFixture(); return 0; }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
