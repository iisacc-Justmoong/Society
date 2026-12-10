<a id="society-desktop-dashboard"></a>

# Society 데스크탑 대시보드

## 공용 안내창

`Main.qml`의 `dashboardNotice`는 `LV.Alert`를 사용하며, 아이콘 숨김과 단일
확인 버튼만 지정한다. 크기·폰트·모서리를 앱에서 재정의하지 않는다.
[LVRS 원본 Alert 658:229](https://www.figma.com/design/0GkItQYSNIR0lZ3iJhfJzc/Layerd-Visual-Render-System?node-id=658-229)의
폭 500, 제목 26, 본문 13, 버튼 높이 56을 논리 픽셀로 사용한다. DPR 2인
Retina 화면 캡처의 1000 픽셀 폭은 이중 확대가 아니다. 390 폭의 창에서는
좌우 24 여백을 확보해 카드가 342로 줄어든다.

Society의 프라이머리 컬러는 녹색 `#57965C`이며 Alert의 확인 버튼과 아이콘도
이 앱 강조색을 따른다. Figma의 파란색은 기본 테마의 예시이며 Society의
브랜드 색상을 대체하지 않는다. 배경 유리 효과는 LVRS 창의
`materialBackdropSource`를 사용한다. `Society.Drive`의
`noticeKeepsFigmaGeometryAndMaterial`은 1440×900, 800×600, 390×844 창에서
실제 안내창의 크기·글자·색상·배경 캡처 경로와 확인 버튼 닫기를 검증한다.
`SOCIETY_ALERT_CAPTURE_DIR`를 `build/` 아래 경로로 지정하면 각 화면의
PNG와 논리 치수·DPR JSON을 저장한다. GPU 유리 효과는 LVRS의 네이티브
Metal 픽셀 검사로 별도 검증하며, 호스트의 좁은 창 검사는 모바일 실기기
검증과 구분한다.

## 화면 구성

Society 데스크톱의 기본 화면은 [Figma 18:14](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=18-14)의 대시보드 디자인이다. `Main.qml`의 `LV.ApplicationWindow`가 창과 컨트롤러·대화상자를 소유하고, `SocietyView.qml`을 공개 `content` 슬롯에 전달한다. 창의 프레임·닫기·최소화·최대화와 이동·크기 조절은 LVRS가 소유하며 앱이 창 제어 버튼을 직접 그리지 않는다.

앱 전역 상단 바는 높이 56 px의 한 행이다. 기본 `LV.ApplicationWindow` 배경 위에 [Figma 940:8700](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=940-8700)의 LVUI 아이콘 세그먼트 9개, 300×22 px 검색창, 22×22 px 알림, 맨 오른쪽 40×40 px 원형 `LV.Avatar`를 배치한다. 세그먼트는 Environment·Tasks·Library·Space·Apps·Service·Community·Learning·Hosting 순서다. 오른쪽 항목 간 간격은 8 px이며 창 오른쪽에 12 px를 남긴다. 로그인 상태에서 iiAccountManager `Account.avatarUrl`을 표시하며 이미지가 없거나 아직 로드되지 않았거나 로드에 실패하면 Figma의 20×20 px 기본 사용자 실루엣을 표시한다. Avatar는 버튼으로 키보드와 포인터로 계정 창을 연다. 검색과 알림은 기존 실제 조회와 오류·빈 상태 안내를 유지한다. Tasks는 기존 Tools 화면을 열며 View → Tools 메뉴와 Command+2(macOS) 또는 Ctrl+2, 모바일의 기존 Tools 탭도 유지한다. Apps는 기존 All apps를 열고, Service·Community·Learning은 아직 연결된 서비스가 없음을 알린다.

상단 세그먼트는 LVUI의 무테 버튼과 녹색 선택 상태를 사용하며 현재 화면만 선택한다. 기존 Tools 화면에서는 Tasks, Storage에서는 Library, 앱 카탈로그에서는 Apps를 선택하고 대시보드와 기기 파일 탐색은 Environment에 포함한다. `Society.ToolbarSegmentAppearance`는 단일 선택 상태를, `Society.TasksNavigation`은 Tasks의 포인터·키보드 접근, 기존 도구 진입과 화면 전환 후 상태 유지를 검사한다. 생성된 위젯과 Qt 창의 연결 경계는 [네이티브 내비게이션](NativeNavigation.md)에 설명한다.

데스크톱 콘텐츠를 창 위쪽에서 바로 시작하고, `nativeTitleBarHeight`를 상단 바 높이에 연결해 macOS의 실제 창 버튼과 탭·검색·알림·계정 버튼의 중심을 맞춘다. 214×22 px 세그먼트는 행의 세로 중앙에 배치한다. `nativeTitleBarControlsRect` 오른쪽에 8 px 여백을 두어 탭과 창 버튼이 겹치지 않도록 한다. 전체 화면에서는 네이티브 버튼 예약 폭을 없애며, 복귀와 크기 변경은 LVRS가 처리한다. `windowDragHandleHeight`는 같은 행 전체를 덮고 `windowDragExclusionItems`로 탭·검색·알림·계정·Storage actions 영역을 제외하여 클릭과 입력을 보존한다. 좁은 창에서는 검색창이 숨겨진다. 모바일은 기존 안전 영역과 내비게이션 구조를 유지한다. [모바일 레이아웃](MobileViews.md)을 참조한다.

`SocietyDriveTests globalToolbarMatchesFigmaAndRoutesActions toolbarSharesWindowControlsRow toolbarAvatarTracksAccountProfileAndFallback`는 헤더·9개 세그먼트·검색·알림·Avatar의 위치와 치수, Tools 메뉴와 단축키, 계정 창과 드래그 충돌, 프로필 이미지와 기본 실루엣 전환을 검사한다. Cocoa 전용 검사는 AppKit 창 버튼의 실제 위치도 비교한다. `SOCIETY_GLOBAL_TOOLBAR_CAPTURE_DIR`로 테스트 창과 헤더 캡처를 저장할 수 있다. 과거 `mobileViewsShareDesktopContentAndKeepState`의 iOS·Android 모의 레이아웃 검색 닫기 터치 실패는 `build/global-toolbar/mobile-baseline.log`에 기록되어 있다.

대시보드 콘텐츠는 [Figma 18:14](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=18-14)를 기준으로 한다. 왼쪽 170 px 사이드바와 가운데 Workspace에는 에이전트 입력, Recent files, Files 목록, Generation history를 순서대로 배치하고 넓은 화면 오른쪽에 Activity와 Approvals를 표시한다. 좁은 화면에서는 상태 패널이 본문 아래로 이동한다. 최근 파일과 생성 이력은 기존 `LV.Card.File` Small/Brief와 비동기 데이터 모델을 사용하며, Files는 기존 `FilesBrowser`와 준비된 컨테이너의 Files 경로를 재사용한다. 폴더 진입은 DriveController의 경계 확인을 거치며 초기 복제가 미완료일 때 목록을 열지 않는다. 홈에는 캘린더를 표시하지 않고 Calendar와 Activity 사이드바 경로에서 각각 별도 화면을 연다. 패널은 공용 ApplicationWindow 배경을 드러내고 LVRS 토큰으로 경계를 그린다.

에이전트 입력은 초안을 보존하며 호스트가 세션을 연결하고 `agentAvailable`을 켰을 때만 `agentPromptRequested`를 방출한다. 현재 Society에는 입력에 연결된 모델·세션 실행기가 없으므로 Send·Stop·Review를 비활성화하고 미연결 상태를 표시한다. 미연결 상태를 빈 실행 이력이나 성공으로 표현하지 않는다.

- `Dashboard`는 기본 화면이다. Tasks 세그먼트, View 메뉴 또는 단축키로 여는 기존 `Tools`는 [도구 카드 목록](Tools.md)을 열며, 카드 선택 후 이미지 빠른 작업 또는 모델 병합 화면으로 진입한다. Library는 Storage의 Files 최상위 폴더를 바로 열며 사이드바로 Society 드라이브의 9개 영역을 탐색한다. 모델 가져오기·OS 드라이브 연결도 유지한다. 탭 전환으로 병합 설정, 프롬프트, 종횡비, 생성 수량을 초기화하지 않는다. Library를 다시 누르면 이전 영역·하위 폴더에서 Files 최상위로 돌아온다.
- `View all files`는 각각 Storage의 Files와 Generation History를 연다. 카드 클릭과 키보드 활성화는 기존 DriveController의 경계 검사를 거쳐 파일을 연다. 우클릭 또는 호버·키보드 포커스 시 나타나는 카드 메뉴에서 `Open`과 `Reveal in Storage`를 선택할 수 있으며, 후자는 파일의 부모 폴더를 Storage에서 연다.
- Recent files의 `View all files`로 여는 Storage Files 목록은 수정 시각 오름차순으로 배치한다. 오래된 파일은 위쪽, 최신 파일은 아래쪽에 있고 최초 조회와 레이아웃 완료 후 최하단을 표시한다. Files의 하위 폴더에도 같은 동작을 적용하며 폴더를 먼저 표시한다. 자동 갱신 시 과거 파일을 탐색하던 위치와 선택을 보존하고, 최하단에 있으면 새 최신 파일을 따라간다.
- 사이드바는 Workspace·Projects·Calendar·Activity·People과 실제 Guilds·Organization 목록으로 구성한다. Workspace는 대시보드 맨 위로, Calendar는 월간 캘린더로, Activity는 선택 날짜의 전체 활동 목록으로 이동한다.
- 기기 탐색의 `Browse`는 기존 계정의 네트워크 기기 파일을 연다. `Environment` 세그먼트는 대시보드로 돌아가고, `Apps`는 기존 앱 카탈로그의 All apps를, `Hosting`은 환경 화면의 호스팅 정보를 연다. Preferences의 `Ctrl+,`(macOS의 Command+,)도 유지한다.
- Search는 이름·Society 내부 경로를 대소문자 구분 없이 검색하고 Dashboard를 표시한다. 빈 입력은 전체 최근 목록으로 돌아간다.
- 탐색 항목은 실제 접근성 이름을 제공하며 라이브러리의 임시 상세 설명을 화면 읽기 프로그램에 노출하지 않는다.
- 760 px 미만에서는 사이드바를 숨기고, 카드는 크기를 유지하며 각 목록 안에서 가로 스크롤한다. 목록은 영역 밖을 클리핑하고 방향키·Home/End 탐색을 지원한다. 700 px 미만에서는 도구 모음의 검색을 숨긴다. 모바일도 Dashboard로 시작하고 같은 데이터 모델로 검색한다. 760 px 미만에서는 5개 탭을 하단에, 검색·계정·탐색 패널 버튼을 상단에 표시한다. 숨겨진 사이드바는 탐색 시트에서 사용할 수 있으며 호스트 모드는 제공하지 않는다.

`DashboardFiles`는 iiSocietyContainer의 유효한 드라이브에서 `Files/`와 `Generation History/`만 조회한다. Recent files는 `Files/` 및 그 하위 폴더의 파일만 표시하고, Generation history는 `Generation History/` 바로 아래의 이미지 파일만 표시한다. 두 목록은 출처가 분리되어 있어 생성 이미지가 더 최신이어도 Recent files에 섞이지 않으며, `Files/`가 비어 있으면 Recent files도 빈 상태이다. `Files/` 안의 이미지는 다른 파일과 동일하게 Recent files에 포함한다. Photos·Models·Deleted·Asset Library 등 다른 영역은 두 목록의 조회 대상이 아니다. QtConcurrent 작업 스레드에서 파일을 읽고 수정 시각 내림차순으로 정렬하며, 데스크톱·모바일 모두 각 목록의 상한은 20개이다. 검색은 각 영역의 전체 스냅샷에 먼저 적용한 뒤 최신 20개까지 표시하므로, 처음 표시되지 않은 파일도 검색할 수 있다. `View all files`로 여는 Storage 전체 목록에는 이 대시보드 상한을 적용하지 않는다. 이력의 JSON과 이전 앱별 하위 폴더, 심볼릭 링크, 숨김 파일은 제외한다. 빈 경로·상대 경로는 작업 디렉터리를 열지 않는다. 컨테이너가 바뀌면 진행 중 조회를 취소하고 이전 결과를 폐기한다. `Dashboard`는 필수 `DashboardFiles viewModel`을 주입받고 생성될 때 현재 저장소를 다시 조회한다. 단, 뷰모델이 이미 조회 중이면 같은 조회를 한 번 더 시작하지 않는다. 경로가 같은 뷰모델로 화면을 재생성해도 최신 스냅샷을 읽으며, 앱 재실행·Dashboard 복귀·창 재활성화·모델 가져오기 완료 시에도 갱신한다. 조회 경로는 로컬 드라이브에 직접 연결하므로 네트워크 준비 신호를 기다리지 않는다. 다만 SDK가 아직 공개하지 않은 초기 복제본(`isReady() == false`)은 표시하지 않는다. 뷰모델은 manifest와 대상 디렉터리·파일을 감시해 추가·수정·삭제와 원자적 교체를 150 ms 단위로 모아 다시 조회한다. 컨테이너 전환 시 감시·예약 갱신과 이전 작업을 해제하며, 조회 중 중복 요청은 다음 조회 한 번으로 합친다. 내용이 같은 스냅샷은 목록을 교체하지 않는다. 화면 제목은 `Recent files`, `Generation history`이며 저장 디렉터리명 `Generation History`는 유지한다. 별도 인덱스·프롬프트·생성 요청 파일을 드라이브에 쓰지 않는다.

카드에는 실제 파일명과 로컬 수정 날짜(`yyyy-MM-dd`)를 표시한다. 이미지 파일은 경계를 확인한 로컬 파일 URL을 `LV.Card.previewSource`에 전달하며 LVRS가 카드 전체에 맞춰 중앙 크롭한다. 비이미지 파일과 읽을 수 없는 이미지는 LVRS의 기본 미리보기 아이콘을 사용한다. Figma의 예시 사진·파일명·날짜를 제품 데이터에 하드코딩하지 않으며, 데이터가 없으면 빈 상태를 표시한다. 네트워크에 연결된 경우에만 기기 상태를 `Online`으로 표시한다.

미리보기 URL에는 수정 시각·파일 크기 버전을 붙인다. 같은 경로의 이미지가 교체되어도 Qt의 이전 이미지 캐시를 재사용하지 않고 변경된 썸네일을 읽는다.

Tools 탭 최상단의 QuickGenerate는 [Dreamscapes 203:6930](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=203-6930)의 원래 compact 구성으로 복원하였다. 상단 Prompt 입력란과 하단 Image·화면비·생성 수량 드롭다운 및 오른쪽 Generate를 LVRS로 구성한다. 다섯 화면비와 1~1000 범위의 기존 수량 목록을 다시 선택할 수 있다. 기본값은 Image·1:1·1개이며 `generateRequested(prompt, mediaType, aspectRatio, count)`를 ToolsView → SocietyView → Main으로 전달한다. 기존 Image/Video 선택, 탭 전환 시 초안 보존과 생성 공급자 미연결 안내는 유지한다. 레이아웃과 검증 범위는 [MobileViews.md](MobileViews.md)를 참조한다. Guild·Organization의 서비스 연결은 기존 안내를 유지한다.

캘린더는 Qt 비의존 C++23 SDK `iiCalendarIntegration`(ICU·SQLite)를 사용한다. 파일 조회와 캘린더 조회에는 Qt 6.8.3의 Concurrent 모듈을 연결한다. 동일한 Qt 배포·라이선스·유지보수 범위이며 앱 자체 도메인인 카드 데이터만 C++로 구성한다.

이전 홈 배치의 카드 회귀 기록은 `SocietyDriveTests dashboardCardRowsMatchFigmaAndRemainInteractive`에 있다. 1440/760/390 px 폭에서 Figma 좌표·140×160 크기·8 px 간격, 이미지 크롭, 날짜, 가로 스크롤, 카드 클릭·Space·Enter, 메뉴의 열기·부모 폴더 이동, 빈 검색 결과를 확인한다. `SOCIETY_DASHBOARD_CARDS_SCREENSHOT_PATH`로 캡처 위치를 지정할 수 있고, 선택적인 `SOCIETY_DASHBOARD_CARDS_PREVIEW_PATH`는 테스트용 참조 사진에만 사용한다.

`SocietyDriveTests dashboardListsShowAtMostTwentyFiles`는 파일 25개와 그보다 최신인 생성 이미지 25개를 준비해 데스크톱·모바일의 실제 Main 화면에서 출처 분리, 목록별 20개 상한, 최신순 정렬, 마지막 카드까지의 가로 탐색을 검사한다. 상한 밖의 파일 검색, 영역별 검색 결과와 검색 해제 후 복원을 함께 확인한다. `dashboardFilesUseRealDriveDataAndRejectStaleRoots`는 5개 최근 파일·15개 생성 이력, 하위 폴더의 이미지, 두 영역의 동일한 파일명, 다른 저장 영역 제외, 생성 이력만 존재하는 컨테이너를 검사한다.

Storage 시간순 탐색은 `SocietyDriveTests viewAllRecentFilesOpensStorageAtTheNewest`에서 실제 버튼 클릭, 파일 이름과 반대인 수정 시각 순서, 초기 최하단 위치를 검사한다. `SOCIETY_RECENT_STORAGE_SCREENSHOT_PATH`로 해당 화면을 캡처할 수 있다. `SocietyGuiTests chronologicalFilesOpenAtTheNewestAndPreserveBrowsing`는 새 파일 추가·삭제와 수정 시각 변경 후 선택·스크롤 복원, 최하단 추적, 빈 폴더 왕복과 이름순 복귀를 검사한다. 새 파일 도착 후 비동기 조회와 예약된 위치 복원이 끝난 것을 확인한 다음 과거 파일 탐색을 재현하여 이전 레이아웃의 `atYEnd` 값으로 검사가 앞서 진행되지 않도록 한다.

검증: `Society.Drive`에서 기본 창 프레임 유지, `content` 슬롯의 뷰 소유 관계, 상단 바의 y=0·높이 56 px·컨트롤 중심선, 1440/760/360 px 폭에서 Tools 메뉴·단축키와 Storage 탭 클릭, 검색 입력의 드래그 영역 충돌 방지, Dashboard·Tools·Storage 화면 전환·접근성 상태, 파일 정렬·검색·이미지 이력·링크/외부 경계·빈 경로·취소 후 오래된 결과 폐기, 생성 수량 옵션·스크롤·요청 전달, 세 화면 왕복 시 상태 보존, 기존 탐색·드롭·Preferences 동작을 검사한다. 빌드와 `Society_qmllint`, 실제 macOS 창의 화면 비교도 수행한다.

모바일 회귀 검증은 `SocietyDriveTests mobileViewsShareDesktopContentAndKeepState mobileStorageKeepsSectionsActionsAndGalleryReachable`로 실행한다. 실제 Main을 모바일 레이아웃으로 열어 320×568, 390×844, 844×390, 1024×768에서 탭 전환·터치·검색·상태 보존·작업 시트·Models 뒤로 이동과 갤러리의 가용 높이를 확인한다. `SOCIETY_MOBILE_SCREENSHOT_DIRECTORY`는 이 테스트의 화면 캡처 디렉터리이다. 이 검증은 호스트 Qt에서 모바일 레이아웃을 실행하며, 실기기의 안전 영역·키보드·사진 권한 검증과 구분한다.

초기 데이터 회귀 검증은 `dashboardLoadsLocalFilesWhileNetworkMirrorIsPending`, `dashboardCreationRefreshesTheInjectedViewModel`, `dashboardObservesLocalAdditionsEditsAndRemovals`이다. 네트워크 준비와 무관한 기존 로컬 파일 표시, 동일 뷰모델로 화면 재생성, 실제 폴더·파일 추가/수정/삭제, 초기 복제본의 공개 전후 전환과 제목 대소문자를 확인한다. 카드·모바일 크기 테스트도 수동 배열 대신 실제 컨테이너의 뷰모델을 사용한다.

UI Automation을 사용할 수 없는 실기기는 기본 OFF인 `SOCIETY_DASHBOARD_RUNTIME_PROBE` 빌드와 실행 환경 `SOCIETY_DASHBOARD_PROBE=1`로 검증할 수 있다. 최대 30초 동안 실제 뷰모델과 화면 목록의 개수, 첫 목록 표시 시각, 제목·미리보기 상태를 읽고 앱 Documents에 `dashboard-probe.json`·`dashboard-probe.png`를 저장한다. 저장소 내용·계정·동기화 설정은 바꾸지 않으며, 검증 후 이 옵션을 끈 일반 빌드를 설치한다.

## Dreamscapes 공유 생성 기록

`DashboardFiles`의 조회·감시 구현은 `iiSocietyContainer::Gui`로 이동했다. 앱의 동명 클래스는 QML 등록 래퍼이며 기존 대시보드 동작을 유지한다. Dreamscapes도 같은 SDK의 `generationHistory`를 QuickGenerate 아래에서 표시한다.

`View all`이 여는 `society://generation-history`는 Society의 `showStorage("generation-history")`에 연결되며 열린 창을 전면에 표시한다. `cmake/ApplicationLinks.cmake`가 Apple URL scheme과 Android intent filter를 기존 패키지 설정에 추가하고 Linux desktop entry도 같은 scheme을 등록한다. 다른 저장소 경로나 사용자 자격 증명은 URL로 받지 않는다. SDK URL 테스트 및 실제 앱 실행 인수와 MCP 상태 조회로 Generation History 이동을 검사한다.


## iiCalendarIntegration 대시보드

[Figma 62:2386](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=62-2386)의
월간 캘린더와 일별 상세 패널을 대시보드 최상단에 구현했다. 1440 px 데스크톱에서
사이드바 교체 후 캘린더는 803×370, 상세 패널은 355×370이며 간격은 10이다. 부모의 콘텐츠 여백 24와
캘린더 내부 여백 10을 사용한다. 캘린더 영역의 가용 폭이 700 미만이면 370 높이의
두 패널을 세로 배치하고 기존 대시보드 전체 스크롤로 캘린더와 파일 목록에 접근한다.
글꼴·버튼·체크박스·아이콘은 설치된 LVRS를 사용한다. 테마의 녹색 강조색을 유지한다.

- 월 이전/다음, Today, 날짜 선택, 상세 패널의 일 이전/다음, 날짜 방향키 탐색을 제공한다.
- 월 그리드는 `iiCalendarIntegration::makeView`의 월요일 시작 42칸이다. 선택 날짜는 녹색 배경,
  오늘은 외곽선, 해당 날짜의 일정은 점으로 표시한다. 날짜·DST·반복 일정 계산은 SDK가 수행한다.
- `iiCalendarIntegration::dayDetails`의 Events·Tasks·Activity·Files를 2/2/1/1개로 미리 보여준다.
  Notes·Reminders도 값이 있으면 표시한다. `View all`은 같은 패널에서 전체 목록을 열며
  100개 단위 이전/다음 페이지로 최대 SDK 조회 한도 내의 모든 항목에 접근한다.
  항목 선택 시 설명, 정확한 시작/종료 시각, 위치, 참가자·첨부 개수를 확인한다.
- 작업 완료는 SQLite에 revision 조건으로 저장한다. 충돌은 오류로 표시하고 타 변경을
  덮어쓰지 않는다. 반복 작업은 SDK에 개별 회차 완료 모델이 없으므로 체크박스를 비활성화한다.
- 첨부파일은 현재 Society 컨테이너 안에 실제 존재하는 파일만 기존 파일 열기 동작으로
  전달한다. 외부 URL·상위 디렉터리 이탈·심볼릭 링크는 열지 않는다.
- 임의의 일정과 Figma 예시 파일은 테스트 픽스처에만 사용한다. 실제 데이터가 없으면
  날짜별 빈 상태를 표시하며 사용자 데이터베이스에 데모를 자동 삽입하지 않는다.

`DashboardCalendar`는 Society의 Qt 표현 계층이다. SDK는 Qt/QML에 의존하지 않으며,
QML에서 JavaScript Date나 부동소수점 epoch로 일정을 계산하지 않는다. 정확한 시각과
revision은 문자열로 전달하여 18자리 초 소수부·64비트 정수가 손실되지 않는다.
기본 시간대는 생성 시 OS 시간대이며 `timeZone`·`calendarSystem` C++/QML 속성으로
변경할 수 있다. 현재 디자인의 기본 화면은 Gregorian 달력이며 역법 선택 UI는 추가하지 않았다.

조회는 QtConcurrent에서 실행한다. 컨테이너·날짜 변경 시 이전 요청의 결과를 폐기하고
중복 요청은 다음 한 번으로 합친다. 대시보드가 활성인 동안 30초마다, 대시보드 복귀 시
갱신한다. 컨테이너가 최초 복제를 마치면 파일 모델의 갱신을 통해 다시 연결한다.
일별 총수와 첨부파일은 SDK의 중복 제거 규칙을 사용한다. SDK 조회 한도를 초과하면
오류를 표시하며 결과를 조용히 잘라내지 않는다.

SQLite 경로는 선택한 `.societycontainer/.society-runtime/calendar/<SHA256(containerId)>.sqlite`이다.
외부 AppData 경로나 환경 변수 지정 디렉터리에 새 일정 파일을 생성하지 않는다.
드라이브 경로 이동 후에도 동일 식별자의 데이터는 유지하고 다른 컨테이너의 일정은 격리한다.
SQLite/WAL 파일을 일반 파일 동기화에 넣지 않으며 **현재 일정은 기기 로컬 데이터**이다.
외부 캘린더 공급자, OS 일정 가져오기, 원격 일정 동기화는 이 구현에 포함되지 않는다.
일정 생성·편집은 아래 독립 Calendar 작업 화면에서 제공한다.
기존 SDK 소비자는 `databasePath`의 `iiCalendarIntegration::Store::put`으로 이벤트·
할 일·활동·메모·알림·첨부를 기록하고 `refresh()`로 화면에 반영할 수 있다.

### 독립 Calendar 작업 화면

Dashboard 사이드바의 **Calendar**는 홈의 작은 월간 위젯과 별개인 작업 화면을 연다.
Home으로 돌아가면 기존 파일·생성 기록과 작은 위젯을 그대로 사용할 수 있다. Activity는
기존 활동 목록을 연다. 사이드바 아이템의 trailing chevron은 표시하지 않는다.

기준 Figma는 Week `623:4007`, Day `623:4008`, Month `623:4009`, Year `623:4010`,
Quick add `623:4011`이다. 1600×960 창에서 전역 툴바 56, 사이드바 204, 간격 16을
유지하며 작업 영역은 1380 폭이다. 작업 헤더는 64 높이이며 왼쪽 컨텍스트 248,
중앙 가변 영역, 오른쪽 상세 288을 사용한다. 배경 패널을 추가하지 않고
LVRS ApplicationWindow 및 Theme 토큰과 LVRS 입력·버튼·체크박스·세그먼트를 사용한다.
창이 좁아지면 캘린더·작업 목록과 이벤트 상세를 Drawer로 열고, 편집 폼은 창 안에서 스크롤한다.

- Day/Week는 24시간 스크롤 시간표이며 최초 위치는 08:00이다. 시간 중첩 일정은 열을
  나누고 여러 날짜에 걸친 일정은 날짜별 구간으로 표시한다. 종일 일정은 별도 줄이다.
  빈 시간표를 두 번 누르면 해당 날짜·시각의 새 일정 폼이 열린다.
- Month는 월요일 시작 42칸이다. 셀에서 보이지 않는 일정은 `+N more`로 Day에 접근한다.
  Year는 12개 월을 3열로 배치하며 날짜를 누르면 Day로 전환한다.
- 왼쪽 미니 달력, 이전/다음/Today, 캘린더 표시 필터, 향후 7일 일정, 선택일 작업 완료를
  연결한다. 표시 필터와 보기 전환은 일정을 수정하지 않는 세션 상태이다.
- 일정 선택 시 시간·위치·주최자·참여자·알림·반복·바쁨 여부·메모·기존 첨부를 표시한다.
  Join call은 HTTP(S) 링크만 열며 기존 첨부는 현재 컨테이너 내부의 유효한 파일만 연다.
- New event와 Edit event는 같은 폼을 사용한다. Event/Task, 제목, 시작/종료, IANA 시간대,
  종일 여부, 캘린더, Busy/Free, 위치, 통화 URL, 참가자, 알림, 반복, 여러 줄 메모를 편집한다.
  날짜는 `yyyy-mm-dd`, 시각은 24시간 `hh:mm`이다. 종일 일정의 종료일 입력은 포함 날짜이며
  저장 시 SDK의 배타적 종료일로 변환한다. 반복 일정 편집·삭제는 전체 시리즈에 적용한다.
  다른 시간대의 일정을 저장하면 캘린더의 표시 시간대에서 해당 일정이 시작하는 날짜로 이동한다.
- Describe your event의 Apply는 영어 요일·today·tomorrow 또는 ISO 날짜,
  `14:00–15:00`/`2–3pm`, `/기존캘린더명`을 편집 가능한 초안으로 해석한다.
  예: `Review Fri 2–3pm /Personal`. 해석만으로 저장하지 않으며 모든 항목은 직접 수정할 수 있다.
  완전한 자연어 처리나 외부 AI 호출은 사용하지 않는다.
- 저장·삭제는 revision 조건을 검사한다. 다른 창·소비자의 변경이 있으면 오류를 표시하며
  기존 내용을 덮어쓰지 않는다. 컨테이너 식별자도 쓰기 직전에 재확인한다.
  열린 초안에 저장소 식별값을 함께 두어 컨테이너가 바뀌면 이전 초안을 저장하지 못하게 한다.
  시간 입력을 바꾸지 않은 제목·메모 편집은 기존 초 이하 시각, DST의 중복 시각 및 복수 알림을 보존한다.
  참가자는 로컬 일정 정보로 기록하며 초대 메일을 발송하지 않는다. 알림 설정은 저장되는
  일정 속성이며 이 화면에서 OS 알림 예약·외부 캘린더 동기화를 새로 제공하지 않는다.

`CalendarWorkspace`는 `DashboardCalendar`와 iiCalendarIntegration Store를 조합하는 GUI 표현 계층이다.
날짜·시간대·반복·저장 검증은 SDK가 처리하며 QML에는 날짜 문자열·분 단위 배치 자료를 전달한다.
비동기 조회는 비활성 화면에서 중단하고 세대 번호로 이전 요청의 결과를 폐기한다.
Home에서는 작업 화면을 생성하지 않으며 날짜·보기·시간대가 같으면 그리드 자료를 재사용한다.
월간 조회는 앞뒤 달의 42칸 전체를 포함하고, 일정 투영은 실제 일정과 겹치는 날짜로 계산 범위를 제한한다.
캘린더 목록은 저장소의 실제 calendarId에서 구성하며 최초 Personal만 빈 기본 목록으로 제공한다.
Figma 예시 일정·가짜 참여자·캘린더는 실제 사용자 저장소에 넣지 않는다.

### 빌드와 검증

먼저 `SDK/iiCalendarIntegration` README대로 SDK를 빌드·테스트하고 `build/install`에 설치한다.
Society의 기존 CMake 설정에 다음 패키지 경로를 추가한다(크로스 빌드는 대상 플랫폼용
ICU·SQLite·iiCalendarIntegration 설치본을 사용해야 한다).

```sh
cmake -S . -B build \
  -DiiCalendarIntegration_DIR=/Volumes/Workspace/SDK/iiCalendarIntegration/build/install/lib/cmake/iiCalendarIntegration \
  -DICU_ROOT=/Volumes/Workspace/SDK/iiCalendarIntegration/resources/dependencies/icu/install
cmake --build build --target Society SocietyCalendarTests SocietyDriveTests Society_qmllint --parallel 8
ctest --test-dir build -R '^Society.Calendar$' --output-on-failure
```

`Society.Calendar`는 실제 SQLite 데이터의 월간 표시, 고정밀 시각 전달, 완료 상태 재열기,
revision 충돌, 잘못된 날짜·시간대, DST 전환일, 컨테이너별 격리와 오래된 응답 폐기를 검사한다.
`SocietyDriveTests dashboardCalendarMatchesFigmaAndNavigates`는 실제 Dashboard QML의
Figma 치수, 점·날짜 선택, 전체 목록·뒤로 이동, 작업 완료, 첨부 경계, 월·일·오늘 이동,
390/760 px 세로 배치를 검사한다. `build/calendar-dashboard.png`와
`build/calendar-dashboard-mobile.png`에 테스트 창을 캡처한다.

`Society.CalendarWorkspace`는 실제 Main/Dashboard를 열어 Calendar 진입, Day/Week/Month/Year
전환, 새 일정 생성·재편집·삭제, Home 복귀 및 760/390 폭의 편집 창을 검증한다.
macOS Cocoa에서 실행하고 `SOCIETY_CALENDAR_SCREENSHOT_DIR`를 `build/` 내부 경로로 지정하면
각 보기와 Quick add, 좁은 창의 실제 렌더링을 저장한다. 자동 실행기가 앱 활성 권한을 갖지 않는 경우를
위해 테스트에서 표현 계층을 명시적으로 활성화하며 실제 앱의 비활성 시 갱신 중단 정책은 유지한다.
실행 예시는 다음과 같다.

```sh
ctest --test-dir build -R '^Society.Calendar(Workspace)?$' --output-on-failure
SOCIETY_CALENDAR_SCREENSHOT_DIR="$PWD/build/calendar-implementation/runtime" \
  QT_QPA_PLATFORM=cocoa build/bin/SocietyDriveTests calendarWorkspaceRoutesEditsAndRendersFiveDesigns
```

서로 다른 SDK 설치본을 개발 중인 셸에서는 빌드에 선택한 iiFileProvider::Native 라이브러리 디렉터리를
`DYLD_LIBRARY_PATH`에 지정한 후 직접 테스트를 실행한다. CTest는 선택된 패키지 경로를 자동으로 지정한다.


2026-09-19 검증에서 SDK CTest 9/9, Society Calendar 데이터 통합 테스트,
대시보드 회귀 실행 13/13이 통과했다. macOS Cocoa 네이티브 창에서도 같은 캘린더
인터랙션을 검증하고 Retina 캡처를 저장했다. 모바일 크기는 macOS 호스트에서의
반응형 레이아웃 검사이며 iOS/Android 실기기 검증을 의미하지 않는다.
전체 `Society_qmllint`는 기존 SDK 래퍼의 기반 타입 메타데이터 경고를 출력하지만,
추가한 Calendar QML 파일에서는 경고가 발생하지 않았다.

최종 `build/bin/Society.app`는 서명 검증과 `Society.MacRuntimeLaunch`를 통과했다.
개발용 DYLD/QML 검색 경로 없이 GUI 실행 파일 776개, 데몬 765개, QML 시작 단계
810개의 동적 라이브러리가 번들 내부 또는 macOS 시스템 경로에서만 로드되었다.
컨테이너가 없는 시작도 성공했다. 실행 증거는 `build/calendar-runtime-evidence.log`이다.

## 대시보드 사이드바 821:1703

[Figma 821:1703](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=821-1703)의
`DashboardSidebar.qml`은 폭 170 px를 사용하며 바깥 여백 없이 첫 행을 `(0, 0)`에 놓는다.
행은 너비 170 px, 높이 32 px이고 그룹 사이는 8 px다. 각 행의 18 px 아이콘 슬롯은
왼쪽 12 px에, 레이블은 왼쪽 38 px에 시작한다. 그룹 제목은 보이지 않으며 행 사이는
추가 간격·구분선·카드 없이 이어진다. 사이드바는 투명하고 LVRS Navigation ListItem과
Body 텍스트를 사용한다.

Workspace는 LVRS의 `workspace` 폴더 아이콘을 사용한다. Workspace와 Projects의
선택 배경은 Figma와 같이 LVUI `Accent/Green/Selected` 색을 사용한다. Projects·Calendar·Activity·People·
Organization 아이콘은 해당 Figma SVG export를 `App/Society/Dashboard/icons/`에 보존한다.
Guild 깃발은 같은 Figma 컴포넌트의 `SDK/LVRS/resources/iconset/flag-asset.svg` 원본이다.
기존 아이콘 리소스를 사용하므로 네트워크 연결이 필요하지 않다.

Guilds·Organization은 `StorageNavigation`의 계정별 실제 목록을 사용한다. 항목 선택은
기존 workspace 요청으로 전달한다. 데이터가 없으면 빈 상태를 표시하며 Figma의
`GuildName` 3개는 검증 픽스처에서만 사용한다. Projects는 프로젝트 화면을 열고 People은
기존 기능 안내창을 연다. 모바일 탐색 시트도 같은 사이드바와 목록을 사용하며 선택 후 닫힌다.
좁은 높이에서 세로 스크롤과 키보드 포커스에 따른 자동 스크롤을 지원한다.

`Society.DashboardSidebar`는 참조 프레임의 170×844 치수와 그룹·아이콘·레이블 위치,
Workspace와 Projects의 선택 상태, 실제 클릭과 Space, 좁은 높이에서의 포커스 접근,
동적 목록 제거를 검사한다. 필요할 때 `SOCIETY_DASHBOARD_SIDEBAR_SCREENSHOT_PATH`로 이미지를 저장할 수 있다.
`dashboardSidebarOpensCalendarAndAccountMemberships`는 Calendar·Activity 본문 연결과
실제 계정 목록 선택·계정 해제 후 항목 제거를 검사한다.

2026-09-19의 204×844 사이드바 검사와 캡처는 이전 Figma 시안에 대한 과거 증거다.
이 결과는 현재 170 px 시안이나 설치된 앱의 검증을 뜻하지 않는다.

QuickGenerate 복원 회귀 테스트는 `ctest --test-dir build -R "^Society.QuickGenerate$" --output-on-failure`로 실행한다.

macOS 배포 도중 서명이 중단되어 생긴 `*.cstemp` 파일은 생성된 앱 번들 안에서만 정리한다.
배포 잠금 획득 후 helper·라이브러리를 수집하기 전과 서명 직전에 정리하여 임시 실행파일이
배포 대상으로 다시 들어가지 않도록 한다. `tests/test_macos_runtime.py`는 남은 임시 파일을
포함한 실제 Mach-O 픽스처의 서명·실행 성공과 번들 외부 파일 보존을 검사한다.

### 2026-10-23 Calendar 구현 검증

Day·Week·Month·Year·Quick add를 실제 Calendar 작업 화면으로 연결하였다.
`Society.Calendar`의 데이터 통합 검사 14항목과 `Society.CalendarWorkspace`가 통과하였다.
네이티브 Cocoa 창에서 5개 보기·생성·재편집·삭제·Home 복귀·760/390 폭을 확인하였다.
기존 사이드바 2개 및 작은 캘린더 회귀도 통과하였다. 기존 Home 상태 유지 검사는
Cocoa 자동 실행기의 전면 활성화 조건을 만족하지 못해 별도 offscreen 실행으로 통과를 확인하였다.
이 환경에서는 기존 Qt Labs 메뉴·글꼴 경고가 발생하며 Calendar 추가 QML의 정적 검사 경고는 0개이다.

배포 회귀 10개, 앱 서명, 개발용 경로를 제거한 GUI·QML·데몬 실행 및 번들 구성을 검증하였다.
최종 번들은 310,297,224바이트이며 버전은 `0.1.0`으로 유지하였다.
이전 설치본을 `build/calendar-implementation/previous/Society.app`에 보존한 뒤
`/Applications/Society.app`을 원자적으로 교체하였다. 설치 앱에서도 각 보기와 새 일정 창을
직접 열어 확인하고 편집 창은 저장하지 않고 닫았다. 예시 일정은 임시 테스트 컨테이너에만 기록하였다.

실행 캡처·로그·설치 해시 및 검증 목록은 `build/calendar-implementation/`에 있다.
`verification.json`은 소스 해시와 각 검증의 환경·결과를, `installation.json`은 설치본과 백업 경로를 기록한다.

## 작성·변경 기록

- 변경: Grok Bot (Society 관리자) | 2026-12-09T21:10:00+09:00 | 생성 시 재조회 복원(2026-11-10 fc572e0에서 빠진 동작), 조회 중에는 중복 조회하지 않음 기록
