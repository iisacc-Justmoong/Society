# Society 0.1.0 Apps 메인 윈도우 계약

Society 0.1.0은 [Apps 창 디자인](https://www.figma.com/design/rhV1YUuLdBHiXXv29e7Gag/Society--temp-?node-id=3008-2087)을 LVUI와 iiGUI의 독립 네이티브 창으로 표시한다. 창에는 이 기기의 All apps와 Installed, 검색, 제품 선택, 상세 및 가능한 동작만 표시한다. 이전 1.0 탐색과 계정·저장소·웹 앱·확장 프로그램은 이 창의 일부가 아니다.

카탈로그와 설치 관찰은 명시적으로 공급한다. 검색과 선택은 외부 동작을 시작하지 않는다. 설치되지 않은 호환 제품에만 설치를 허용하며, 설치된 제품은 열 수 있다. 다운로드와 검증 및 운영체제 설치기 인계를 별도 상태로 표시한다. 인계는 설치 완료가 아니며, 설치 확인은 이 기기의 관찰을 다시 읽은 결과에만 따른다. 진행 중 취소, 실패와 재시도, 지원하지 않는 기기 및 빈 결과를 구분한다.

앱 이미지와 배포 정보는 `resources/`의 기존 제품 자산과 배포 카탈로그를 사용한다. 시스템 창 제어는 iiGUI 호스트와 운영체제가 소유한다. 화면 상태는 뷰모델이 관리하고, 파일 접근·제품 실행·다운로드·설치기 인계는 외부에서 주입된 어댑터가 수행한다. 테스트는 가짜 카탈로그와 동작을 사용하여 실제 설치나 앱 실행 없이 계약을 검증한다.

설치 작업의 완료·실패는 작업 스레드에서 UI 실행기로 전달한다. 이를 위해 Society와 iiGUI가 사용하는 iiSDKCore 실행 결과의 바이너리 배치는 일치해야 한다. 실행기가 중지된 경우에도 제출 결과가 인접 메모리를 덮어쓰지 않고 중지 상태를 반환해야 한다. 다운로드에 사용하는 iiNetwork와 설치기 검증 모듈도 같은 Core의 작업 토큰 배치를 사용해야 한다. `Society.UiExecutorAbi`, `Society.AppsInstallerController`, `Society.NetworkRuntimeAbi`, `Society.NativeInstallerRuntimeAbi`는 실제 창이나 네트워크 설치 없이 이 계약과 작업 스레드의 완료 전달을 검사한다. 네트워크 검사는 이벤트 루프를 실행하지 않아 전송을 시작하지 않으며, 설치기 검증 검사는 로컬의 일반 파일이 설치 패키지로 거부되는지만 확인한다.

네이티브 빌드 구성도 UI 실행기와 다운로드 요청 준비 검사를 실행하며, 실행 결과의 ABI가 다른 SDK 조합은 오류로 중단한다. 크로스 컴파일은 대상 바이너리를 구성 단계에서 실행할 수 없으므로 이 검사를 건너뛰며 대상에서 별도로 확인해야 한다. macOS의 `resources/dependencies/macos-runtime/iiGUI-core-compatible`과 `iiNetwork-core-compatible`에 Society가 선택한 iiSDKCore로 다시 빌드한 패키지가 있으면 새 구성에서 기본으로 사용하고, 호출자가 명시한 패키지 경로는 존중한다. 기존 CMake 캐시를 재사용할 때는 iiGUI, iiGUIPainter, lunasvg, plutovg, iiNetwork 경로와 탐색·보조 도구의 iiGUI prefix를 같은 구성으로 지정해야 한다. iiGUI의 통합 헤더는 Qt의 `slots`와 `emit` 매크로를 보존해야 하며 `Society.UiQtKeywords`가 이 조합을 검사한다. 제품 전용 패키지는 SDK 소스를 iiSDKBuilder로 빌드해 준비하며 전역 설치본을 자동으로 바꾸지 않는다.

Apple Silicon macOS에서는 게시된 패키지를 기존 설치 경로로 내려받아 크기·SHA-256·패키지 신원을 확인하고 시스템 설치기에 인계한다. 요구 macOS 버전보다 오래된 기기에는 설치 동작을 제공하지 않는다. 설치 여부는 `/Applications`와 사용자 `Applications`의 알려진 앱 경로를 관찰한다. Windows는 게시된 Microsoft Store 항목만 열 수 있으며 현재 배포 목록의 항목은 미게시이다. Windows와 그 밖의 플랫폼에서 설치된 제품의 탐지는 아직 연결되지 않았다. 배포 정보는 라이선스 소유 여부를 증명하지 않는다.

에이전트는 Society 실행 파일에 `--list-apps`를 전달하여 동일한 제품 목록과 설치 관찰·동작 가능 여부를 JSON으로 읽을 수 있다. 이 명령은 제품 실행이나 설치를 요청하지 않는다. 기존 백그라운드 서비스용 `society-cli`는 별도로 유지한다.

기존 1.0 셸의 소스와 일부 빌드 의존성은 보존되어 있지만 현재 데스크톱 진입점은 `App/Society/Native/AppsMain.lvui`만 마운트한다. 기존 제거 도구가 사용하는 소유 위치와 공유 드라이브 보호 기록도 유지한다. 창을 닫거나 제거 도구가 종료를 요청하면 진행 중인 작업의 취소를 요청하고 기존 수명 관리 경로를 정리한다.

`Society.AppsMainViewModel`, `Society.AppsMainView`, `Society.AppsCatalogueProjection`, `Society.AppsInstallerController`는 선택·검색·설치 상태와 에이전트용 값, 화면 배치와 제품 이미지, 설치기 인계 및 취소를 가짜 공급자로 검증한다. 2026-12-05 macOS Apple Silicon에서 이 검사와 관련 배포·패키지 검증 및 제거 보호 기록을 포함한 테스트 15개가 통과했고, iiSDKBuilder의 컴파일 전용 모드에서 Society·Daemon·Uninstaller가 링크됐다. 이 자동 검사는 운영체제 창을 직접 띄우거나 실제 다운로드와 설치를 수행하지 않는다. 이전 `Society.Drive` 테스트 중에는 제거된 QML 메인 창을 대상으로 하는 항목이 남아 있으며 새 창의 검증으로 간주하지 않는다.

2026-12-05 이 작업 공간에서 iiSDKBuilder 패키지 생성을 시도했을 때 서로 다른 `iiFileProvider` 등 런타임들이 같은 라이브러리 이름으로 해석되어 패키지 단계가 중단되었다. 컴파일·링크 성공은 배포 가능한 설치 파일이 준비됐다는 뜻이 아니다. 선택된 SDK 런타임을 일관되게 정리한 뒤 패키지와 실제 대상 기기에서 다시 검증해야 한다.

이후 같은 날 선택한 런타임을 명시적으로 배치하고 필수 심벌·SDK 식별자·서명을 정적으로 검사한 0.1.0 번들을 `/Applications/Society/`에 직접 설치했다. 이것은 앞선 패키지 생성 실패와 별개의 로컬 설치이며, 공증된 배포 패키지나 실제 창 실행을 검증한 것은 아니다. macOS 보안 평가는 공증되지 않은 Developer ID 서명을 거부한다. 설치와 기존 서비스의 상태는 [macOS 로컬 설치 기록](SingleAppBuild.md#2026-12-05-macos-로컬-설치)에 기재한다.

LVUI 기준으로 배포 검사를 수정한 뒤 iiSDKBuilder의 macOS 빌드는 통과했다. 자동 패키징은 Uninstaller의 `libiiSDKCoreObservation.0.dylib` 후보가 충돌하여 여전히 미완료이며, 이 머신에 직접 설치한 번들은 별도로 선택·검사한 런타임을 사용한다.

후속 빌드에서는 Uninstaller가 선택된 SDK를 배치하도록 고친 뒤 macOS arm64 설치기까지 생성했다. 설치기의 제품 폴더에는 세 앱과 Society 아이콘이 함께 포함된다. 이 설치기를 실행하거나 앱을 다시 설치하지는 않았다.

같은 날 설치 버튼 이후 발생한 크래시 기록에서는 iiGUI가 Society와 다른 iiSDKCore 실행 결과 배치로 빌드되어 UI 제출 결과가 인접 메모리를 덮어쓴 것이 확인되었다. 다운로드용 iiNetwork도 이전 작업 토큰 배치를 사용해 요청을 준비하지 못했다. 선택된 Core로 두 라이브러리를 다시 빌드하고 네이티브 구성 검사와 설치 컨트롤러의 작업 스레드 완료 검사를 추가했다. macOS의 관련 CTest 9개(준비·정리 2개 포함)와 별도의 Qt 매크로, 네트워크 요청 준비·취소, 설치기 검증 테스트가 통과했다. 요청 준비와 설치기 검증은 네트워크가 차단된 환경에서 검사했으며, 별도의 로컬 루프백 서버로 HTTP 응답과 완료 콜백도 확인했다. 실제 제품 서버 접속, 앱 설치와 운영체제 창 실행은 이 자동 검사에 포함되지 않는다.

이 수정의 macOS arm64 Society 앱을 이 기기의 `/Applications/Society/Society.app`에 반영했다. 선택한 iiSDKCore와 번들에 포함된 Core의 바이너리 식별자가 같고 앱의 개발자 서명이 유효함을 확인했다. 기존 Society 앱은 별도 백업했으며 제품 폴더의 아이콘 메타데이터는 보존했다. 운영체제 창에서 Install을 누르거나 다른 제품을 실제로 설치하는 검증은 수행하지 않았다.

같은 iiSDKBuilder 빌드로 생성한 `Society.pkg`의 페이로드에는 Society 폴더의 아이콘과 메타데이터가 포함된다. 이 패키지 자체에는 서명이 없고 그 안의 앱 복사본은 임시 서명 상태이므로, 개발자 서명을 유지한 이 기기의 설치 앱과 구분해야 한다. 패키지를 이용한 실제 설치는 검증하지 않았다.
