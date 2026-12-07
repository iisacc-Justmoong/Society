<a id="single-app-build-contract"></a>

# 단일 앱 빌드 계약

Society는 iiSDKCore 0.20 이상을 명시적으로 참조하며 iiSDKBuilder가 선택한 Core 패키지로 빌드한다. 이전 직접 CMake 구성의 [워크스페이스 단일 앱 정책](../../build-policy/README.md)은 레거시 경로로 남아 있다. 현재 배포 대상은 `App/`의 Society, Daemon, Uninstaller 세 앱이며 SocietyCommunity, platform, Shared의 자리 표시자는 패키지에서 제외한다. iiSDKBuilder의 통합 앱 트리에서 배포 목록에 없는 독립 CMake 앱이 발견되면 빌드를 중단한다. macOS 제품 패키지는 `/Applications/Society/` 아래에 세 `.app`을 설치하도록 구성한다. 배포 구성에서는 독립 Daemon 번들에도 Society와 같은 선택된 SDK 입력으로 런타임을 배치하고 서명하며 기존 내장 데몬은 유지한다. Society 번들은 복사한 내장 데몬의 의존성을 독립 데몬의 런타임에서도 찾는다. Uninstaller의 확인 화면과 제거 절차 및 현재 한계는 [설치 제거 계약](Uninstallation.md)에 기술한다. `Society.AppDistribution`은 앱을 실행하거나 설치하지 않고 빌더의 시험용 설치기 내용과 macOS 제품 폴더 아이콘을 검사한다. 폴더 아이콘 기능은 `SDK/iiSDKBuilder/build/iisdk-builder`에서 검증했으며 기존 `~/.local` 빌더 설치본에는 이 변경이 자동으로 반영되지 않는다. 2026-11-25 macOS arm64에서 여섯 앱을 포함한 이전 패키지를 생성한 기록은 현재 배포 목록과 구분한다. 빌더 생성 패키지는 서명되지 않으며 공개 설치기는 별도로 서명과 공증이 필요하다. 당시 실제 설치와 앱 실행은 검증하지 않았다.

macOS Apple Silicon의 배포 빌드는 `resources/iiSDKBuilder/macos-arm64-release.json`을 사용한다. 이 설정은 컴파일 전용 모드와 빌드 중 앱 실행을 끄고 iiSDKBuilder의 패키지 생성을 명시적으로 켠다. 기기에 설치된 SDK의 위치와 서명 자격 증명이 자동으로 발견되지 않는 환경에서는 해당 CMake 입력을 별도로 제공한다.

```sh
../../SDK/iiSDKBuilder/build/iisdk-builder build \
  --manifest resources/iiSDKBuilder/macos-arm64-release.json --platform host
```

주 앱의 `CFBundleIconFile`과 `Society.icns`를 이용해 iiSDKBuilder가 제품 폴더의 Finder 아이콘을 패키지 페이로드에 포함한다. 설치 후 별도로 아이콘을 적용하는 단계는 필요하지 않다. 독립 Uninstaller도 패키징 전에 빌드가 선택한 LVUI와 iiSDKCore 런타임을 배치하고 필수 심벌 및 선택된 SDK의 아키텍처 UUID를 검사한다. 컴파일 전용 모드에서는 이 배치와 서명을 수행하지 않는다. `Society.MacUninstallerDeployment`는 선택된 입력과 모드별 동작을 가짜 배포 도구로 검증한다.

## 2026-11-29 macOS 로컬 설치

Society 소스 `18127641a03fe2b8a5486928b0cdfdb70921426f`를 작업 공간의
iiSDKBuilder로 macOS arm64에 직접 빌드했다. 빌더는 Society, Daemon,
Uninstaller 세 실행 파일을 검증했으며 제품 폴더를 수동으로 구성해
`/Applications/Society/`에 설치했다. 기존 설치 패키지는 다시 생성하지 않았다.
본 앱과 Daemon의 설치 실행 파일 해시는 빌드 결과와 같고, Uninstaller는
설치 사본을 Developer ID로 다시 서명한 뒤 동일한 Mach-O UUID를 확인했다.
세 앱의 중첩 서명 검사와 제품 폴더 아이콘 리소스 검사를 통과했다.

설치·번들 구성 관련 비실행 CTest 12개가 통과했으며 이 중 두 개는 시험 환경
설정과 정리이다. 본 앱과 실제 서비스는
이번 설치 중 실행하거나 전환하지 않았다. 기존 사용자 로그인 서비스 두 개는
이전 앱의 실행 파일을 계속 사용하고 있으므로 새 데몬이 실행 중이라고
간주하면 안 된다. 설치본은 Apple 공증을 받지 않아 `spctl` 평가에서
`Unnotarized Developer ID`로 거부된다. 설치된 본 앱에는 quarantine 속성이
없지만 실제 실행은 확인하지 않았다. 당시 설치한 Uninstaller는 자리 표시자이다.

기존 단일 앱 iOS 구성에서 독립 실행형 XCTest UI 실행기는 비활성화되며 집계 가드는 두 번째 앱이 생성되기 전에 빌드를 거부한다. 상호 작용 테스트 Swift 소스는 러너 프리 하네스에 계속 사용할 수 있다. macOS 다중 앱 패키지 검증은 이 iOS 제약을 해소하지 않는다.

계정과 데몬 테스트 대상은 컴파일 정의가 생성되기 전에 같은 데몬 실행 가능 파일을 해결합니다. macOS 에서는 정통 Society 번들로 의존하며 Contents/ MacOS / SocietyDaemon 헬퍼를 사용합니다. 계정 테스트 설정은 이 경로가 비어있지 않고 실행 가능함을 확인하므로 빈 QProcess 명령이 원인을 가리키기 전에 패키징 회귀가 실패합니다.

iOS 빌드 계약은 SDK 세트의 전체 이름을 확인하며, iiPhotoLibrary 를 포함합니다. Mac Catalyst 드롭 문법 확인에는 AccountManager 와 Qt 동시 헤더가 포함되어 있으며, DriveController 에서 사용됩니다. 이는 iOS 런타임 테스트가 아닌 문법 유효성 검사입니다. 문법 확인은 C++23 를 사용하여 SDK 공개 헤더와 일치하며, DiskImage .h 파일과 같이 std::expected 를 노출합니다.

macOS releases use the [compact bundle profile](BundleFootprint.md). Prepare the
dedicated native image SDK without optional LibTorch, then build the canonical
app. Imported QML modules, Basic Controls, native dependency closure, and release
symbol stripping keep the package within the verified 512 MiB budget. Runtime
and footprint checks run before an installed application is replaced.

기존 `build/`에 남은 테스트 컨테이너, 이미지, 설치 이전 백업과 조사 기록은 정리 전에 `resources/.recovery/society-build-history-20261030/`에 보존한다. 활성 애플리케이션과 실제 Society 저장소는 별도로 유지한다.

테스트용 컨테이너, 설정, 캡처와 MCP 시험 자료는 구성별 `resources/.state/tests-*`에 생성하며 CTest 종료 시 정리한다. 시험 실행 파일과 필요한 실제 앱 번들의 경로는 계속 `build/`에서 확인한다.
Python 기반 이미지·모델 fixture도 전용 임시 리소스 위치를 사용하며, 임시 디렉터리의 상위 경로 누락을 자동 검사한다.
배포 단계의 임시 보고서는 `resources/.state/`에서 생성하고 성공 시 제거하므로 `build/`에 별도 로그를 남기지 않는다.

## Clean deployment layout

macOS deployment prints its report to the build console by default and stores
per-bundle locks under `resources/.state/deploy-locks/`. Framework copies retain
runtime binaries and resources without SDK headers or module maps. The
`tests/deploy_layout_test.py` contract checks these behaviors with disposable
resources and does not launch the application.
Interrupted native-tool temporary executables are excluded from helper discovery
and removed only when the corresponding real executable exists in the generated
bundle. The deployment test covers this alongside real helper discovery.

The selected iiSocietyContainer, GUI, sharing, FileTree, and maintenance
libraries are all explicit native deployment inputs. After deployment, the
build compares each bundled Mach-O architecture UUID with its selected SDK
binary; an older transitive copy left by a previous build fails verification.
This check reads bundle files and does not start Society.

When compatible macOS inference packages have been prepared under
`resources/dependencies/macos-runtime/`, a clean Society configure selects
those packages and their matching MLX runtime by default. Explicit package
paths supplied by the caller remain authoritative, and the macOS defaults do
not affect iOS. This keeps Society's build inputs independent of another
product's transient build directory.

iOS와 Android의 프로젝트 전용 SDK 설치 입력은
`resources/dependencies/ios/`와 `resources/dependencies/android/<ABI>/`에 둔다.
모바일 도구의 사전 점검과 빌드 출력은 표준 출력으로 전달한다. Android Gradle,
사용자 설정, Java 임시 파일은 소유한 `resources/.state/` 작업 공간에서
사용하고 성공·실패 시 정리한다. OpenSSL 소스 압축 파일은 리소스 의존성에
보관하고, 검증 후 임시 리소스에 푼 원본을 `build/android/`의 별도 컴파일
디렉터리에서 빌드한다. 소스와 작업 디렉터리는 빌드가 끝나면 정리한다.
Gradle 문제 보고서 파일은 만들지 않으며 경고와 오류는 콘솔에 표시한다.
## QML debug symbols

Standard and compact macOS deployment keep QML `.dSYM` debug-symbol bundles
outside the application while preserving the QML runtime files.

The product-local macOS inference dependency uses a relocatable pkg-config
prefix, so its metadata does not point into another product's build directory.
The build helper rejects symlinks in that pkg-config path before changing it.
When the verified `resources/dependencies/macos-mlx-runtime/` pair is present,
it is selected automatically for native macOS unless the caller has set an
explicit `SOCIETY_MLX_RUNTIME_DIR`. Compatible local SDK packages are likewise
found from `resources/dependencies/`, with explicit package choices preserved.

그룹 상태 저장의 기존 아홉 사례는 CTest 실행기로 유지하고 제품과 SDK 소비자에서 QtTest를 링크하지 않는다. 암호화 컨텍스트와 지연 저장 취소는 가짜 키 저장소를 사용하는 단독 사례로 선택할 수 있다. 지연 콜백의 결과는 호출 뒤 검사하며 임시 파일은 resources fixture에 둔다.

네이티브 파일 실행기의 기존 사례와 파일 열기 이벤트의 세 사례도 QtTest 없이 CTest에서 유지한다. 실행기 검사는 가짜 시작 함수를 사용하고 파일 fixture는 resources 작업 공간 안에 둔다.

제품 의존성의 세 기존 사례도 CTest 실행기로 유지한다. 파일 공유의 제어 파일 경계는 앱을 시작하지 않고 단독 검사하며, 실제 패키지 앱을 시작하는 피어 검사는 별도의 실행 범위로 남긴다.

작업 저장소의 중단 복구 사례와 추천 모델의 세 사례도 QtTest 없이 CTest에서 유지한다. 추천 검사는 가짜 모델을 사용하며 잘못된 응답에 대한 예외 계약을 보존한다.

알림 센터·최근 항목 백엔드·상주 게이트웨이의 기존 여섯 사례는 QtTest 없이 CTest에서 실행한다. 알림 모델 신호와 게이트웨이 이벤트의 인자를 직접 기록하며, 최근 항목의 지연 작업은 실패 시에도 대기 장벽을 해제한다. 이 검사는 가짜 백엔드와 비시각 QML 바인딩만 사용한다.

## 패키징을 생략하는 컴파일 확인 계약

`SOCIETY_COMPILE_ONLY=ON`으로 `build/`를 구성하면 Society를 컴파일하고 링크하되 해당 앱 대상의 실행용 헬퍼·리소스 복사, macOS 런타임 배치·서명과 마운트 도구 복사를 실행하지 않는다. 앱 실행을 요구하지 않는 코드 검증에 사용하며, 그 결과가 완성된 앱 번들이나 배포 패키지라는 뜻은 아니다.

기존 배포 빌드의 기본 동작은 이 옵션을 끈 상태로 유지한다. 컴파일 전용 구성에서는 런타임 실행 검증과 패키지 대상 실행을 거부한다. 이전 빌드가 남긴 번들 파일은 식별 없이 제거하지 않으며, 정상 앱의 리소스를 `resources/`에서 연결하는 개발 및 배포 경로는 별도 작업이다. `Society.CompileOnlyCommand` 시험은 생성된 앱 링크 명령과 패키지 대상의 실행 거부를 검사하며 앱을 실행하지 않는다. 기존 기본 배포 빌드의 리소스 복사 방식은 아직 `resources/` 연결 방식으로 이행되지 않았다.

## macOS 번들의 라이브러리 심벌 검사

macOS 배포기는 경로 정리와 선택적 바이너리 축소를 마친 뒤 서명 전에 앱과 헬퍼, 프레임워크, 플러그인의 Mach-O 의존성을 아키텍처별로 읽는다. 번들 안의 지정된 공급 라이브러리와 그 라이브러리가 재수출하는 번들 라이브러리에서 필수 심벌을 찾지 못하거나 공급자를 구분할 수 없으면 배포를 중단한다. 이 검사는 동일한 라이브러리 이름과 버전으로 서로 다른 ABI가 선택되어도 누락된 심벌을 발견한다.

운영체제 라이브러리, 약한 심벌, 실행 시 동적 검색하는 심벌은 이 정적 검사의 범위 밖이다. 앱을 시작하지 않으므로 실제 실행 성공이나 동적 플러그인 경로의 기능을 보증하지 않는다. `Society.MacSymbolBindings`는 별도 fixture를 컴파일하여 정상 연결, 호환되지 않는 공급자의 필수 심벌 누락, 약한 심벌, 재수출을 검사한다.

`iiSocietyHelper`를 준비할 때는 제품이 실제로 선택하는 `iiAccountManager`와 호환되는 SDK를 사용한다. 계정 라이브러리에 우연히 포함된 OpenSSL 심벌에 연결된 예전 Helper와 OpenSSL을 별도 라이브러리로 사용하는 새 계정 라이브러리는 같은 install name이어도 혼용할 수 없다. Helper를 선택된 계정 SDK에 맞춰 다시 연결한 후 심벌 검사를 통과한 번들로 설치기를 만든다.

## 2026-12-05 macOS 로컬 설치

Apple Silicon 기기에 Society 0.1.0을 `/Applications/Society/`로 설치했다. iiSDKBuilder가 빌드하고 배포한 Society와 Daemon, 같은 SDK 런타임으로 별도 배포한 Uninstaller를 제품 폴더에 직접 모았으며, 제품 소유 표식과 세 앱의 식별자·버전·arm64 아키텍처를 확인했다. 세 번들의 중첩 서명과 설치본 실행 파일의 빌드 사본 일치도 검사했다. Society는 Launch Services에 등록했다.

직접 설치할 때 빠졌던 제품 폴더의 Finder 아이콘은 이후 보완했다. iiSDKBuilder의 기존 폴더 아이콘 구현으로 주 앱에 포함된 `Society.icns`를 제품 폴더에 적용하고, Finder 메타데이터와 리소스가 원본과 일치하는지 확인했다. macOS의 아이콘 조회 결과도 Society 이미지를 반환했으며 주 앱 번들의 서명은 그대로 유지됐다.

앱은 Developer ID로 서명됐으나 Apple 공증을 받지 않아 `spctl`은 `Unnotarized Developer ID`로 거부한다. 설치된 앱의 최상위 번들에는 격리 속성이 없었지만, 실제 실행 또는 시스템의 실행 허용 절차는 검증하지 않았다. 설치 전부터 실행 중이던 Society 데몬과 컨테이너 모니터는 휴지통의 예전 번들을 계속 사용하며 새 서비스로 교체하거나 재시작하지 않았다. 사용자 저장소는 변경하지 않았다.

설치 과정에서 예전 LVRS 라이브러리를 필수로 여기던 배포 크기 검사를 네이티브 LVUI 기준으로 고쳤다. 회귀 테스트와 기존 Apps·배포 검사 등 CTest 9개가 통과했고 iiSDKBuilder의 macOS Society 빌드 단계도 통과했다. 자동 패키징에서는 Society와 Daemon이 통과했으나 Uninstaller에서 이름은 같고 내용이 다른 `libiiSDKCoreObservation.0.dylib` 후보가 발견되어 중단됐으며, 완성된 설치 패키지는 생성되지 않았다. 이 머신에는 별도로 선택한 런타임을 배치하고 필수 심벌과 서명을 검사한 Uninstaller를 직접 설치했다.

같은 날 후속 빌드에서는 Uninstaller의 선택된 SDK 배치 규칙을 적용한 뒤 iiSDKBuilder의 전체 빌드·패키징·설치기 생성이 성공했다. 생성된 `build/iiSDKBuilder/kits/macos-arm64/Release/installers/Society/Society.pkg`를 설치하지 않고 펼쳐 `/Applications/Society/`의 세 앱과 제품 폴더의 Finder 아이콘 리소스가 함께 들어 있음을 확인했다. 아이콘은 주 앱에 포함된 `Society.icns`와 일치한다. 이 설치기는 미서명이고 패키지 안 앱의 최상위 서명은 애드혹이며, 기존 설치본에 다시 설치하거나 앱을 실행하지 않았다.

## 2026-12-06 macOS 주 앱 교체

사용자가 승인한 후 다운로드 연결 오류를 수정한 주 앱만 `/Applications/Society/Society.app`에 반영했다. 교체 전에 Society 창 프로세스는 이미 종료되어 있었다. 기존 앱은 `/Volumes/Workspace/.codex-artifacts/Society-backups/20261206-155745-c5543f17/Society.app.zip`으로 백업하고 압축 항목 무결성과 이전 실행 파일의 SHA-256 일치를 검사했다. 백업 폴더의 `backup.json`과 `replacement.json`에는 이전·신규 실행 파일 및 백업의 해시와 교체 시각이 기록되어 있다.

설치된 앱의 중첩 서명, 새 빌드 실행 파일과의 SHA-256 일치, 선택한 iiNetwork 심벌 연결을 확인하고 새 주 앱을 Launch Services에 등록했다. 앱의 entitlement는 교체 전과 같으며 제품 폴더와 동기화 데몬은 유지했다. 앱은 개발자 서명이 유효하지만 공증되지 않아 `spctl`은 `Unnotarized Developer ID`로 거부한다. 교체 후 앱을 실행하거나 실제 제품을 다운로드·설치하지 않았다.

## 2026-12-06 앱 관리 설치 주 앱 교체

후속 앱 관리 설치 변경의 iiSDKBuilder macOS arm64 전체 빌드와 세 앱 패키징 및 통합 설치기 생성이 성공했다. 관련 자동 검사 16개와 준비·정리 2개가 통과했다. 빌드된 주 앱은 Developer ID 중첩 서명이 유효하고 선택한 iiNetwork와 iiSDKCore 프로세스 구현에 연결되어 있다. 생성된 통합 설치기는 서명되지 않았으며 공개 배포본이 아니다.

사용자가 Society 종료를 확인한 뒤 주 앱을 `/Applications/Society/Society.app`에 교체했다. 직전 앱은 `/Volumes/Workspace/.codex-artifacts/Society-backups/20261206-164448-69e63108/Society.app.zip`에 백업하고 압축 무결성과 이전 실행 파일의 해시를 확인했다. 새 설치 실행 파일의 SHA-256은 `064463f857613ca5f7a4b2bc2b66852810c562d541ff2773fe2b034da0ddb154`이며 빌드 및 스테이징 결과와 일치한다. entitlement는 교체 전과 같고 Launch Services에 등록했다. Society 동기화 데몬과 기존 Dreamscapes 0.1.1 앱·영수증은 유지했다.

주 앱은 유효한 Developer ID 서명을 갖지만 공증되지 않아 `spctl`이 `Unnotarized Developer ID`로 거부한다. 새 앱을 실행하거나 새 앱 관리 경로로 관리자 인증과 실제 설치를 수행하지 않았으므로 이러한 동작은 별도 현장 검증이 필요하다.
