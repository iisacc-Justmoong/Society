#include "Shared/UninstallInventory.h"
#include "Shared/SocietyOwnedLocations.h"
#include "Shared/SocietyInventoryRecorder.h"
#include "Shared/SocietyPathComparison.h"

#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include "Shared/UninstallWindowsFiles.h"
#endif

namespace fs = std::filesystem;
using namespace society::uninstall;

namespace {
void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}
void write(const fs::path &path, const std::string &text) {
    std::ofstream output(path, std::ios::binary);
    output << text;
    check(bool(output), "Could not write test fixture");
}
}

int main() {
    try {
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        const fs::path root = fs::path(SOCIETY_TEST_DIRECTORY) / ("uninstaller-inventory-" + std::to_string(nonce));
        const auto privateData = root / "app-cache";
        const auto replacement = root / "replacement-cache";
        const auto sharedDrive = root / "shared.societycontainer";
        const auto personal = sharedDrive / "Files" / "personal.txt";
        const auto ledger = root / "ledger" / "inventory.json";
        fs::create_directories(privateData / "nested");
        fs::create_directories(replacement);
        fs::create_directories(personal.parent_path());
        fs::create_directories(ledger.parent_path());
        write(privateData / "nested" / "cache.txt", "Society cache");
        write(replacement / "replacement.txt", "replacement");
        write(personal, "personal data");
        const auto identity = OwnedIdentity{}.execute(privateData);
        check(identity.ok && !identity.missing && identity.value.directory && identity.value.path == privateData,
              "A concrete owned directory identity could not be inspected");
        check(OwnedIdentity{}.execute(root / "missing", true).missing,
              "A missing candidate was not reported distinctly");

        const auto prepared = root / "new-private" / "Uninstall";
        const auto initialDirectory = PrivateDirectory{}.execute(prepared);
        check(initialDirectory.ok && initialDirectory.created && fs::is_directory(prepared),
              "Could not safely prepare the private inventory directory");
        const auto existingDirectory = PrivateDirectory{}.execute(prepared);
        check(existingDirectory.ok && !existingDirectory.created,
              "An existing private directory was misreported as newly created");
        const auto redirectedParent = root / "redirected-parent";
        std::error_code setupError;
        fs::create_directory_symlink(sharedDrive, redirectedParent, setupError);
        if (!setupError) {
            check(!PrivateDirectory{}.execute(redirectedParent / "Uninstall").ok &&
                  !fs::exists(sharedDrive / "Uninstall"), "Inventory setup followed a redirected parent");
        }

#if defined(_WIN32)
        // Windows gives %LOCALAPPDATA% an inherited capability SID (S-1-15-3-*)
        // with full control. Reproduce that with an inherited Everyone ACE and
        // check that preparing the directory replaces it with a protected DACL
        // limited to the owner, SYSTEM and Administrators.
        const auto grantEveryone = [](const fs::path &path) {
            EXPLICIT_ACCESSW entry{};
            entry.grfAccessPermissions = GENERIC_ALL;
            entry.grfAccessMode = GRANT_ACCESS;
            entry.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
            entry.Trustee.TrusteeForm = TRUSTEE_IS_NAME;
            entry.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
            entry.Trustee.ptstrName = const_cast<LPWSTR>(L"Everyone");
            PACL acl = nullptr;
            if (::SetEntriesInAclW(1, &entry, nullptr, &acl) != ERROR_SUCCESS) return false;
            const auto status = ::SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
            ::LocalFree(acl);
            return status == ERROR_SUCCESS;
        };
        const auto aclState = [](const fs::path &path, bool &inherited, bool &everyone) {
            PACL dacl = nullptr; PSECURITY_DESCRIPTOR descriptor = nullptr;
            if (::GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                        nullptr, nullptr, &dacl, nullptr, &descriptor) != ERROR_SUCCESS) return false;
            SECURITY_DESCRIPTOR_CONTROL control = 0; DWORD revision = 0;
            inherited = true; everyone = false;
            if (::GetSecurityDescriptorControl(descriptor, &control, &revision))
                inherited = !(control & SE_DACL_PROTECTED);
            unsigned char world[SECURITY_MAX_SID_SIZE]{}; DWORD worldSize = sizeof(world);
            ::CreateWellKnownSid(WinWorldSid, nullptr, world, &worldSize);
            for (DWORD index = 0; dacl && index < dacl->AceCount; ++index) {
                void *raw = nullptr;
                if (!::GetAce(dacl, index, &raw) || !raw) continue;
                const auto *header = static_cast<const ACE_HEADER *>(raw);
                if (header->AceFlags & INHERITED_ACE) inherited = true;
                if (header->AceType == ACCESS_ALLOWED_ACE_TYPE &&
                    ::EqualSid(&static_cast<ACCESS_ALLOWED_ACE *>(raw)->SidStart, world)) everyone = true;
            }
            ::LocalFree(descriptor);
            return true;
        };
        const auto shared = root / "inherited-acl";
        const auto gated = shared / "society-lifecycle";
        fs::create_directories(gated);
        check(grantEveryone(shared), "Could not add an inherited Everyone ACE to the test parent");
        bool inherited = false, everyone = false;
        check(aclState(gated, inherited, everyone) && everyone,
              "The test directory did not inherit the Everyone ACE");
        const auto repaired = PrivateDirectory{}.execute(gated);
        check(repaired.ok && !repaired.created,
              "An owned directory with an inherited foreign ACE was rejected");
        check(aclState(gated, inherited, everyone) && !inherited && !everyone,
              "Preparing the directory did not replace the inherited ACE with a protected DACL");
        const auto child = gated / "active.lock";
        { std::ofstream lock(child); lock << "gate"; }
        check(aclState(child, inherited, everyone) && !everyone,
              "A file created in the prepared directory inherited a foreign ACE");
        HANDLE lockHandle = ::CreateFileW(child.c_str(), FILE_READ_ATTRIBUTES | READ_CONTROL,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        check(lockHandle != INVALID_HANDLE_VALUE && society::uninstall::windows::isPrivateOwnedHandle(lockHandle),
              "A file created in the prepared directory is not private");
        if (lockHandle != INVALID_HANDLE_VALUE) ::CloseHandle(lockHandle);
        const auto fresh = shared / "fresh-lifecycle";
        check(PrivateDirectory{}.execute(fresh).ok && aclState(fresh, inherited, everyone) && !inherited && !everyone,
              "A newly created private directory did not receive the protected DACL");
        std::error_code linkError;
        const auto redirectedLeaf = shared / "redirected-leaf";
        fs::create_directory_symlink(gated, redirectedLeaf, linkError);
        if (!linkError) {
            check(!PrivateDirectory{}.execute(redirectedLeaf).ok,
                  "A redirected private directory was accepted");
        }
#endif

        const auto home = root / "home";
        const auto appData = home / "Library" / "Application Support" / "iisacc" / "Society";
        const auto appCache = home / "Library" / "Caches" / "iisacc" / "Society";
        const auto genericCache = home / "Library" / "Caches";
        const auto genericConfig = home / "Library" / "Preferences";
        const auto layout = LocationPolicy{}.execute({DesktopPlatform::MacOS, home, appData, appCache,
                                                       genericCache, genericConfig});
        check(layout.ok && layout.ledger == appData / "Uninstall" / "inventory.json",
              "The app-owned inventory has no stable private location");
        bool hasData = false, hasUpdates = false;
        for (const auto &item : layout.candidates) {
            hasData = hasData || item.path == appData;
            hasUpdates = hasUpdates || item.path == genericCache / "iisacc" / "updates" / "society";
            check(item.path != home && item.path != genericCache &&
                  item.path != genericConfig / "iisacc" / "Society" / "storage.json",
                  "A shared or broad user directory became a deletion candidate");
        }
        check(hasData && hasUpdates, "Known Society app data and update cache were not inventoried");
        const auto sharedRoot = home / "custom-shared";
        check(sharedGroupProtection(DesktopPlatform::Linux, home, home / "share", sharedRoot) == std::vector<fs::path>{sharedRoot},
              "A custom shared group root was not protected as a whole");
        const auto sharedDefaults = sharedGroupProtection(DesktopPlatform::Linux, home, home / "share", {});
        check(std::find(sharedDefaults.begin(), sharedDefaults.end(), home / "share" / "iisacc" / "Society" / "Society.societycontainer") != sharedDefaults.end(),
              "The shared default Society drive was not protected");
        check(!LocationPolicy{}.execute({DesktopPlatform::MacOS, fs::path("/"), appData, appCache,
                                         genericCache, genericConfig}).ok,
              "A filesystem root was accepted as the user's home");
        check(pathsOverlap(root / "User-Drive", root / "user-drive" / "Files"),
              "A case alias bypassed shared-drive protection");

        std::mutex recorderMutex;
        const LocationInputs locationInputs{DesktopPlatform::MacOS, home, appData, appCache,
                                            genericCache, genericConfig};
        auto recorded = recordSocietyInventory({locationInputs, {sharedDrive}}, recorderMutex);
        check(recorded.ok && fs::exists(layout.ledger) && recorded.snapshot.owned.size() == 2,
              "Society did not record its prepared data and cache locations");
        recorded = recordSocietyInventory({locationInputs, {sharedDrive}}, recorderMutex);
        check(recorded.ok && recorded.snapshot.owned.size() == 2,
              "Recording the same Society locations was not idempotent");
        const auto agentSettings = genericConfig / "iisacc" / "Society" / "agent-runtime.json";
        fs::create_directories(agentSettings.parent_path());
        write(agentSettings, "{}");
        recorded = recordSocietyInventory({locationInputs, {sharedDrive}}, recorderMutex);
        check(recorded.ok && recorded.snapshot.owned.size() == 2 &&
                  std::find(recorded.unrecorded.begin(), recorded.unrecorded.end(), agentSettings) != recorded.unrecorded.end(),
              "A path with an app-like name was claimed without a creation record");
        recorded = recordSocietyInventory({locationInputs, {sharedDrive}, {agentSettings}}, recorderMutex);
        check(recorded.ok && recorded.snapshot.owned.size() == 3,
              "A creation-site verified Society settings file was not recorded");

        const auto selectedInsideData = appData / "user-drive.societycontainer";
        fs::create_directories(selectedInsideData / "Files");
        write(selectedInsideData / "Files" / "personal.txt", "personal data");
        recorded = recordSocietyInventory({locationInputs, {sharedDrive, selectedInsideData}}, recorderMutex);
        check(recorded.ok && std::none_of(recorded.snapshot.owned.begin(), recorded.snapshot.owned.end(),
                  [&](const auto &item) { return item.path == appData; }),
              "Selecting a drive inside application data did not revoke the parent");
        check(std::find(recorded.snapshot.protectedPaths.begin(), recorded.snapshot.protectedPaths.end(), selectedInsideData)
                  != recorded.snapshot.protectedPaths.end() && fs::exists(selectedInsideData / "Files" / "personal.txt"),
              "A selected personal drive was not protected");

        const auto previousHome = root / "previous-home";
        const auto previousData = previousHome / "data" / "Society";
        const auto previousCache = previousHome / "cache" / "Society";
        fs::create_directories(previousData);
        write(previousData / "personal.txt", "not proven to be Society data");
        const LocationInputs previousLocations{DesktopPlatform::Linux, previousHome, previousData, previousCache,
                                               previousHome / "cache", previousHome / "config"};
        std::mutex previousMutex;
        const auto previous = recordSocietyInventory({previousLocations, {}}, previousMutex);
        check(previous.ok && std::none_of(previous.snapshot.owned.begin(), previous.snapshot.owned.end(),
                  [&](const auto &item) { return item.path == previousData; }) &&
                  fs::exists(previousData / "personal.txt"),
              "An existing unproven directory was claimed merely because of its name");

        const std::vector<fs::path> allowed{privateData, replacement, sharedDrive, root};
        std::mutex processMutex;
        Inventory inventory(ledger, allowed, processMutex);
        auto result = inventory.execute({InventoryCommand::Operation::Protect, sharedDrive, "Shared Society drive"});
        check(result.ok, "Could not protect the shared drive");
        result = inventory.execute({InventoryCommand::Operation::RememberOwned, sharedDrive, "Must not be deleted"});
        check(!result.ok, "The shared drive was accepted as app-owned data");
        result = inventory.execute({InventoryCommand::Operation::RememberOwned, root, "Must not include the shared drive"});
        check(!result.ok, "An ancestor of the shared drive was accepted");
        result = inventory.execute({InventoryCommand::Operation::RememberOwned, privateData, "Society cache"});
        check(result.ok, "Could not record the app-owned cache");
        result = inventory.execute({InventoryCommand::Operation::RememberOwned, replacement, "Other Society cache"});
        check(result.ok, "Could not record the second app-owned cache");

        Inventory reopened(ledger, allowed, processMutex);
        result = reopened.execute({InventoryCommand::Operation::Read, {}, {}});
        check(result.ok && result.snapshot.owned.size() == 2 && result.snapshot.protectedPaths.size() == 1,
              "The inventory did not persist its owned and protected paths");

        Cleaner cleaner(allowed);
        auto erased = cleaner.execute({result.snapshot, false, true});
        check(!erased.ok && fs::exists(privateData / "nested" / "cache.txt"),
              "A preview or unconfirmed request deleted data");
        erased = cleaner.execute({result.snapshot, true, false});
        check(!erased.ok && fs::exists(privateData / "nested" / "cache.txt"),
              "Deletion proceeded while Society was not quiesced");

        const auto saved = root / "old-cache";
        fs::rename(replacement, saved);
        fs::create_directory(replacement);
        write(replacement / "user.txt", "new unrelated data");
        erased = cleaner.execute({result.snapshot, true, true});
        check(!erased.ok && fs::exists(replacement / "user.txt") && fs::exists(privateData / "nested" / "cache.txt"),
              "A replaced root was treated as the recorded Society directory");
        fs::rename(replacement, root / "user-replacement");
        fs::rename(saved, replacement);

        const auto safeLink = privateData / "outside-link";
        std::error_code ec;
        fs::create_directory_symlink(sharedDrive, safeLink, ec);
        auto current = reopened.execute({InventoryCommand::Operation::Read, {}, {}});
        check(current.ok, "Could not read the retained inventory");
        erased = cleaner.execute({current.snapshot, true, true});
        check(erased.ok, "Could not remove the verified app-owned directories");
        check(!fs::exists(privateData) && !fs::exists(replacement), "App-owned data remained after successful cleanup");
        check(fs::exists(root / "user-replacement" / "user.txt"), "Untracked replacement data was deleted");
        check(fs::exists(personal), "Personal data in the Society drive was deleted");
        check(cleaner.execute({current.snapshot, true, true}).ok, "Repeated cleanup was not idempotent");

        // A user can later select a drive inside an earlier private location.
        // The broad cleanup authority must be revoked before recording it.
        const auto formerPrivate = root / "former-private";
        const auto nestedDrive = formerPrivate / "user-drive";
        const auto secondLedger = root / "ledger" / "later-selection.json";
        fs::create_directories(nestedDrive / "Files");
        write(nestedDrive / "Files" / "keep.txt", "user data");
        Inventory later(secondLedger, {formerPrivate}, processMutex);
        check(later.execute({InventoryCommand::Operation::RememberOwned, formerPrivate, "Old app cache"}).ok,
              "Could not prepare the later-selection fixture");
        const auto protectedLater = later.execute({InventoryCommand::Operation::Protect, nestedDrive, "New shared drive"});
        check(protectedLater.ok && protectedLater.snapshot.owned.empty(),
              "Protecting a later drive did not revoke overlapping deletion authority");
        check(Cleaner({formerPrivate}).execute({protectedLater.snapshot, true, true}).ok &&
              fs::exists(nestedDrive / "Files" / "keep.txt"), "A later selected drive was not preserved");

        // Independent app processes may register distinct locations at once.
        // Their records must not overwrite one another.
        std::vector<fs::path> concurrentPaths;
        for (int index = 0; index < 4; ++index) {
            concurrentPaths.push_back(root / ("concurrent-" + std::to_string(index)));
            fs::create_directory(concurrentPaths.back());
        }
        const auto concurrentLedger = root / "ledger" / "concurrent.json";
        std::atomic<int> savedCount{0};
        std::vector<std::thread> writers;
        for (const auto &path : concurrentPaths) writers.emplace_back([&, path] {
            Inventory writer(concurrentLedger, concurrentPaths, processMutex);
            const auto savedRecord = writer.execute({InventoryCommand::Operation::RememberOwned, path, "Application cache"});
            if (savedRecord.ok) ++savedCount;
            else std::cerr << "Concurrent inventory writer: " << savedRecord.error << '\n';
        });
        for (auto &writer : writers) writer.join();
        const auto concurrent = Inventory(concurrentLedger, concurrentPaths, processMutex).execute({InventoryCommand::Operation::Read, {}, {}});
        check(savedCount == 4 && concurrent.ok && concurrent.snapshot.owned.size() == 4,
              "Concurrent inventory updates lost a recorded path");

#if !defined(_WIN32)
        const auto processLedger = root / "ledger" / "processes.json";
        std::vector<pid_t> children;
        for (const auto &path : concurrentPaths) {
            const auto child = ::fork();
            check(child >= 0, "Could not start an isolated inventory writer");
            if (child == 0) {
                std::mutex localMutex;
                Inventory writer(processLedger, concurrentPaths, localMutex);
                const auto savedRecord = writer.execute({InventoryCommand::Operation::RememberOwned, path, "Application cache"});
                _exit(savedRecord.ok ? 0 : 1);
            }
            children.push_back(child);
        }
        for (const auto child : children) {
            int status = 0;
            check(::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0,
                  "An independent inventory writer failed");
        }
        const auto acrossProcesses = Inventory(processLedger, concurrentPaths, processMutex)
            .execute({InventoryCommand::Operation::Read, {}, {}});
        check(acrossProcesses.ok && acrossProcesses.snapshot.owned.size() == concurrentPaths.size(),
              "Independent processes lost a recorded path");
#endif

        const auto redirected = root / "redirected-cache";
        fs::create_directory_symlink(sharedDrive, redirected, ec);
        if (!ec) {
            Inventory redirectedInventory(root / "ledger" / "redirected.json", {redirected}, processMutex);
            check(!redirectedInventory.execute({InventoryCommand::Operation::RememberOwned, redirected, "Cache"}).ok,
                  "A symbolic-link root was accepted as app-owned data");
        }

        write(ledger, "{\"schema\":1,\"owned\": [broken]");
        check(!reopened.execute({InventoryCommand::Operation::Read, {}, {}}).ok,
              "A corrupt inventory was accepted");

        std::cout << "UNINSTALL_INVENTORY_OK\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
