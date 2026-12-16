# Society

The [historical Windows build record](docs/WindowsBuildAndRun.md) describes an older Qt/LVRS source revision. Current update requirements are in the [update policy](docs/UpdatePolicy.md).

The current macOS arm64 release is Society 0.1.5, built with LVUI and iiGUI.
The shared title bar switches between the Apps catalogue and a Storage file
view in the same window. Apps presents products detected on this device and
available install or open actions. Storage uses the selected Society container
and the existing native file-service boundary; its current capabilities and
migration limits are described in the [main window contract](docs/AppsMainWindow.md)
and [native Storage documentation](docs/NativeStorageView.md). The account
entry opens the existing iiAccountManager sign-in, sign-up and verification
sheet; an authenticated session is shared with Society's local license broker.
Signing in does not itself grant a product license. The earlier 1.0-oriented
features described below remain source and historical documentation; the new
Storage view does not yet expose all of those features.

On Apple silicon macOS, Society can download a catalogued `iiapp1` application
image, verify its digest, Developer ID bundle identity and update capability,
and publish it into the private `~/Applications/iisacc` directory. Product and
Society updates prepare an application-tree delta and use a separate worker,
cooperative launch locks and a durable recovery record to verify and exchange
the app after it exits. The production service publishes signed app images and
version-specific deltas. A Mac running Society 0.1.4 retrieved and applied the
0.1.5 delta through its Apps view; the resulting bundle matched the published
image and passed signing, notarization and Gatekeeper checks. The existing
separate worker on that Mac remains at 0.1.0 and was rejected by Gatekeeper as
unnotarized; the public 0.1.5 ZIP contains a notarized 0.1.5 worker. Windows
and Linux in-app management are outside this verification. See the
[Society-managed app installation and incremental update contract](docs/AppsMainWindow.md#society가-직접-관리하는-앱-설치와-업데이트).

All iisacc products use the same `.societycontainer` storage contract across
platforms. Society discovers and adopts their shared logical disks, keeping
paths, identities and original files. Desktop discovery uses the suite storage
root, including Windows/Linux user data and configured shared deployments. See
[shared logical storage](docs/SharedLogicalStorage.md).

File import, file actions and Helper storage use iiFileProvider managed originals
and revision history. Dashboard search supports indexed metadata and semantic
directories; file information exposes the working identity, RAW original and
work session. See [managed storage](docs/ManagedStorage.md).

Addressed files and projects can carry semantic metadata and directed relations.
Verified relocations preserve those meanings and update their current addresses.
Projects retain their own semantics inside the `.iiproject` package; other
addresses use container-owned objects. The local desktop MCP exposes revisioned
reads and writes. See [semantic relations](docs/SemanticRelations.md) for
ownership, address changes and incomplete reverse lookups.

Society connects existing Files storage to the system file manager: a signed FSKit volume on macOS 26+, an identity-checked Dokan 2 removable drive on Windows, and a verified DocumentsProvider root on Android. Startup and Reconnect preserve the source directory and shared storage configuration. See [system drive behavior](docs/SystemDrive.md) and [Finder setup](docs/FinderDrive.md).

`Files/`  does not provide default files or folders. `Documents` , `Audios` , `3D objects`  are also standard user folders and do not apply automatic creation, recovery, or name reservation. One-time cleanup of existing empty default folders and preservation of user content follow [Files management documentation](docs/Files.md).

App icons are generated per platform in `resources/Appicon/Artboard 1.png` . macOS · iOS · Android · Windows · Linux · WebAssembly  packaging and Qt  runtime are connected, and regeneration, specification, and verification methods are in [app icons documentation](resources/Appicon/README.md).

The previous QML main window and Preferences design below describes the earlier
1.0-oriented shell; the current desktop entry point uses `AppsMain.lvui` instead.

Use the matching installed LVRS package and point `LVRS_DIR` to its `lib/cmake/LVRS` directory. On this macOS workspace the package is under `~/.local/SDK/LVRS/platforms/macos`.

Android uses an LVRS package built for the same Qt/NDK and ABI, supplied to `tools/build_android.py` with `--lvrs`. A project-local package may be staged under `resources/dependencies/android/<abi>/LVRS`. Updating only the desktop package does not update mobile builds; device verification is a separate step.

Login recovery information and pairing authentication, device history, and auto-connect settings are encrypted and stored in the [group container](docs/GroupState.md), including mobile.

The login and sign-up screens owned by the iiAccountManager SDK are called from desktop, iPhone, and Android. From the common account screen, log in directly with the iisacc.com email and password. Sessions are kept in the app owner's secure storage to automatically recover from the next execution and update the entire account object. Passwords are not stored, and recovery is disabled upon logout, server expiration, or revocation. Refer to the [account connection contract](docs/Account.md).

Search for iisacc devices of the same Society account via BLE and LAN, verify the certificate issued by the account server, and add to the automatic queue and connect. Other desktops, mobile phones, and tablets connect to one desktop host in sequence, and failed devices are automatically retried. BLE exchanges small connection information, and files are transmitted via Wi-Fi/LAN TCP /TLS. Apple Bonjour and Android NSD discovery are also maintained. If [self-hosted web server and NAS](docs/SelfHosting.md)are set up, devices of the same account can be connected over the internet, and the entire container is synchronized. Refer to [automatic connection contract](docs/AutomaticPairing.md)and [manual invitation QR procedure](docs/Pairing.md).

<a id="iisacc-계정"></a>

## Cloud Files

The per-account Society Cloud Files allowance is discontinued. The former
cloud-storage navigation and uploads have been removed; local Society drives
remain available. Existing cloud files are not deleted by this change; recovery requires a
compatible service. See [CloudFiles.md](docs/CloudFiles.md) for the source and deployment boundary.

## iisacc account

A common LVRS account screen is provided for all Society platforms. Log in directly with just email and password from the desktop top account icon or the mobile Sign in button. The account panel, Devices, and iiSocietyHelper share the same iiAccountManager object. Independent limits of PC 2 desktops, 2 tablets, and 2 mobiles are used, and no relay address is required for login. Refer to the [authentication flow, device identification, and verification scope](docs/Account.md).

On desktop, the [Figma dashboard](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=18-14) is placed as `SocietyView` in the `content` slot of `LV.ApplicationWindow`. The header uses the [nine-item LVUI navigation](docs/NativeNavigation.md) and ends with the account Avatar. Tasks opens the existing Tools view, Library opens Storage, Space opens the native [discovery view and session agent](docs/GraphNodes.md#space-discovery-view), and Apps opens the All apps catalogue. Service, Community and Learning report that their services are not connected. Open **Tools** also from the View menu or with Command+2 on macOS / Ctrl+2 on other desktop platforms. **Tools** provides the [model addition/subtraction merge tool](docs/ModelMerge.md) based on iiLocalDiffusion; base and additional checkpoints/LoRA are selected from the dropdown and context menu in the container's `Models/`. It provides weights, output, cache, the Python environment, and configuration validation. Device navigation can still browse files on connected devices. The Environment segment returns to Workspace; the existing [Environment views](docs/Environment.md) provide Overview, Devices, Apps, and four app collections, and Hosting opens its hosting information. The device-pairing modal opens through Environment → Devices → Add device. Merge settings, the current folder, and prompts persist when switching tabs. Actual recent files and generation history, screen composition, and the scope of behavior are documented in the [Dashboard documentation](docs/Dashboard.md). The Storage sidebar has four groups: My storage, Other devices, Guild, and Organization. Actual device lists, per-account browsing objects, empty states, and scrolling behavior are documented in the [Storage navigation documentation](docs/StorageNavigation.md). Storage → Photos [connects bidirectionally to the device photo library](docs/Photos.md) and provides photo and video aliases, directly saved previews, and authenticated original transfers.

App title, drive home, and path display, and the OS drive display name are `Society`. iiSocietyContainer 0.9.1 reads existing drives with previous names while maintaining UUID and files. Re-registering the original at macOS updates the display name of the same File Provider domain. `Society.Drive` validates app title, home, and path display.

If Finder's `~/Library/CloudStorage/` replica or the interior of existing Society container is selected as the container original, an error is displayed and the original and common storage settings are maintained. This validation is applied to the creation/opening boundary of iiSocietyContainer and is also passed to Helper consumer apps. `Society.Drive`'s `rejectsPublicFilesAsANewContainer` validates that no new area or manifest is created even if `Files/` is incorrectly selected.

iiSocietyHelper   0.4.0's `societyHelper.fileSystem` provides Society original's 9 areas as general file system paths. SDK iiSocietyContainer   0.8.0 is reused so iOS build tools configure Helper after Container installation and specify Container packages of the same ABI. `Society.IosBuildContract` validates this sequence and package path. File access itself and iOS signature and runtime permission verification are separated.

[SocietyDaemon](docs/SocietyDaemon.md)is a service that receives and holds Helper's data independently of the host window. The host's `societyInbox` object receives cumulative data and new data after re-execution. macOS login service registration, storage guarantee, and platform scope follow separate documentation.

When the app starts, iiSocietyHelper   0.3.1's `Helper` is run as `com.iisacc.society`. It observes execution instances bidirectionally with other Helpers on the same device, shares foreground and background states, and unregisters itself when the app ends. QML provides `societyHelper.observedApplications` and observation events. This state is recorded on the device's local location, separated from Society drive content. `SocietyRuntime` retries start failure and, when iOS stops, cleans up the connection and restores Helper, receiver, and inbox together. Detailed features and validation scope follow [iOS implementation document](docs/iOS.md).

`Society.Dependencies` validates bidirectional discovery between the actual app executable and the test Helper. `SOCIETY_HELPER_DIRECTORY` and repository settings are isolated by test-specific `build/` paths. SDK   0.3.1 installation paths are specified as `iiSocietyHelper_DIR`. The current Workspace validation is `SDK/iiSocietyHelper/build/install/lib/cmake/iiSocietyHelper`.

Society creates `Society.societycontainer` as a native directory package under the selected existing parent. Opening, creation, file operations and maintenance require that package boundary. Legacy disk images are rejected by the app; the separate low-level migration API is available only for explicitly requested maintenance.

A signed-in desktop can browse the nine logical sections of the account-registered host from Devices and save selected remote files into its own Files section. The first host is registered only after the account service confirms that no host is registered; an independent local container is preserved. Society uses account-bound discovery and authenticated TLS or its configured account relay. Concurrent destination creation is protected by iiSocietyHelper 0.12.1 exclusive publication. Direct remote editing and physical verification of the current build remain outstanding. See [automatic pairing](docs/AutomaticPairing.md).

The `Society.Drive` test checks whether the UUID of the common repository matches after container selection and whether the new controller reopens the same drive. Configuration files are separated by `build/` temporary paths per test.

It is a Society drive navigation app using Qt Quick and LVRS. It creates or reopens a Society directory with nine sections and connects its public Files contents to the platform file manager. The default window size is 1120 × 720, and the minimum size is 360 × 320.

<a id="컨테이너-탐색"></a>

## Container navigation

If the container settings are missing or the saved path cannot be opened, LVRS provides a role for the container and a file dialog for creating a new disk and assigning an existing disk in the onboarding screen. If verification succeeds, it remembers the location and enters the dashboard. On mobile, it must complete synchronization with the host verified by the account and the current connection before entering, and if the connection is unavailable, it provides login, nearby hosts, and server settings. It can also reattempt the saved location after reconnecting the external storage. [Onboarding behavior and verification](docs/Onboarding.md)are referenced.

In `Create a new disk…`, select the parent folder for a new `Society.societycontainer` directory package. Existing files in the parent folder are preserved. The package is the authoritative store, and the installed desktop adapter mounts its `Files/` contents. Existing-container selection accepts valid `.societycontainer` packages and rejects bare directories and legacy disk images. `--container <absolute path>` explicitly opens a valid package. Platform connections and prerequisites are described in [SystemDrive.md](docs/SystemDrive.md).

The start screen displays Asset Library, Deleted, Files, Forked, Generation History, Photos, Models, Published, Thinking Space. Clicking an area moves to the file grid. A wide window also displays the area sidebar. Navigate using folder double-click, Enter, `Up`, path button, and drive root button, and open files with the default connection app. Navigation outside the container or to an unclassified root folder is denied.

Generation History displays all completed generated images from all apps as a single list. Image files are automatically saved directly below the area without creating app-specific or task-specific folders. This screen displays only PNG · JPEG · WebP and does not allow subfolder navigation. Since generated images are not Assets, they are not added to the Asset Library merely by generation. Queue and execution status are managed in each app's memory and are not saved to Society. Generated data that requires file paths, such as task materials and cache used outside Society, is cleaned up after use. Generated data permanently saved to Society is only the completed image file. In `Society.Drive`, image filtering and denial of subfolder navigation are verified for both desktop and mobile widths. If the path and filter change, FolderListModel is regenerated together to ensure no asynchronous list from the previous area remains. `Society.Gui` also checks for recursive switching between the image list and the regular folder list. No separate trash, publish, or archive policies are assigned to other areas.

On macOS 26 and later, a directory-based Society store connects through FSKit as a Society volume. The app confirms the actual `societyfs` mount before reporting a mounted drive, and `Open in Finder` opens its public Files root. The selected package and UUID are preserved across reconnect and restart. Windows uses a Dokan removable volume; Android uses a verified DocumentsProvider root in system Files. Mobile managed storage also uses a `.societycontainer` package. The application does not automatically recover or reopen past disk images. Container synchronization within authenticated Society is handled by iiSocietyHelper Sync.

<a id="모델-파일-드래그-앤-드롭"></a>

## Drag and drop model file

After opening the container, dropping Society or `.safetensor` or `.safetensors` files into the window copies them to the `Models/<type>/` of the original container, regardless of the current browsing area. Extensions are case-insensitive. It shows the destination during drag and moves to the `Models` screen upon completion. It does not add models to `Files/Models/` or public drives in Finder or the Files app.

- Preserves the original file. If `weights.safetensor` already exists, it chooses an unused name like `weights (1).safetensor`, and does not overwrite existing files, folders, or links.
- Can import multiple models at once. Repeated paths in the same drop are processed only once, and files already under the `Models/` of that container are not copied again.
- Drops mixed with other extensions or web URLs are rejected entirely. If actual read/write errors occur, failed files are displayed, and completed models are held.
- Large files are copied to the 1 MiB buffer in the worker thread. Models displays active import or organization progress; active imports offer `Cancel`. Mobile Storage actions also exposes import status and cancellation. Import, catalog and storage errors appear as individual entries in the toolbar Notifications popover. The button shows the current count, and entries can be dismissed individually or cleared together during the current session. A dismissed error is not recreated by repeated notifications of the same state, but can return after the error clears and recurs. Storage has no fixed common footer for model import, system connection status, section counts, or file-manager actions, so section content uses the available height. `Cancel` stops remaining tasks and cleans up incomplete temporary files. The area can be navigated even during copying, and the container selection button is locked.
- Temporary files are created in private `Models/`, written completely, and then renamed atomically. The drive ID and section boundaries are checked before and after copying. No writes are made to invalid containers or symbolic links that connect `Models` to `Files`.

External import targets the above two extensions. iiSocietyContainer 0.11.0's `ModelStore` determines headers, settings, and metadata, organizing them into 23 types, and stores unclear models in `Other/`. When opening a container, existing models are also automatically classified. It does not execute models or check full tensor integrity and inference compatibility. [Models management document](docs/Models.md)explains the type list and organization, preservation, and reference contracts.

Desktop input uses the existing Qt Quick
[DropArea](https://doc.qt.io/qt-6.8/qml-qtquick-droparea.html)and
[copy drop action](https://doc.qt.io/qt-6.8/qml-qtquick-dragevent.html). iOS / iPadOS is in the native view of the Qt window
[UIDropInteraction](https://developer.apple.com/documentation/uikit/uidropinteraction)and receives the `NSItemProvider` of the file app. Provider file access is
Maintained as [loadInPlaceFileRepresentation](https://developer.apple.com/documentation/foundation/nsitemprovider/loadinplacefilerepresentation(fortypeidentifier:completionhandler:)) and `NSFileCoordinator`, and executes the same model copy logic within that access scope. It does not redundantly create separate temporary copies in the app. It ignores provider callbacks that arrive late after cancellation. It does not add external packages and uses existing Qt licenses and Apple default SDK API.

<a id="파일-그리드"></a>

## File grid

Storage's sidebar is the 228 px navigation list from Figma. The default Models screen displays Image, Video, Audio, and Language models in separate horizontally scrolling card lists. It uses the bounded metadata queries in iiSocietyContainer 0.11.1. Existing subfolders are explored through the path at the bottom of the screen and card menus. Refer to the [model document](docs/Models.md)for dimension, classification, update, and verification contracts.

`App/Society/FileGridView.qml` receives the absolute path of the local folder as a required `string path` argument. If no container is selected or it is at the drive root, it passes an empty path and hides the file list. When opening an area, it passes the corresponding actual directory. It can also be used as an independent component.

```qml
FileGridView {
    anchors.fill: parent
    path: ""
}
```

An empty string is unspecified and does not create a file list model or open the current working folder. In an independent component, it displays `No folder selected` and 0 items. To display other folders, it passes the corresponding absolute path to `path`. It does not receive URL, relative paths, or `~` extensions. Paths containing spaces, Hangul, `#`, and `%` are converted to `QUrl::fromLocalFile()`. Non-existent folders, file paths, and unreadable folders are displayed as error states.

- The default is folder-first, case-insensitive name sorting, and excludes hidden items and `.` / `..`.
- `chronological: true` maintains folder priority while arranging files from the oldest modification time to the newest. It is used in the Files area of Storage and its subfolders, and starts from the bottom where the newest file is located once asynchronous list retrieval and layout are complete. The sort criterion is the file's modification time.
- PNG / JPEG / WebP / GIF / BMP /SVG are displayed as Qt image loaders with asynchronous previews. Other files and images that failed to load use the LVRS file icon, and folders use the LVRS folder icon. Content previews for videos, PDF, and documents are not yet provided.
- Supports single selection by click, movement by arrow keys, and selection cancellation by Escape. Double-click or Enter emits a `activated(string path, bool isDirectory)` signal. The app connects this signal to DriveController boundary validation and folder navigation/file opening.
- `count` and `selectedPath` are read-only. On `path` change, selection is cleared and the initial scroll position matching the sort method is applied. In auto-refresh, the path and scroll position of the selected file are restored, and if it is at the bottom of the time-sorted list, it follows the newly added newest file. Even if the file count does not change but only the modification time changes causing re-sorting, the selection of the same file is maintained.
- `heading` is the display title, with the default value being `Files`, and the app passes the current area name.
- Long file names are limited to a maximum of two lines, and the grid uses vertical scrolling and column re-arrangement based on window size.

<a id="의존성"></a>

## dependencies

- CMake  3.31 or more, Ninja, C++23 compiler
- Qt 6.8.3: Quick, QuickControls2, Qt .labs.folderlistmodel, test Test module
- Installed LVRS CMake package and QML module
- iiAccountManager 0.2.11 and iiSocietyHelper 0.13.0 (including Sync/Remote and native Monitoring), iiWebServer 0.6.0 or above
- iiSocietyContainer 0.14.0's `DiskImage` API; macOS's APFS disk image tool

Reuses existing Qt /LVRS's window, font, theme, app bootstrap. File listing, sorting, folder change detection is included in Qt
Uses [FolderListModel](https://doc.qt.io/qt-6.8/qml-qt-labs-folderlistmodel-folderlistmodel.html). Since the Qt Quick module is already installed, no additional libraries or services are introduced. Reuses the implementation provided by Qt and the existing Qt license scope,
Follow [Qt Quick's license notice](https://doc.qt.io/qt-6.8/qtquick-index.html#licenses-and-attributions). The `Qt.labs` API does not guarantee future compatibility, so the current Qt 6.8.3 fix is maintained, and grid integration tests are performed upon version changes. `DirectoryLocation` is responsible only for path verification. Drive ID, area placement, and path determination are delegated to iiSocietyContainer. The app uses existing Qt's QProcess, QDesktopServices, FolderDialog, so no additional dependencies are introduced. The current macOS preset uses Qt `/Volumes/Storage/Qt/6.8.3/macos` and LVRS `~/.local/SDK/LVRS` installers. At execution, the library path provided by the LVRS package and the explicit QML import path are used, so separate `DYLD_LIBRARY_PATH` or `QML2_IMPORT_PATH` configuration is not required.

macOS's `Society` build copies Qt · LVRS · SDK ·native library of GUI and embedded daemon to the app bundle respectively, links them via relative paths, and signs them. `build/bin/Society.app` must be runnable directly from Finder, and post-build checks remove development library environment variables and run the main body and daemon in actual execution. `Society.MacRuntimeLaunch` also validates QML window loading in the container unset state. Runtime such as OpenSSL installed in a separate location can specify a directory list to `SOCIETY_MAC_RUNTIME_SEARCH_PATHS`. Missing libraries are treated as build errors

The product links the SDK capabilities used by its current features. Package discovery
uses explicit package directories or `~/.local/SDK/<package name>`.

- Required capability: Account UI and authentication; Owning SDK: iiAccountManager Quick
- Required capability: Persistent calendar, events and tasks; Owning SDK: iiCalendarIntegration
- Required capability: File creation, temporary leases and native presentation; Owning SDK: iiFileProvider
- Required capability: Device pairing and authenticated LAN hosting; Owning SDK: iiWebServer
- Required capability: Native container, previews and system-drive presentation; Owning SDK: iiSocietyContainer Gui
- Required capability: Shared application presence and file mirror; Owning SDK: iiSocietyHelper 0.9.3 or later
- Required capability: Bidirectional container replication; Owning SDK: iiSocietyHelper Sync
- Required capability: Photo library and gallery; Owning SDK: iiPhotoLibrary
- Required capability: Model packaging and desktop inference hosting; Owning SDK: iiLocalDiffusion ModelPackaging and iiSocietyHelper Generation Host
- Required capability: Local desktop MCP endpoint and agent harness on supported Unix platforms; Owning SDK: iiMultimodalAgent 0.1 (iiLocalLLM 0.56 inference dependency)

The desktop links the installed agent SDK and packages its native runtime.
See [agent integration](docs/AgentIntegration.md) for package selection and checks.

`iiGeneralDocument`, `iiLicenseManager`, `iiUpdateManager`, `iiVoiceOver` and
`iiWhatsNew` are not direct product dependencies. Canvas codecs belong to the
storage/helper SDK dependency graph. The app does not link the broad inference
facade directly; its model-packaging component and generation host retain the
capabilities they call. Transitive dependencies required by these SDKs remain.

`Society.Dependencies` checks the generated application's direct target list and
launches the real packaged application in an isolated container to verify Helper
peer observation. Product tests cover the actual account, calendar, photo,
packaging, pairing and storage behavior. See [runtime efficiency](docs/Performance.md).

File grid uses Qt's local file list and image loader. For  Society  connections verified by account, it executes  iiSocietyHelper Sync   0.7.0  host permission-based Namespace replication. Host finalizes revision·change journal and client submits changes then receives finalization result. Mac Storage· NAS · S3  providers fall under this permission and Mac's local record is maintained even offline. Responsibility separation·conflict·recovery contract follows  [sync document](docs/Synchronization.md).  iiSocietyContainer 's new drive API is used in app and  `Society.Drive`  tests.

<a id="빌드-및-실행"></a>

## Build and run

Run from project directory. All build outputs are created in  `build/` .

```sh
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
open build/bin/Society.app
# You can also run it directly by specifying the prepared source path.
build/bin/Society.app/Contents/MacOS/Society --container "/absolute/path/to/container"
```

To use the installed SDK in the workspace, specify the package path as follows.

```sh
cmake --preset debug \
  -DiiSocietyContainer_DIR=/Volumes/Workspace/SDK/iiSocietyContainer/build/install/lib/cmake/iiSocietyContainer
```

iiSocietyContainer's macOS build requires Swift Command Line Tools and Python 3. Native adapter signature, installation, and connection removal follow the `platform/macos/README.md` of the SDK.

CLion also specifies the CMake build directory as `build/`. The execution target is `Society`. In other installation paths, preset values can be overridden with `cmake --preset debug -DQt6_DIR="<Qt>/lib/cmake/Qt6" -DLVRS_DIR="<LVRS>"`.

<a id="구조와-검증"></a>

## Structure and Validation

- `App/`: application entry point, Society views and controllers, daemon, and platform-specific sources. Project headers are resolved relative to this directory.
- `docs/SourceLayout.md`: source layout, stable QML resource paths, and verification commands.
- `App/Society/main.cpp`: LVRS runtime initialization and `Society.Main` QML load
- `App/Society/Main.qml`: retired on 2026-12-06; the native Apps window is the Society host. Legacy QML window cases in `SocietyDriveTests` are skipped (see `docs/SourceLayout.md`).
- `App/Society/FileGridView.qml`: file list, preview, selection, empty state UI
- `App/Society/Files/DirectoryLocation.h/.cpp`: local absolute path validation and file URL conversion
- `App/Society/Files/ModelImporter.h/.cpp`: model classification, asynchronous copy, duplicate name handling, and progress status
- `App/Society/Files/ModelImportSource.h`: contract for local files and Apple provider to maintain read access during copy
- `App/Society/Files/AppleModelSource.h/.mm`: Apple file provider input maintaining security scope and file adjustment
- `App/Society/Files/IosModelDrop.h/.mm`: iOS native drop across entire window and destination feedback
- `App/Society/Drive/DriveController.h/.cpp`: SDK drive load, navigation within area boundaries, native connection status
- `App/Society/AI/`: Empty initial skeleton of the Civitai·Hugging Face·Ollama integration class
- `tests/tst_filegrid.cpp`: empty path, invalid path, sorting and image preview of actual temporary files, click, double-click, keyboard navigation and scroll, three kinds window size, path change, QML warning check
- `tests/FileGridHarness.qml`: LVRS window that validates the file grid independently of the drive screen
- `tests/tst_drive.cpp`: Checks persistent ID, retention of in-app file browsing for all 9 sections, rejection of boundary escapes, preservation of an existing container on conflicts, and section clicks, folder navigation, parent navigation, small-window layouts, and QML warnings in the actual drive screen. Also checks the window's URL drop, copy action, automatic section placement, and model-list updates.
- `tests/tst_modelimporter.cpp` : two model extensions, preserve original, name conflict, duplicate input, prevent overwrite during simultaneous import, invalid input, reject region redirect, cancel and temporary file cleanup
- `tests/tst_applemodelsource.mm`: Copy and delayed callback cancellation check through actual Foundation file providers
- `Society.IosDropSyntax` : If the host SDK has a UIKit header, compile-check the iOS drop delegate's API ·type at iOS target. It is not app link or execution check.
- `tests/tst_dependencies.cpp`: Check the final product link dependencies and real packaged Helper peer observation

AI class source and header are registered in `SocietyDependencyTests` and included in the build. Since the current class has no API or execution behavior and is not connected to the app, no separate feature assertions are added. Existing dependencies, GUI tests, and the full build are used to verify this skeleton addition.

`ctest --preset debug` checks GUI behavior in a software rendering environment without a screen. The temporary folder for the file grid test is created under `build/` and removed after execution. `Society.Dependencies` test calls 13 public SDK symbols. Inference model download, network requests, license activation, and update installation are not performed. `cmake --build build --target Society_qmllint` QML static analysis can also be run. The local app for execution uses installed Qt /LVRS. Separate packaging is required for deployment to other computers.

## iOS / iPadOS

iOS 16 and above automatically open the Society of the shared App Group when the app is opened and register it with the Files app. The app's home maintains all 9 areas. Opening Society from the Files app immediately shows the content of `Files/` and does not expose the remaining 8 areas. iOS `Open in Files` opens a system document navigator starting from this public root.

`ios-device`, `ios-simulator` CMake preset, and built-in `SocietyFileProvider.appex` are used. Full Xcode 16 and above, Qt 6.8.3 iOS, LVRS · iiSocietyContainer · iiSocietyHelper 0.10.0 and their corresponding iOS target package of dependencies are required. `python3 -B tools/build_ios.py --platform ios-simulator` performs SDK build and installation through to app and extension build. Device package uses `build/ios-device/install`, simulator package uses `build/ios-simulator/install`. iOS configuration does not replace missing packages with desktop installation.

```sh
cmake --preset ios-device -DSOCIETY_IOS_TEAM=<development-team-id>
cmake --build --preset ios-device
```

The default App Group for app and extension is `group.com.iisacc.society` and is set to `SOCIETY_IOS_APP_GROUP`. App ID and extension ID are `com.iisacc.society` and `com.iisacc.society.fileprovider` respectively. Same App Group access permission is required for both signing profiles. The original is stored in the group's `Library/Application Support/Society` and app Documents full sharing is not enabled. Detailed storage contract and SDK build procedure follow [iiSocietyContainer iOS document](../../SDK/iiSocietyContainer/platform/ios/README.md).

Host GUI test verifies navigation of 9 areas and system-specific connection messages on phone portrait and landscape sizes. This test and the common File Provider storage test distinguish actual iOS build and device execution results. Model import also follows the same distinction. macOS opens the Foundation provider and file adjustment path `Import models…` to open the iOS file picker, which copies `.safetensor` and `.safetensors` to Models within the original access scope. Files and folders are opened by tapping one time, and supported documents and images are displayed as QuickLook. Copying requests a finite background execution time and cancels upon expiration. Detailed behavior and current iOS SDK actual build and device verification remaining uninstalled are recorded in [iOS implementation document](docs/iOS.md).

<a id="windows--linux--android-드라이브"></a>

## Windows · Linux · Android drive

Society uses iiSocietyContainer 0.15 and iiSocietyHelper 0.7. Windows uses Dokan 2 based drive letters, Linux uses libfuse 3 mount, and Android connects to the system document provider. Opening a drive on the system immediately shows Files content, and the app maintains existing 9 areas internally. Windows / Linux adapter is a separate user session process, so closing the Society window maintains the drive and restores saved registration at login. Windows requires a signed Dokan 2 driver and DLL, Linux requires fuse3 and /dev/fuse access.

Android automatically prepares app-specific storage. Other iisacc apps provide internal ContentProvider with the same signature. It directly reads the content URI of the external file picker to import .safetensor/.safetensors to Models. LVRS applies actual WindowInsets of Android system bars and screen cropping to place the bottom Open in Files button outside the navigation bar.

```sh
python3 tools/build_android.py --qt <Qt-6.8.3-Android-ABI> --qt-host <Qt-6.8.3-host> \
  --sdk <Android-SDK> --ndk <NDK-r27c> --lvrs <same-ABI-LVRS-prefix> --package
```

Build order is Container installation → Helper installation → Society APK. Output and SDK installation are placed under `build/android/`. Each platform discovers the SDK capabilities called by its current product code; macOS no longer requires unrelated SDK compatibility probes. Device-specific signed APK deployment is a separate step.

Regression tests are in SDK's `files_view`, `mount_service`, `tests/native_mount.py`, `tests/android/run_device.py`, and Helper's `tests/android/`. Actual platform execution results are recorded with build logs, distinguishing cross-compilation and actual OS drive verification.
<a id="ios-files-실행-회귀-검사"></a>

## iOS Files execution regression test

The actual iOS  system drive check is activated as normal iOS  build followed by `cmake -S . -B build/ios-device -DSOCIETY_IOS_FILES_INTEGRATION_TEST=ON` , and Society is rebuilt, installed, and executed again. This option is off by default.  `tests/IosFilesIntegration.swift`  compares the App Group source with the system's public root enumeration, and checks creation, reading, editing, renaming, deletion, and source reflection within a test folder with a new UUID attached. Existing user files are not deleted or the domain is not initialized.

The results are kept in the app's `Documents/ios-files-integration.json` and `SOCIETY_FILES_INTEGRATION` console logs. If successful, the public root is opened with the existing `Open in Files` feature. Results can be retrieved via the `devicectl device copy from` `appDataContainer` domain. After confirmation, change the option to OFF and rebuild and install again. This check calls the actual File Provider on the connected device and is separate from the host's plist and Swift syntax check. If a test folder remains on a failed step, only that UUID folder is checked. The signature bundle check `tests/verify_ios_bundle.py` rejects builds containing this diagnostic function. If Release LTO inlines the resource initialization function, it verifies the static generators of the remaining qrc translation units and checks the links to LVRS · QR license resources.

If the device connection is broken and an empty test folder remains, the exact `Society Files Test <UUID>` name can be passed as the `SOCIETY_FILES_TEST_CLEANUP` environment variable in the next check execution. This processing deletes only empty regular folders with that name and does not search and clean other files.

<a id="같은-계정의-로컬원격-기기-파일"></a>

## Local and remote device files of the same account

Select the same account's peripheral device from the top Devices or scan the desktop's QR with a mobile to browse and download the same Wi-Fi/LAN `Files/`. The QR is independent of account login. The desktop is fixed as the host, iOS /Android as the client, and there is no role selection in the [Preferences window](docs/Preferences.md). Connection is made based on the platform role during device selection, QR creation, or server connection. A self-hosted account-based server can be set up separately from direct LAN connection at Devices' **Your Society server**. Server connection first attempts the local TLS path and switches to WebSocket relay. The public scope, mobile restrictions, and verification methods follow [NetworkDrive .md](docs/NetworkDrive.md).

Browse and Devices save downloaded files directly in the selected `.societycontainer/Files/`. A repeated file name receives a numbered suffix to preserve the existing file. The controller rejects destinations outside that Files area, including another container, private areas, and redirected paths; it creates no external download directories.

The iPhone QR scan uses AVFoundation metadata and Vision decoding of the actual camera frame together. It displays scan frames, recognition status, and distance/reflection guidance and sets continuous autofocus. The desktop QR is displayed with a maximum width of 432. Photo regression verification and frame processing/cancellation contracts are recorded in [Pairing.md](docs/Pairing.md).

The host and all clients use the same logical container UUID. The first pairing mirrors the entire host drive and then starts bidirectional changes, leaving previous client content in the private recovery area. The contract for initial mirror, offline editing, and native registration follows the [synchronization document](docs/Synchronization.md).

<a id="ios-live-activity-동기화"></a>

### iOS Live Activity synchronization

iOS   26  or higher, synchronization started via Devices → **Sync now**is connected to the system Live Activity.  CPU  While network execution permission is granted, background transfer continues and is released upon completion, failure, or cancellation. Automatic discovery does not repeatedly generate this task. Upon old version or request rejection, finite execution is maintained and return resume is held.  [behavior and verification contract](docs/iOS.md#live-activity를-통한-동기화-지속)are referenced.

<a id="로컬-mcp-제어"></a>

## Local MCP control

The desktop POSIX build exposes Society's controller through iiMultimodalAgent 0.1 as an authenticated local MCP tool. Inference remains in its iiLocalLLM 0.56 dependency. Verify the installed SDK connection with the packaged application through `Society.Mcp`; package selection and runtime bundling are described in [AgentIntegration.md](docs/AgentIntegration.md). Automatic discovery, input/permission/cancellation contracts, and actual app execution tests are recorded in [Mcp.md](docs/Mcp.md). It can be disabled via `IILOCALLLM_DISABLE_APP_MCP=1`.


When entering mobile, the container status lookup of iiSocietyHelper Sync and file processing are performed in the work thread. The screen reads only cached states and receives the lookup, download, and synchronization results asynchronously. Mobile exit does not wait for work cleanup and maintains the desktop execution right handover wait. iiSocietyHelper Sync 0.5.0 and [asynchronous execution contract](docs/Synchronization.md#모바일-시작과-화면-응답성)are followed.

Photos are stored in the `Society.societycontainer/Photos/` hierarchy, similar to Files. Photos and Generation History are a square gallery with 2 px spacing, and zoom in/out by horizontal drag and pinch, and clicking or touching opens file information. [gallery operation and verification](docs/Gallery.md)are referenced.

The mobile screen shares the Dashboard, Tools, and Storage of the desktop. The default Dashboard, bottom 5 tabs, and the responsive criteria for collapsible navigation, settings, and Storage work sheets are recorded in [MobileViews .md](docs/MobileViews.md).

## Source layout

Implementation files and their headers live together under `App/`. Existing feature and platform subdirectories retain their responsibilities. Build configuration, tests, documentation, resources, and maintenance scripts remain at the project root. Configure and build using the repository-local `build/` directory.

The file grid and photo gallery test harnesses import their views from `App/Society` and `App/Society/Photos`, matching the application's source layout.


### Dashboard calendar

The dashboard calendar uses C++23 `iiCalendarIntegration::iiCalendarIntegration`. The Calendar sidebar entry opens a dedicated Day, Week, Month and Year workspace with calendar filters, upcoming events, tasks and an event inspector. New event and Edit event support durable event/task creation, revision-safe editing and deletion, time zones, all-day ranges, recurrence, alerts, participants and notes. Calendar data stays local to the selected Society container; participant records do not send invitations. The compact Home calendar remains available. Prepare iiCalendarIntegration, ICU and SQLite before building. See [Dashboard — iiCalendarIntegration](docs/Dashboard.md#iicalendarintegration-대시보드) for storage, UI and verification details.

### Dashboard projects

Projects groups a user-defined goal with selected files, resources and typed relationships in an `.iiproject` package. The Studio workspace places the project navigator, selected project's resources and history, and editable definition side by side. Society connects iiProjectManager to iiFileProvider's package-aware Catalog; see [Projects](docs/Projects.md) for editing, storage, concurrency and current boundaries.

<a id="macos에서-library-missing으로-실행되지-않을-때"></a>

### When not running with Library missing at macOS

If `libiiLocalDiffusion` refers to the `libjson-c.5.dylib` path of the deleted Homebrew, the app terminates with an DYLD error before opening QML. `build/bin/Society.app` can also be run from Finder only after native library distribution, path rewriting, and signing are all completed. Do not use the completed app with the POST_BUILD result immediately after linking or with failed/aborted results.

Specify the runtime library directory verified at `SOCIETY_MAC_RUNTIME_SEARCH_PATHS` and complete `cmake --build build --target Society -j4` to the end. Also resolve the deleted Homebrew absolute path by the same filename in that directory and copy it into the app. `tests/test_macos_runtime.py` includes a regression test that runs after removing external sources of this transition dependency. After checking the development loader environment variable without `tests/verify_macos_runtime.py APP --gui` and the GUI ·daemon· QML startup, replace the package.

If the `build/bin/Society.app` of the same build has already passed independent execution and signature verification, first check if the Mach-O UUID of GUI ·daemon·SDK matches, then you can backup the aborted development build and restore the entire bundle of the verified package. If only the executable file is copied, external library paths may be reintroduced, so preserve Frameworks, Helpers, Resources, and the signature together. If the source or SDK build is different, do not use this restoration method.

macOS window close, app termination, and Dock reopen actions follow the [application lifecycle policy](docs/ApplicationLifetime.md).
## Model Packaging

Model Packaging, next to Model merge in Tools, packages a local model directory into a single Safetensors file.
It identifies components and shards automatically, checks duplicate and invalid files, and preserves the original precision and GGUF format.
Success is reported only after the SDK completes output verification and atomic saving. See [usage and verification](docs/ModelPackaging.md).

Society creates and manages a single `Society.societycontainer` directory package. Its user files, private working state and cache share that boundary; the native adapter projects `Files/` as the system drive. On macOS 27, FSKit creates and manages the mount namespace under `/Volumes/`; Society stores no additional data there and does not create an external backing directory. A bare directory and a legacy disk image cannot be selected as a live container. External model inputs remain readable, while model outputs must be saved inside the selected container.

The application disables Qt QML and GPU pipeline disk caches so framework startup does not create an external application cache. The iOS drop syntax check includes the same temporary-file SDK dependency as its production importer.

<!-- workspace-docs:readme:start -->
## Documentation entry points

- Human overview: this English `README.md`.
- Agent instructions: [AGENT.md](AGENT.md).
- Human documentation: [documentation index](docs/README.md).
- Structured agent documentation: [agent index](docs/agent-index.json).
<!-- workspace-docs:readme:end -->

---
수정: Codex (OpenAI Codex) · 2026-12-09 21:21 KST · 앱 관리 확정 계약과 기존 구현의 차이 연결
수정: Codex (OpenAI Codex) · 2026-12-09 22:09 KST · 직접 앱 이미지 설치와 증분 적용 미완료 상태 반영
수정: Codex (OpenAI Codex) · 2026-12-10 07:46 KST · macOS 직접 업데이트 작업자와 배포 전제 반영

수정: Codex (OpenAI Codex) · 2026-12-11 12:07 KST · Society 0.1.5 운영 자체 증분과 기존 작업자의 공증 한계를 반영한다.

수정: Codex (GPT-6) · 2026-12-13 14:53 KST · 계정 호스트의 원격 탐색과 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-13 22:04 KST · 과거 Windows 빌드 기록과 현재 업데이트 정책의 범위를 구분

## 작성·변경 기록

- 변경: Codex | 2026-12-09T21:21:00+09:00 | 앱 관리 확정 계약과 현재 구현의 차이 명시
- 변경: Codex | 2026-12-09T22:09:00+09:00 | 직접 앱 이미지 설치 경로, 배포 선행 조건과 업데이트 적용 한계 반영
- 변경: Codex | 2026-12-10T07:46:41+09:00 | macOS 직접 업데이트 작업자와 배포 전제 반영
- 변경: Codex | 2026-12-11T12:07:09+09:00 | Society 0.1.5 운영 자체 증분과 기존 작업자의 공증 한계를 반영한다.
- 변경: Codex | 2026-12-13T22:04:54+09:00 | 과거 Windows 빌드 기록과 현재 업데이트 정책의 범위를 구분.
- 변경: Codex | 2026-12-13T14:53:04+09:00 | 계정 호스트의 원격 탐색과 검증 범위 반영

## Account host selection

The registered host can explicitly bind its currently selected, ready container
to the account with `society-cli account replace-container ABSOLUTE_PATH --confirm`.
The operation checks the current host and server revision, then waits for the
encrypted local account snapshot to contain the same binding. An uncertain
result requires checking the registration before retrying. The Python binding
exposes `replace_account_container(path, confirm=True)` for the same operation.
This changes the account registration; it does not automatically discard or
replace a container's existing synchronization history.

---
수정: Codex (GPT-6) · 2026-12-13 16:21 KST · 계정 호스트 선택 명령과 현재 SDK 요구 버전 반영

## 작성·변경 기록

- 변경: Codex | 2026-12-13T16:21:01+09:00 | 계정 호스트 선택 명령, 저장 확인 및 SDK 요구 버전 기록

---
수정: Codex (GPT-6) · 2026-12-13 22:40 KST · Windows 저장소와 기존 맥 변경의 범위 병합

## 작성·변경 기록

- 변경: Codex | 2026-12-13T22:40:18+09:00 | Windows와 맥의 기존 기능 설명 및 기록을 함께 유지한다.


## Account discovery ABI

Society requires iiSocietyHelper 0.13.0 for the account-discovery lifecycle.
Its desktop Core library has a loader name distinct from the earlier 0.12 ABI;
the matching Helper must be bundled with each rebuilt product. The iOS product
continues to use a statically linked Helper and App Store updates.

---
수정: Codex (GPT-6) · 2026-12-16 14:03 KST · Helper 0.13 요구와 현재 실기기 검증 범위 반영

## 작성·변경 기록

- 변경: Codex | 2026-12-16T14:03:56+09:00 | Helper 0.13 요구와 현재 실기기 검증 범위 반영.
