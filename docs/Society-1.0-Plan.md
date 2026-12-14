# Society 1.0 완성 계획

이 문서는 2026-12-09 19:30 KST 사용자 결정("알림, Storage, Windows 설치 등 미완 기능까지 12월 안에 개발해라")에 따라 Society 1.0의 남은 범위와 순서를 정한다. 기준은 `/Volumes/Workspace/Product/Society` 로컬 작업 트리이며, 2026-12-07 결정 기록부의 "Society 1.0 현재 상태 달성" 판정은 이 결정으로 범위가 넓어졌다. 목표일은 2026-12-31이다.

각 항목은 완료 조건, 관련 파일, 의존성, 순서를 적는다. `[외부 필요]` 표시는 서버, 외부 서비스, 인증 정보나 사용자 행동이 없으면 클라이언트 코드만으로 끝낼 수 없는 항목이다.

## 1. 알림 버튼과 알림 목록

- 완료 조건: 상단 알림 버튼이 실제 알림 목록 팝오버를 연다. 목록은 출처와 본문, 항목별 닫기, 전체 지우기, 빈 상태를 표시한다. 공급원은 이 기기에서 관찰한 로컬 이벤트(설치 완료, 설치 실패, 업데이트 가능, 계정 로그아웃, 제품 라이선스 상태)이다. 뷰모델과 화면 자동 검사가 통과한다.
- 관련 파일: `App/Society/Native/AppsMain.lvui`, `App/Society/Native/AppsMainViewModel.h`, `App/Society/Native/AppsMainViewModel.cpp`, `App/Society/Notifications/AppsNotificationFeed.h`, `App/Society/Native/AppsMainApplication.cpp`, `tests/apps_main_viewmodel.cpp`, `tests/apps_main_view.cpp`, `tests/apps_notification_feed.cpp`.
- 의존성: 없음. iiSDK에는 앱 내 알림 목록 API가 없어 Society의 기존 `NotificationStore` 정책(활성 상태 중복 제거)을 따르는 로컬 공급자로 시작한다. 서버 푸시 알림은 1.0 범위가 아니다.
- 순서: 12-09~12-10.
- 진행: 2026-12-09 구현과 자동 검사를 마쳤다. 동작과 검증 범위는 [메인 윈도우 계약](AppsMainWindow.md)의 로컬 알림 절에 기록한다.

## 2. 제품 앱의 Society 직접 관리와 증분 업데이트

- 완료 조건: 배포 카탈로그를 기준으로 대상 제품을 판별하고 Congregation과 Dreamscapes의 첫 설치와 업데이트 확인, 다운로드·검증·적용 및 결과 확인을 Society가 직접 관리한다. 업데이트는 앱 트리 변경분을 적용한다. 설치기 화면이나 시스템 패키지 설치 명령에 인계하지 않으며 전체 패키지 재설치로 폴백하지 않는다. 실행 중 앱 종료 안내 문구에 제품 이름을 사용한다. 설치와 업데이트의 확정 요구사항은 [앱 관리 계약](AppsMainWindow.md#society가-직접-관리하는-앱-설치와-업데이트)을 따른다.
- 관련 파일: `App/Society/Native/AppsMainApplication.cpp`, `App/Society/Updates/ProductUpdateController.*`, `App/Society/Native/NativeInstalledProduct*`, `resources/distribution/macos-arm64.json`, `tests/tst_societyupdate.cpp`.
- 의존성: 릴리스 채널에 서명된 제품의 `iiapp1` 앱 이미지와 기준 버전별 앱 트리 증분이 게시되어야 한다. 대상 제품의 실행을 교체·복구 전반에서 차단하는 공통 수명 잠금, 영속 작업 기록과 복구 연결이 필요하다. 클라이언트 계약과 가짜 피드 검사는 운영 서버 없이 진행할 수 있다. `[외부 필요: 제품별 앱 이미지 및 앱 트리 증분 릴리스 게시]`
- 순서: 12-10~12-11.
- 진행(2026-12-09): 첫 설치는 Society가 `iiapp1` 이미지를 받아 앱 서명을 검증하고 사용자 `Applications`에 직접 배치하는 경로로 변경했다. 당시 카탈로그에는 해당 이미지가 없어 설치를 제공하지 않았고, 등록된 제품의 앱 트리 증분만 요청해 별도 트리에 준비했다. 패키지 설치기 인계와 패키지 재설치 폴백은 제거했다. 대상은 Society 시작 시 정하므로 실행 중 새로 설치한 제품은 다시 시작한 뒤 업데이트 대상이 된다. 당시 준비된 증분의 실제 적용·영속 복구, 제품 공통 실행 잠금과 서명된 이미지·증분의 게시가 남아 있었다. `[외부 필요]`
- 진행(2026-12-10): macOS의 실행 잠금, 작업 기록, 독립 작업자의 앱 교체·무결성 확인과 중단 후 롤백을 연결하고 Society 자신의 업데이트도 대상에 포함했다. 첫 설치 위치는 비공개 `~/Applications/iisacc`이다. 새 규약을 지원하지 않는 기존 앱과 작업자는 자동 업데이트하지 않는다. 서명된 기준 이미지·증분과 호환 제품 및 작업자의 배포, 운영 환경 검증과 Windows 제공자가 남아 전체 항목은 여전히 **미완료**이다. 자세한 조건은 [앱 관리 계약](AppsMainWindow.md#2026-12-10-실행-잠금과-복구-작업자)을 따른다. `[외부 필요]`

## 3. Storage 미이관 기능

### 3.1 다중 선택과 단축키

- 완료 조건: 표의 비연속 다중 선택(Command/Ctrl 클릭, Shift 범위 선택), 복사·붙여넣기·삭제·전체 선택 단축키가 기존 파일 작업 경로로 동작한다.
- 관련 파일: `App/Society/Native/StorageMain.lvui`, `App/Society/Native/NativeFilesViewModel.*`, `tests/native_files_viewmodel.cpp`, `tests/storage_main_view.cpp`.
- 의존성: LVUI 표의 다중 선택 입력 지원 여부를 먼저 확인한다. 없으면 LVUI(`SDK/`)에 추가한다.
- 순서: 12-11~12-13.
- 진행: 2026-12-09 첫 부분을 마쳤다. 표 문맥 메뉴에 Select all을 추가해 현재 페이지 전체를 하나의 연속 범위로 선택한다. 격자는 iiGUI 컬렉션 탐색이 이미 Command/Ctrl 클릭, Shift 범위, Command/Ctrl+A를 제공한다. 남은 두 가지는 SDK 변경이 필요해 Society만으로 끝낼 수 없다. 첫째, LVUI `TableController`의 선택은 기준점과 현재 위치 한 쌍뿐이라 표의 비연속 선택을 표현할 수 없다. 둘째, iiGUI에는 처리되지 않은 키를 앱에 넘기는 경로가 없고 앱 메뉴 단축키는 초점과 무관하게 실행되어 Command+C·V·⌫를 걸면 검색창과 입력창의 텍스트 복사·붙여넣기를 가로챈다. 두 SDK 담당에게 요청이 필요하며 요청 내용은 [iiSDK 요청 명세](SDK-Requests-Storage-Selection.md)에 정리했다. `[외부 필요: LVUI 표 추가 선택, iiGUI 초점 인식 단축키]`
- 진행(22:50): 사용자 21:30 결정에 따라 iiSDK를 직접 고쳐 연결했다(커밋 없음). LVUI 표에 비연속 행 선택(`TableSelectionMode::rows`)과 초점 범위 편집 명령(`onEditCommand`)을 추가했고, Storage 표·격자에서 Cmd/Ctrl+클릭, Shift+클릭, Cmd/Ctrl+A, 복사·붙여넣기·삭제 키가 기존 파일 작업으로 동작한다. 입력 필드의 텍스트 단축키는 가로채지 않는다. 관련 Society 시험은 통과했고, 실제 창의 키 입력 확인이 남았다. 세부는 [Storage 화면](NativeStorageView.md)과 [iiSDK 요청 명세](SDK-Requests-Storage-Selection.md)에 있다.

### 3.2 격자 썸네일과 상세 검사기

- 완료 조건: 일반 파일 격자에 이미지 미리보기를 표시하고, 선택 항목의 상세 정보(크기, 종류, 수정 시각, 경로)를 검사기에 표시한다. 썸네일 생성은 화면 스레드를 막지 않고 취소된다.
- 관련 파일: `App/Society/Native/StorageMain.lvui`, `App/Society/Native/NativeFilesViewModel.*`, `App/Society/Native/NativeStorageServices.*`, `App/Daemon/NativeDirectorySession.*`.
- 의존성: 기존 iiSocietyContainer의 미리보기·썸네일 API를 재사용한다. 없으면 데몬 쪽 썸네일 작업을 추가한다.
- 순서: 12-13~12-15.
- 진행: 2026-12-09 구현과 뷰모델 자동 검사를 마쳤다. iiSocietyContainer에 일반 파일 썸네일 API가 없어 데몬을 바꾸지 않고, 기존 `directoryResolve`로 받은 검증된 경로를 Apps 호스트가 스레드 풀에서 축소 해독한다. 오래된 결과는 행 ID로 버린다. 상세 정보는 하단 상태 줄에 이름·종류·크기·수정 시각·경로로 표시한다. 진행 중인 해독의 중단과 실제 창에서의 표시 확인은 남아 있다. 동작은 [네이티브 Storage 문서](NativeStorageView.md)에 기록한다.

### 3.3 일반 파일 공유

- 완료 조건: 같은 계정의 인증된 기기로 선택 파일을 보내는 공유가 기존 iiSocietyHelper 전송 경로로 동작한다. macOS 공유 시트로 내보내기를 제공한다.
- 관련 파일: `App/Society/Native/StorageMain.lvui`, `App/Society/Native/NativeStorageServices.*`, `App/Society/Native/NativeFileOpenMac.mm`.
- 의존성: 같은 계정 기기 간 전송은 기존 클라이언트 경로로 가능하다. 다른 사용자에게 보내는 공개 링크 공유는 서버 API가 없으므로 1.0에서는 제외한다. `[외부 필요: 다른 사용자 공유는 서버 API]`
- 순서: 12-15~12-17.
- 진행: 2026-12-09 기존 경로를 조사하고 서버 없이 가능한 부분을 구현했다. macOS 공유 시트는 표·격자 문맥 메뉴 Share…로 제공한다(데몬이 검증한 경로만 전달). 같은 계정 기기 간 전송 경로는 이미 있다. iiSocietyHelper `Sync::Controller`·`Replica`가 `Files/`를 페어링된 기기와 LAN의 인증된 TLS로 양방향 복제하고(BLE·Bonjour 발견, 인터넷 불필요, 최초 로그인과 페어링은 필요), `Sync::RemoteFiles`는 다른 기기 Files를 둘러보고 내려받는다(`NetworkDriveController::browse`, `downloadToFiles`). 따라서 Files 안의 파일은 이미 같은 계정 기기에 공유된다. 없는 것은 특정 기기를 골라 Files 밖 파일을 보내는 밀어넣기이다. `RemoteFiles`에는 download만 있고 upload가 없으며, Windows `filesHandler`만 새 파일 생성을 받는다. 구현하려면 iiSocietyHelper에 `RemoteFiles::upload(host, sourcePath, remoteDirectory)`와 POSIX 호스트의 Files 쓰기 처리기(비공개 임시 파일 후 하드 링크 게시, 덮어쓰기 거부, SHA-256 확인)가 필요하다. 대안으로 Society만으로 "기기로 보내기"를 선택 파일을 이 컨테이너 Files의 수신 폴더로 복사하는 작업으로 만들 수 있으나 모든 기기에 복제되므로 특정 기기 지정은 아니다. 선택 방향은 사용자 결정이 필요하다. `[외부 필요: iiSocietyHelper RemoteFiles 업로드 또는 사용자 결정]`
- 진행(22:50): iiSocietyHelper에 `Sync::RemoteUpload`와 POSIX 호스트 `uploadingFilesHandler`를 추가하고 Storage 문맥 메뉴 Send to device…에 연결했다. 인증된 피어 경로를 쓰며 심벌릭 링크 거부·경로 검증·덮어쓰기 거부·크기 상한·SHA-256 확인을 한다. 앞의 사용자 결정 필요 항목은 이것으로 해소한다. `iiSocietyHelper.Sync.RemoteUpload` 시험은 통과했다. 남은 것은 두 실제 기기 사이의 전송 확인과 Windows 호스트의 받기(현재 거절)이다. `[외부 필요: 실제 두 기기 검증, Windows 호스트 업로드]`

## 4. Windows 스토어 배포와 앱 내 설치 제공자

- 완료 조건: Windows에서 Apps 화면이 `resources/distribution/windows-store.json`을 읽어 게시된 제품에 Microsoft Store 상세 페이지 열기(`ms-windows-store://pdp/?productid=`)를 제공하고, 설치 관찰(설치된 패키지 탐지) 후 Installed와 Open으로 바꾼다. 미게시 제품은 설치 동작을 숨긴다. Windows 데몬의 명명된 파이프 어댑터가 Storage 연결에 필요하다.
- 범위: Microsoft Store 상세 페이지 연결은 별도 스토어 배포 경로이다. 이 연결이나 스토어의 설치 관찰만으로 Society가 앱 설치·증분 업데이트를 직접 관리하는 [확정 계약](AppsMainWindow.md#society가-직접-관리하는-앱-설치와-업데이트)의 완료를 주장하지 않는다.
- 앱 내 관리 완료 조건: Windows에도 Society가 설치와 앱 트리 증분 업데이트의 검증·적용·복구를 직접 관리하는 제공자가 필요하다. 스토어 연결 완료와 별도로 구현·검증한다.
- 관련 파일: `App/Society/Environment/AppInstallController.*`, `App/Society/Native/AppsCatalogueProjection.*`, `App/Society/Native/AppsMainApplication.cpp`, `resources/distribution/windows-store.json`, `tests/tst_environment_distribution.cpp`, `tests/windows_pipe_peer_compile.cpp`.
- 의존성: `published: true` 전환은 Microsoft Partner Center에서 Congregation·Dreamscapes 제출이 인증·게시된 뒤에만 한다. 2026-12-14 Partner Center 확인 시 세 제품 모두 제출되지 않았다. Windows 빌드·실행 검증은 결정 기록부 2026-12-08 10:02 KST 절(사용자 원문 "2. x64이다.")에 따라 사용자의 x64 랩탑에서 하며, MSIX 대상 아키텍처는 x64이다. 같은 절에 따라 Linux 빌드는 사용자가 만들고 있는 VM 앱에 설치한 Debian에서 하고, 패키지 형식 deb는 사용자 확정 전까지 잠정값이다. Windows 배포 범위는 2026-12-10 17:12 KST 사용자 결정으로 확정되었다. Society는 Microsoft Store에 무료·공개로 두고, Congregation·Dreamscapes 등 다른 iisacc 앱은 Store에서 비공개로 둔다. Society 앱 허브의 설치는 비공개 Store 앱의 설치로 이어지고 라이선스 보유를 요구하며, 검증은 Society 데스크톱 앱과 iisacc.com 웹서버의 통신으로 한다. 2026-12-14 작업 지시에 따라 Store 상세 연결·설치 관찰과 별도로 Society가 Windows 제품 디렉터리의 설치와 증분 업데이트를 직접 관리하는 제공자를 구현해야 한다. Store 패키지와 직접 관리 설치는 서로 다른 배포 경로이다. 라이선스 검증은 Society 데몬이 iisacc.com과 비동기로 하며 앱 실행과 생성 작업은 검증 응답을 기다리지 않는다. 오프라인 유예는 마지막 검증 성공 뒤 7일이고 환불·폐기는 다음 검증 때 반영한다(2026-12-10 17:17~17:19 사용자 결정). Dreamscapes 30일 체험판은 앱 안에서 판정한다. 설계·공개 문서 확인·미확인 항목은 [Windows 배포와 라이선스 검증 설계](Society-Windows-Distribution-Licensing.md)에 있다. `[외부 필요: Store 제출·게시, 사용자 x64 랩탑 검증, 서버 accountAppAccess·Paddle 권한 필드, Windows 직접 관리 제공자]`
- 순서: 12-14~12-18.
- 진행(2026-12-14): 실제 Partner Center에서 세 제품의 미제출 상태와 패키지 식별자를 확인했다. Society 제출 초안은 기본 가격 0, 공개·검색 가능, 인증 후 수동 게시로 저장했고 Congregation·Dreamscapes 초안은 검색 제외·직접 링크로 관찰했다. 두 제품이 모두 인증·게시되기 전에는 Society 공개와 앱 허브의 Store 설치 동작을 전환하지 않는다. Apps 창의 Store 링크와 현재 사용자 패키지 관찰은 연결했으나 Windows 실기기 검증과 직접 설치·증분 업데이트 제공자는 미완료이다. 자세한 내용은 [Apps 메인 윈도우 계약](AppsMainWindow.md#2026-12-14-windows-store-연결과-직접-관리-경계)을 따른다.

## 5. Society 자체 업데이트 앱 트리 설치 작업자

- 완료 조건: `iiapp1` 앱 트리 차이를 받아 서명·해시를 검증하고, 실행 중이 아닌 보조 프로세스가 `/Applications/Society/Society.app`을 원자적으로 교체한 뒤 롤백 경로를 갖는다. 환경설정 또는 Apps 화면에서 Society 자체 업데이트를 시작할 수 있다.
- 관련 파일: `App/Society/Updates/SocietyUpdateController.*`, `App/Society/Updates/SocietyAccountUpdateFeed.*`, `App/Uninstaller/`(교체 보조 프로세스 후보), `tests/tst_societyupdate.cpp`, `tests/tst_societyupdate_feed.cpp`.
- 의존성: 서버에 Society 제품의 서명된 릴리스와 `iiapp1` 차이가 게시되어야 실제 동작한다. 공증된 릴리스가 전제이다. `[외부 필요: 서버 릴리스 게시, 공증]`
- 순서: 12-21~12-24.

## 6. Guild와 Organization 공급자

- 완료 조건: Storage의 Guild·Organization 항목이 공급자 인터페이스를 통해 멤버십과 공유 저장소 목록을 표시한다. 공급자가 없으면 현재처럼 연결 불가로 표시한다.
- 관련 파일: `App/Society/Native/NativeStorageServices.*`, `App/Society/Native/StorageMain.lvui`, `docs/NativeStorageView.md`.
- 의존성: 계정 서버에 Guild·Organization 멤버십과 공유 저장소 API가 없다. 클라이언트는 인터페이스와 가짜 공급자 검사까지만 할 수 있다. `[외부 필요: 서버 API 설계·구현, 사용자 결정]`
- 순서: 12-24~12-27.

## 7. 버전 1.0.0

- 완료 조건: `CMakeLists.txt`의 `project(Society VERSION 0.1.0)`을 1.0.0으로 바꾸고, README·문서의 "Society 0.1.0" 표기와 번들 버전, 설치기 버전을 맞춘다.
- 관련 파일: `CMakeLists.txt`, `README.md`, `docs/AppsMainWindow.md`, `docs/SingleAppBuild.md`.
- 의존성: 없음. 위 항목이 끝난 뒤 한다.
- 순서: 12-28.

## 8. 공증된 .pkg

- 완료 조건: iiSDKBuilder 설치기를 `Developer ID Installer` 인증서로 서명하고, Apple 공증과 스테이플을 마친다. `spctl -a -t install`과 `pkgutil --check-signature`가 통과한다.
- 관련 파일: `build/iiSDKBuilder/kits/macos-arm64/Release/installers/Society/Society.pkg`(산출물), iiSDKBuilder 설치기 서명 설정.
- 의존성: 이 Mac의 키체인에는 `Developer ID Application`과 `Developer ID Installer` 신원이 있다. 공증 제출용 notarytool 자격 증명(키체인 프로필 또는 App Store Connect API 키)이 있는지는 확인하지 않았다. 없으면 사용자가 제공해야 한다. 공증 제출은 Apple로 보내는 외부 발신이므로 사용자 승인 후 진행한다. `[외부 필요: notarytool 자격 증명, 제출 승인]`
- 순서: 12-28~12-30.

## 9. 검수

- 완료 조건: 검수 직원이 설치본에서 로그인, Congregation·Dreamscapes 라이선스 허가, 앱 설치·업데이트, Storage 기능, 알림을 확인한다. Congregation 0.2.0의 Society 로그인 문제는 이 단계 전에 해결한다.
- 순서: 12-30~12-31.

---
작성: Society 관리자 (Grok Bot) · 2026-12-09 19:45 KST
수정: Society 관리자 (Grok Bot) · 2026-12-09 20:15 KST · 알림 항목 진행 상태 추가
수정: Society 관리자 (Grok Bot) · 2026-12-09 20:30 KST · 업데이트 대상 일반화와 Storage 선택 진행 상태 추가
수정: Society 관리자 (Grok Bot) · 2026-12-09 20:50 KST · Storage 3.2 진행, SDK 요청 명세 연결
수정: Codex (OpenAI Codex) · 2026-12-09 21:21 KST · 설치기 인계를 증분 업데이트 완료 조건에서 제거하고 미완료 상태 명시
수정: Codex (OpenAI Codex) · 2026-12-09 22:09 KST · 직접 설치 경로와 증분 준비·미연결 적용 경계 기록
수정: Society 관리자 (Grok Bot) · 2026-12-09 22:30 KST · Windows 검증 환경을 12-08 10:02 결정(x64 랩탑)에 맞춤, 배포 범위 답변 대기 표시
수정: Society 관리자 (Grok Bot) · 2026-12-09 22:50 KST · 3.1 비연속 선택·편집 단축키와 3.3 기기 지정 전송 구현 기록
수정: Codex (OpenAI Codex) · 2026-12-10 07:46 KST · 앱 트리 적용·복구 진행과 남은 배포 조건 기록
수정: Society 관리자 (Grok Bot) · 2026-12-10 17:19 KST · Windows 배포 범위 확정(Store 공개 Society, 비공개 앱, 허브 설치·라이선스 검증)과 설계 문서 연결
수정: Society 관리자 (Grok Bot) · 2026-12-10 17:23 KST · 데몬 비동기 검증·7일 유예·다음 검증 폐기 결정 반영

## 작성·변경 기록

- 작성: Grok Bot (Society 관리자) | 2026-12-09T19:45:00+09:00 | 사용자 19:30 결정에 따른 Society 1.0 완성 계획 신설
- 변경: Grok Bot (Society 관리자) | 2026-12-09T20:15:00+09:00 | 알림 항목 진행 상태 추가
- 변경: Grok Bot (Society 관리자) | 2026-12-09T20:30:00+09:00 | 업데이트 대상 일반화 완료, Storage 3.1 첫 부분과 SDK 의존 항목 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-09T20:50:00+09:00 | Storage 3.2 격자 미리보기·상세 정보 진행과 iiSDK 요청 명세 연결 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-09T21:10:00+09:00 | 3.3 기존 전송 경로 조사, macOS 공유 시트 구현, 기기 지정 전송에 필요한 SDK 항목 기록
- 변경: Codex | 2026-12-09T21:21:00+09:00 | 제품 앱 증분 업데이트의 Society 직접 관리 완료 조건과 Windows 스토어 경계 명시
- 변경: Codex | 2026-12-09T22:09:00+09:00 | 앱 이미지 직접 설치와 증분 준비의 현재 상태 및 남은 배포·복구 의존성 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-09T22:30:00+09:00 | Windows 검증 환경을 결정 기록부 12-08 10:02 절(사용자 x64 랩탑, MSIX x64)에 맞추고 Windows 배포 범위를 사용자 답변 대기로 표시
- 변경: Grok Bot (Society 관리자) | 2026-12-09T22:50:00+09:00 | 3.1 비연속 선택·편집 단축키와 3.3 기기 지정 전송(iiSDK 직접 반영) 진행 기록
- 변경: Codex | 2026-12-10T07:46:41+09:00 | 앱 트리 적용·복구 진행과 남은 배포 조건 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-10T17:19:00+09:00 | 4항 Windows 배포 범위를 사용자 12-10 17:12 결정으로 확정하고 Windows 배포·라이선스 설계 문서 연결
- 변경: Grok Bot (Society 관리자) | 2026-12-10T17:23:00+09:00 | 4항에 데몬 비동기 검증, 7일 오프라인 유예, 다음 검증 때 폐기, 앱 안 체험판 결정 반영

---
수정: Codex (GPT-6) · 2026-12-14 13:25 KST · Windows Store 초안과 직접 관리 제공자의 현재 범위 반영

## 작성·변경 기록

- 변경: Codex | 2026-12-14T13:25:04+09:00 | 공동 게시 조건, Store 초안 설정, 앱 허브 연결과 미완료 직접 관리 경로를 기록.


## 2026-12-14 Windows 작업 인계

브로커의 Dreamscapes PFN을 실제 Store 값으로 반영하고 Windows 제품 디렉터리 이미지와 서버 채널의 일부를 작성했다. 직접 설치 제공자, 게시자 신뢰, 실행 잠금과 독립 작업자, 복구 및 자동 재실행은 미완료이며 Windows 전체 빌드·시험은 하지 않았다. Congregation과 Dreamscapes가 인증·게시되기 전까지 Store 게시 전환을 하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-14 13:54 KST · Windows 인계용 진행과 남은 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T13:54:05+09:00 | Windows 인계용 진행과 남은 검증 기록.
