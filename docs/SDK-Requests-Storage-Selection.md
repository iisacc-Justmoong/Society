# Storage 선택·단축키를 위한 iiSDK 요청 명세

Society 1.0 계획 3.1([계획](Society-1.0-Plan.md))의 남은 두 기능은 Society 저장소만으로 구현할 수 없다. 이 문서는 LVUI와 iiGUI 담당에게 전달할 요청의 이유, 원하는 API 형태와 Society의 사용 지점을 적는다. Society는 이 요청이 반영되기 전까지 SDK를 수정하지 않는다. 아래 API 이름은 제안이며 최종 형태는 각 SDK의 규칙을 따른다.

## 요청 1. LVUI TableController의 비연속 선택

### 필요 이유

Storage 표는 Finder와 같이 Command/Ctrl 클릭으로 떨어진 행을 더하거나 빼고, Shift 클릭으로 범위를 더하는 선택이 필요하다. 현재 `TableSelection`은 `anchor`와 `current` 한 쌍이며 `TableController::select(position, extend)`는 범위 확장만 지원한다. iiGUI `NativeTableView`의 포인터 처리도 Command·Control·Option이 눌린 입력을 처리하지 않는다. 따라서 Society는 표에서 연속 범위만 선택할 수 있다. iiGUI 컬렉션 탐색(격자)은 이미 `additive`와 `range` 수정키를 지원하므로 표만 차이가 있다.

### 원하는 API 형태

- `TableSelectionMode`에 행 단위 다중 선택 모드(예: `rows`)를 추가한다. 기존 `range` 모드의 동작은 바꾸지 않는다.
- 선택 값에 선택된 행 키 집합을 담는다. 예: `TableSelection { TablePosition anchor, current; std::vector<std::string> rows; }` 또는 별도 `TableRowSelection`. 행 키는 표 원본의 순서를 유지한다.
- 컨트롤러 명령: `toggle(TablePosition)`(추가 선택), `select(TablePosition, extend, additive)`(추가 범위), `select_all()`, `clear_selection()`. 원본 개정이 바뀌면 사라진 행 키는 선택에서 제거한다.
- iiGUI `NativeTableView`는 포인터 입력의 Command(macOS)·Control(Windows·Linux)을 추가 선택으로, Shift를 범위로 해석하고 Command/Ctrl+A를 `select_all()`에 연결한다. `onSelectionChanged`는 행 키 집합을 포함한 선택을 전달한다.
- 접근성 이름과 선택 강조는 행 집합 기준으로 갱신한다.

### Society 사용 지점

- `App/Society/Native/StorageMain.lvui`의 `Table(id: "storage-table", …, onSelectionChanged: vm.selected)`.
- `App/Society/Native/NativeFilesViewModel.cpp`의 `NativeFilesViewModel::selected`는 현재 `anchor`~`current` 범위를 경로 목록으로 바꾼다. 행 집합이 오면 그 순서대로 `setSelection`에 넘긴다. `selectAll`은 컨트롤러의 `select_all()`로 바꾼다.
- 생성자의 `TableController` 생성 모드(`TableSelectionMode::range`)를 새 모드로 바꾼다.
- 검사: `tests/native_files_viewmodel.cpp`의 `rangeActions`, `selectAllRows`에 비연속 선택 사례를 추가한다.

### 관련 SDK 위치

- LVUI: `/Volumes/Workspace/SDK/LVUI/src/Collections/Table.h`, 문서 `/Volumes/Workspace/SDK/LVUI/docs/NativeOwnedTable.md`, 저장소 규칙 `/Volumes/Workspace/SDK/LVUI/AGENTS.md`.
- iiGUI: `/Volumes/Workspace/SDK/iiGUI/src/Widgets/NativeTableView.h`, 격자 참고 구현 `/Volumes/Workspace/SDK/iiGUI/src/Widgets/CollectionNavigation.h`, `/Volumes/Workspace/SDK/iiGUI/src/Widgets/CollectionWidgetNavigation.h`, 저장소 규칙 `/Volumes/Workspace/SDK/iiGUI/AGENTS.md`.

## 요청 2. iiGUI 초점 인식 단축키 또는 미처리 키 전달

### 필요 이유

Storage는 파일 복사(Command/Ctrl+C), 붙여넣기(Command/Ctrl+V), 휴지통 이동(Command+Delete, Windows·Linux는 Delete), 전체 선택(Command/Ctrl+A) 단축키가 필요하다. 현재 iiGUI가 앱에 제공하는 키 경로는 `Host::set_app_menu`의 `AppMenuItem::shortcut`뿐이다. macOS 구현(`Host.mm`)은 메뉴 항목에 고정 대상을 지정하므로 입력 초점과 관계없이 실행된다. 이 단축키를 등록하면 도구 막대 검색창, Storage 이름 변경·이동·새 폴더 입력창, 서버 주소와 페어링 링크 입력창의 텍스트 복사·붙여넣기를 가로챈다. 위젯이 처리하지 않은 키를 앱에 넘기는 콜백도 없어서 표나 격자에 초점이 있을 때만 동작하는 단축키를 만들 수 없다. LVUI `ContextMenuItem`의 `shortcut`은 표시 전용이다.

### 원하는 API 형태

다음 두 방식 가운데 하나면 충분하다.

- 미처리 키 전달: `HostCallbacks` 또는 `NativeView` 옵션에 `std::function<bool(const WidgetInput &)> unhandled_key`를 추가한다. 초점 위젯과 그 상위가 `key_down`을 처리하지 않았을 때만 호출하고, 텍스트 입력·IME 조합·네이티브 컨트롤이 활성일 때는 호출하지 않는다. 반환값 `true`는 처리됨을 뜻한다. 입력에는 키, 문자, Command·Control·Option·Shift 상태와 초점 위젯 ID(또는 콘텐츠 항목 ID)를 담는다.
- 초점 범위 단축키: `AppMenuItem`(또는 별도 `ScopedShortcut`)에 범위를 지정하는 필드(예: `std::string focus_scope`)를 추가한다. 지정한 콘텐츠 항목 또는 그 하위에 초점이 있고 텍스트 입력이 활성이 아닐 때만 실행한다. 그 밖의 경우에는 macOS 표준 응답자 체인(`copy:`, `paste:`, `selectAll:`)이나 위젯의 기본 처리에 넘긴다.

어느 방식이든 macOS와 Windows의 수정키 차이(Command와 Control)를 SDK가 정규화하고, 메뉴에 표시하는 단축키와 실제 바인딩이 일치해야 한다.

### Society 사용 지점

- `App/Society/Native/AppsMainApplication.cpp`에서 Storage가 표시될 때 콜백 또는 범위 단축키를 등록한다. 범위는 `storage-table`과 `storage-grid`이다.
- `NativeFilesViewModel`의 기존 명령에 연결한다: `copySelected`, `pasteFiles`, `trashSelected`(Deleted 폴더에서는 `showRemove`로 확인을 거친다), `selectAll`. 활성 여부는 기존 `canCopyFiles`, `canPasteFiles`, `canTrash`, `canSelectAll`을 그대로 쓴다.
- `StorageMain.lvui` 문맥 메뉴의 해당 항목에 `shortcut:` 표시를 함께 단다.
- 검사: `tests/storage_main_view.cpp`에서 합성 키 입력으로 표 초점일 때의 실행과 입력창 초점일 때의 비실행을 확인한다.

### 관련 SDK 위치

- iiGUI: `/Volumes/Workspace/SDK/iiGUI/src/Platform/Host.h`, `/Volumes/Workspace/SDK/iiGUI/src/Platform/Host.mm`(`Host::set_app_menu`), `/Volumes/Workspace/SDK/iiGUI/src/Platform/Desktop.h`(`AppShortcut`, `AppMenuItem`), `/Volumes/Workspace/SDK/iiGUI/src/Widgets/NativeWidgets.h`(`WidgetKey`, `WidgetInputKind`). 문서 `/Volumes/Workspace/SDK/iiGUI/docs/desktop.md`, `/Volumes/Workspace/SDK/iiGUI/docs/DesktopFunctionKeys.md`, 저장소 규칙 `/Volumes/Workspace/SDK/iiGUI/AGENTS.md`.
- LVUI 메뉴 표시: `/Volumes/Workspace/SDK/LVUI/docs/LVRSNative.md`의 `ContextMenuItem` `shortcut` 설명.

## 반영 결과 (2026-12-09 22:50 KST)

사용자 21:30 결정("iiSDK도 네가 직접 고쳐서 업로드, 비연속 선택, 단축키를 넣어라")에 따라 Society 관리자가 iiSDK 로컬 소스를 직접 고쳤다. 커밋·푸시와 `~/.local` 설치는 하지 않았다. 기존 API는 그대로 두고 추가만 했다.

- 요청 1(LVUI 비연속 선택): `TableSelectionMode::rows`, `select(position, extend, additive)`, `toggle()`, `select_all()`, `selected_rows()`를 헤더 전용으로 추가했다. iiGUI 표는 행 모드에서 Cmd/Ctrl+클릭 토글, Shift+클릭 확장, Cmd/Ctrl+A 전체 선택을 해석한다.
- 요청 2(초점 인식 단축키): 앱 전역 미처리 키 대신 초점 범위의 편집 명령을 넣었다. `lvui::EditCommand`(copy·cut·paste·delete_selection)와 표·탐색 반복의 `onEditCommand`이다. 표나 격자에 초점이 있을 때만 전달하고, 입력 필드·네이티브 컨트롤이 활성이면 전달하지 않으므로 검색창·입력창의 Cmd/Ctrl+C·V를 가로채지 않는다. 삭제 키는 macOS에서 Cmd+Backspace/Delete, 그 밖에서는 Delete이다.
- 추가(계획 3.3): iiSocietyHelper `Sync::RemoteUpload`와 호스트 `uploadingFilesHandler`로 특정 기기의 Files에 파일을 보낸다. 인증된 피어 전송을 쓰며, 심벌릭 링크 거부·경로 검증·덮어쓰기 거부·8 GiB 상한·SHA-256 확인·피어별 세션을 둔다. POSIX 호스트만 받으며 Windows 호스트는 아직 거절한다.
- Society 사용: `NativeFilesViewModel`의 행 모드 컨트롤러, `editCommand`, Send to device… 시트. 데몬 `storageNetworkUpload`가 `NetworkDriveController::uploadFiles`를 호출한다. 의존 패키지는 Society 안에 둔다. `resources/dependencies/macos-runtime/LVUI-rows-stage`에는 LVUI 소스 빌드를 설치했고, `iiGUI-rows-stage`는 iiGUI-core-compatible에 두 헤더를 덮어쓴 사본이다. `RemoteUpload.cpp`는 스테이징된 Helper 패키지에 아직 없어 `SocietyDiscovery`에 소스로 넣는다.


작업공간 결정 기록(`/Volumes/Workspace/Docs/Company/iisacc-decision-register.md`)에는 LVUI·iiGUI 담당자가 지정되어 있지 않다. 요청 전달 대상은 사용자가 정한다.

---
작성: Society 관리자 (Grok Bot) · 2026-12-09 20:45 KST
수정: Society 관리자 (Grok Bot) · 2026-12-09 22:50 KST · 두 요청과 기기 지정 업로드의 반영 결과 기록

## 작성·변경 기록

- 작성: Grok Bot (Society 관리자) | 2026-12-09T20:45:00+09:00 | Storage 표 비연속 선택과 초점 인식 단축키 iiSDK 요청 명세 신설
- 변경: Grok Bot (Society 관리자) | 2026-12-09T22:50:00+09:00 | 사용자 21:30 결정에 따른 iiSDK 직접 반영 결과(행 선택, 편집 명령, 기기 지정 업로드)와 Society 연결 기록
