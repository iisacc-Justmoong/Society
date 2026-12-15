# Society Windows 블록 확인 기록 (2026-12-14)

사용자 12-14 로드맵 블록 「Society Windows 스토어 배포와 앱 내 설치 제공자」의 확인 기록이다. 기준 커밋은 9e6593801120af78b0406ba64df3c3538fe380de이다. 작업 트리에는 커밋되지 않은 변경이 54개 파일에 있고, 아래 줄 번호는 별도 표기가 없으면 현재 작업 트리 기준이다. 소스와 릴리스 기록만 읽었고 코드 수정, 빌드, 커밋, 외부 제출은 하지 않았다. Windows 실기(iisaccWindows)는 오프라인이라 실행 증거는 없다. 확인하지 못한 항목은 "확인 필요"로 표시한다.

## 1. 12-31 필수 항목 상태

- (a) 자기 업데이트 뒤 자동 재실행
  - macOS: 구현되어 있다. `App/Society/Updates/ManagedApplicationWorker.mm:257`의 relaunchApplication이 설치본 신원을 다시 검증한 뒤 `open -n -a`로 새 인스턴스를 띄운다. `ManagedWorkerLoop.cpp:22`에서 적용 또는 롤백 직후 재실행을 호출하고 실패하면 relaunch_failed를 반환한다(`ManagedApplicationWorker.mm:460,466`). 단위 시험은 `tests/managed_application_update.cpp:42-79`이다. 계약은 `docs/UpdatePolicy.md:20-25`이다.
  - Windows: 없다. `CMakeLists.txt:255`에서 작업자 구현(.mm)이 APPLE에서만 추가되고, `ProductUpdateTargets.cpp:46,50`은 `.app` 경로만 대상으로 삼는다. `docs/AppsMainWindow.md:507`도 Windows 직접 관리 제공자가 없다고 적고 있다. 릴리스 노트 역시 Windows 자동 업데이트 불가라고 적는다.
  - 실제 사용자 설치에서의 macOS 재실행 검증 결과는 `build/codex-bundle-016-*.log`에 있는 것으로 보이나 이번에 읽지 않았다. 확인 필요.
- (b) 설치 권한과 라이선스 권한 경로
  - 설치 권한(Windows): `resources/distribution/windows-store.json`의 Dreamscapes는 installationAccess가 trial, Congregation은 free이고 둘 다 published가 false이다. `EnvironmentAppsModel.cpp:43,112`가 이 값을 읽는다. 게시 전에는 Store 설치 동작을 보이지 않는다(`docs/AppsMainWindow.md:503-505`). 계정 권한이 필요한 제품의 설치 권한 계약은 아직 연결되지 않았다(`docs/Society-Windows-Distribution-Licensing.md` 2026-12-14 절).
  - 설치·업데이트 허가(macOS): `SocietyAccountUpdateFeed.cpp:27-47`의 check와 grant가 서버 accountUpdates를 호출하고, 브로커의 update 작업이 이를 전달한다(`LocalLicenseBroker.cpp:275-338`).
  - 라이선스 허가: 데몬이 `Daemon/main.cpp:233`에서 로컬 브로커를 시작한다. Windows는 이름 있는 파이프이며 `LocalLicenseBroker.cpp:96-134`에서 잠금 파일과 파이프를 만든다. 연결 허용 판정은 `LocalLicenseBroker.cpp:64-66`(같은 사용자 확인 후 Store 패키지 패밀리 확인)과 `WindowsLicensePipe.h:38-50`, `Shared/WindowsPipePeer.h`의 allowedLicensePeer이다. 허용 패밀리는 `LicenseBrokerProtocol.h:20`의 단일 상수 하나뿐이다.
  - 문제 1: 커밋된 HEAD의 `CMakeLists.txt:398`은 자리표시자 iisacc.Dreamscapes_PENDING이다. 작업 트리(미커밋)의 `CMakeLists.txt:425-445`는 windows-store.json에서 확인된 패밀리 iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8를 가져오도록 고쳐져 있다. 미커밋이므로 이미 배포된 MSI(hotfix11)에 반영되었는지는 확인 필요.
  - 문제 2: 허용 패밀리가 Dreamscapes 하나이므로 Congregation과 MSI·직접 설치 앱은 Windows 브로커 연결이 모두 거절된다. 설계 의도인지는 확인 필요.
  - 문제 3: `packageFamilyPending()`(`WindowsLicensePipe.h:41`)은 정의만 있고 호출처가 없다. 자리표시자 상태를 빌드나 실행에서 막는 장치가 없다.
- (c) 공증된 macOS .pkg
  - 산출물 `build/iiSDKBuilder/kits/macos-arm64/Release/installers/Society/Society.pkg`가 존재한다.
  - 서명과 공증 상태: `pkgutil --check-signature` 실행이 Aborted로 끝나 확인하지 못했다. 공증 로그, notarytool 호출 스크립트, 스테이플 기록은 찾지 못했다. 공증 제출용 자격 증명 존재 여부도 확인하지 못했다. 모두 확인 필요.
  - `docs/Society-1.0-Plan.md` 8항은 공증을 12-28~12-30 일정, 사용자 승인 후 제출로 두고 있다. 제출은 하지 않았다.
  - 참고: README는 0.1.5 앱 이미지(ZIP)와 델타 적용 결과가 서명·공증·Gatekeeper 검사를 통과했다고 적는다. .pkg 설치기에 대한 기록이 아니다.

## 2. Windows 로그인 직후 종료 원인 후보

이 절은 소스와 릴리스 기록에 근거한 판단이며 실제 Windows 실행으로 확인한 것이 아니다. 사용자 보고(`docs/NativeStorageView.md:271`, 12-13 16:21 작성)는 hotfix10(12-13 18:51 KST 게시)과 hotfix11 이전 시점이고 충돌 기록은 없다. hotfix11 새 설치에서 같은 증상이 나는지부터 확인 필요.

정정: 제품 경험 관리자가 전달한 네이티브 계정 오버레이(`cmake/NativeAccountPlatform.cmake:3-9`)는 현재 주 창의 로그인 경로가 아니다. 주 창은 같은 장면 안에 계정 시트를 넣는다(`cmake/AppsMainAccount.cmake` 머리말, `AppsMainApplication.cpp:1750`). 오버레이 프레젠터는 `CMakeLists.txt:2928-2931`에서 WIN32이면 포함되지만 레거시 QML 계정 뷰가 있을 때만 소스에 들어간다(`cmake/NativeAccountPresenter.cmake:5-9`).

가능성 순서의 후보는 다음과 같다.
- 후보 1: 로그인 시트가 닫힐 때의 iiGUI Direct3D 투명 표면 문제(가장 유력, 근거 약함)
  - 근거: 로그인 직후 처음 일어나는 화면 변화가 계정 시트 닫힘과 accountState 갱신이다(`AppsMainApplication.cpp:2043-2058`). hotfix10 노트가 투명한 내부 Direct3D 위젯 표면 수정을 담았다(iiGUI db7ea7c). 사용자 보고는 그 이전이어서 이미 고쳐졌을 수도 있다.
  - 확인 실행: hotfix11을 새로 설치하고 로그인한다. 종료되면 이벤트 뷰어의 Windows 로그 > 응용 프로그램에서 Society.exe의 Application Error(오류 모듈 이름)를 본다. 덤프가 필요하면 HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps를 켜고 %LOCALAPPDATA%\CrashDumps를 본다.
- 후보 2: 계정 스레드의 잡히지 않은 예외로 인한 즉시 종료
  - 근거: 예외 처리 try/catch는 스레드 시작 람다 안에서만 있다(`AppsMainApplication.cpp:1851-2065`). 로그인 뒤 동작하는 슬롯(`AppsAccountAdapter.cpp:63-89`의 인증 변경 연결, 라이선스 관찰, `AppsMainApplication.cpp:2024-2040`의 업데이트 점검)은 보호되지 않는다. Qt 슬롯의 예외는 terminate로 이어지고 대화상자 없이 사라진다.
  - 확인 실행: PowerShell에서 Society.exe를 직접 실행해 stderr를 보고, 같은 이벤트 뷰어 항목에서 오류 모듈이 Qt6Core 또는 ucrtbase인지 본다.
- 후보 3: 세션 저장소와 저장 루트 문제
  - 근거: 로그인 시 세션이 암호화 그룹 저장소에 쓰인다. 저장소 열기 오류는 무시된다(`AppsMainApplication.cpp:1858-1860`의 (void) 호출). hotfix9 노트에 원인 미확정인 private-storage-root 오류가 있다. 저장소 구현의 SDK 소스(GroupSessionStore)는 /Volumes/Workspace/SDK/iiSocietyHelper 작업 트리에서 찾지 못했다. 확인 필요.
  - 확인 실행: %LOCALAPPDATA%\iisacc\Society와 %LOCALAPPDATA% 아래 브로커 디렉터리(`LocalLicenseBroker.cpp:50-57`)의 생성 여부와 최종 수정 시각을 로그인 전후로 비교한다.
- 후보 4: 로그인 후 사진 갤러리의 HWND 영역 생성
  - 근거: 사진은 인증된 계정에서만 활성화된다. Windows는 `cmake/NativePhotoPlatform.cmake:5`에서 사진 오버레이가 켜지고 `PhotoWindowsDriver.cpp:89`가 자식 HWND를 만든다(표시는 `AppsMainApplication.cpp:1506`). Photos 화면을 열었을 때만 발생하므로 단순 로그인 종료와는 거리가 있다.
  - 확인 실행: 로그인 뒤 Photos를 열지 않고 종료되는지 본다.
- 후보 5: 데몬 쪽 종료(앱 창 종료의 직접 원인 가능성은 낮음)
  - 근거: 데몬은 수명주기 게이트나 업데이트 게이트 실패 시 즉시 return 1이다(`Daemon/main.cpp:56,71,75`). 로그인으로 세션 저장소가 바뀌면 AccountRecordWatcher 경로로 라이선스 사전 준비를 한다(`Daemon/main.cpp:225-237`). 브로커 시작 실패는 3초마다 재시도한다(`main.cpp:236-237`).
  - 확인 실행: 로그인 전후 tasklist에서 SocietyDaemon.exe 유무를 본다.
- 후보 6: Store 패키지 패밀리 자리표시자(원인일 가능성 낮음)
  - 브로커가 모든 연결을 거절할 뿐 Society 앱을 종료시키는 코드는 없다(`LocalLicenseBroker.cpp:66`, 거절 시 `socket->disconnectFromServer()`).
- 로컬 시계 보조 판정: Windows 부팅 식별자는 벽시계-GetTickCount64 차이를 10분 단위로 나눈 근사값이다(`LicenseVerification.cpp:255-257`). 종료 원인이 아니라 오탐 가능성이 있는 별도 위험이다.

## 3. Windows Store 등록과 앱 내 설치 제공자

- 이미 있는 것
  - 배포 카탈로그 `resources/distribution/windows-store.json`(Store ID와 패밀리 이름 확인값, 둘 다 published false).
  - Store 상세 페이지 열기(`AppsMainApplication.cpp:230-233`의 ms-windows-store 처리)와 설치된 패키지 패밀리 관찰(`docs/AppsMainWindow.md:505`).
  - 데몬 로그인 항목 조각 `App/Daemon/platform/windows/StartupTask.appxmanifest.fragment.xml`(TaskId SocietyLicenseDaemon, 주석상 MSIX 매니페스트에 병합할 조각이다).
  - Windows 데몬 시작 `Native/NativeWindowsDaemon.cpp`, MSI 제거 위임 `Uninstaller/UninstallWindowsMsi.cpp`(msiexec /x /passive).
  - Partner Center에서 Society·Congregation·Dreamscapes 모두 미제출 상태로 확인했고, 패밀리 이름은 Congregation iisacc.com.Congregation_y6p2zgw9ndvp8, Dreamscapes iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8, Society iisacc.com.Societybyiisacc_y6p2zgw9ndvp8이다(`docs/Society-Windows-Distribution-Licensing.md`).
- 남은 것
  - MSIX 패키징: 저장소에 MSIX 매니페스트와 패키징 스크립트가 없다(msix, appxmanifest, signtool 검색에서 위 조각 하나만 나옴). 현재 Windows 배포물은 iiSDKBuilder의 CPack WiX MSI이다(`SDK/iiSDKBuilder/src/Build/Installer.cpp:105-108`). 확인 필요: MSIX 생성 경로를 어디에 둘지.
  - 실제 Store 제출·인증·게시, 그 뒤 published true 전환, 가격 스케줄.
  - 빌드에 확인된 Dreamscapes 패밀리 반영(미커밋 CMake 수정의 커밋)과 브로커 허용 목록 확장.
  - Windows 직접 관리 제공자(앱 트리 증분, 잠금, 복구, 자동 재실행)와 Society 자체 업데이트 방식(`docs/AppsMainWindow.md:507`).
  - 계정 권한 기반 설치 계약, 실제 Windows 기기에서의 Store 페이지·설치 관찰·실행 검증.
- 결정된 정책: Store 등록은 공개이되 검색에서 제외하고 직접 링크로만 연다. 문서 기준으로 이 설정은 Congregation과 Dreamscapes 초안에 이미 적용되어 있고, Society 초안은 가격 0, 공개·검색 가능, 인증 후 수동 게시이다(`docs/AppsMainWindow.md:509`). Society 자신도 검색 제외로 할지는 확인 필요.

## 4. winget·무료 다운로드 목록용 배포 사실

- 공개 HTTPS 직접 설치 파일: https://github.com/iisacc-Justmoong/Society/releases/download/windows-v0.1.8-preview-20261213/Society-0.1.8-windows-x64-hotfix11.msi (gh release view로 확인, 릴리스는 prerelease, 게시 2026-12-12 18:46 UTC).
- SHA-256: 74e23cdc822a4cab5ac594f7729dd6c4dbdfaaa23ec55357047cfebef7635c67 (릴리스 asset digest와 노트가 일치).
- 크기: 141,674,750바이트. 버전: 0.1.8(Windows x64 기술 프리뷰, hotfix11). MSI 12종이 있고 나머지는 Superseded 또는 알려진 충돌 표시이다.
- 코드 서명: 아니오. 릴리스 노트에 "The installer is not digitally signed."라고 적혀 있다. 저장소와 iiSDKBuilder에 signtool 사용 흔적은 없다.
- 무음 설치(msiexec /i ... /qn): 확인 필요(미검증). CPack WiX 생성기가 만든 표준 MSI이고 생성 설정(`Installer.cpp:92-109`)에 사용자 정의 동작이 없어 가능성은 높지만 실제 실행하지 않았다. 릴리스 노트는 기존 사용자별 0.1.8 설치를 업그레이드한 점검만 적고 무음 설치는 언급하지 않는다. 설치 범위(사용자별 또는 전체)도 확인 필요.
- 영문 설명 3문장: Society is the desktop hub for iisacc apps and the shared storage they use. It shows the iisacc products on your device with install and update options, and signs you in with your iisacc.com account, which also supplies local license checks to the other iisacc apps. It lets you browse your Society container as files and photos and syncs them between your own devices on the same account.
  - 근거는 README와 Society 문서이다. 위 설명은 macOS 중심 기능을 포함하며 Windows 미리보기에서는 앱 설치 제공자, 자동 업데이트, 시스템 공유, Dokan 드라이브가 동작하지 않는다(릴리스 노트). 목록 등재 문구에 Windows 한정 사항을 넣을지는 확인 필요.
- winget 요건 판단: 안정 릴리스가 아닌 prerelease이고 미서명이므로 SmartScreen 경고와 검수 지연이 예상된다. 이것은 소스 근거 없는 일반 판단이므로 확인 필요.

## 작성·변경 기록

- 작성: Grok Bot (Society 관리자) | 2026-12-14T20:50:00+09:00 | 12-14 Windows 블록 확인 기록
