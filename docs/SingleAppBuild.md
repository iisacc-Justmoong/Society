<a id="single-app-build-contract"></a>

# 단일 앱 빌드 계약

Society는 iiSDKCore 0.20 이상을 명시적으로 참조하며 iiSDKBuilder가 선택한 Core 패키지로 빌드한다. 이전 직접 CMake 구성의 [워크스페이스 단일 앱 정책](../../build-policy/README.md)은 레거시 경로로 남아 있다. 현재 배포 대상은 `App/`의 Society, Daemon, Uninstaller 세 앱이며 SocietyCommunity, platform, Shared의 자리 표시자는 패키지에서 제외한다. iiSDKBuilder의 통합 앱 트리에서 배포 목록에 없는 독립 CMake 앱이 발견되면 빌드를 중단한다. macOS 제품 패키지는 `/Applications/Society/` 아래에 세 `.app`을 설치하도록 구성한다. 배포 구성에서는 독립 Daemon 번들에도 Society와 같은 선택된 SDK 입력으로 런타임을 배치하고 서명하며 기존 내장 데몬은 유지한다. Society 번들은 복사한 내장 데몬의 의존성을 독립 데몬의 런타임에서도 찾는다. Uninstaller의 확인 화면과 제거 절차 및 현재 한계는 [설치 제거 계약](Uninstallation.md)에 기술한다. `Society.AppDistribution`은 앱을 실행하거나 설치하지 않고 빌더의 시험용 설치기 내용과 macOS 제품 폴더 아이콘을 검사한다. 폴더 아이콘 기능은 `SDK/iiSDKBuilder/build/iisdk-builder`에서 검증했으며 기존 `~/.local` 빌더 설치본에는 이 변경이 자동으로 반영되지 않는다. 2026-11-25 macOS arm64에서 여섯 앱을 포함한 이전 패키지를 생성한 기록은 현재 배포 목록과 구분한다. 빌더 생성 패키지는 서명되지 않으며 공개 설치기는 별도로 서명과 공증이 필요하다. 당시 실제 설치와 앱 실행은 검증하지 않았다.

주 앱과 독립 네이티브 보조 뷰는 키보드 포커스 표시를 구분하는 iiGUI 0.6.4 이상을 요구한다. macOS에서는 호환되는 제품 로컬 `iiGUI-focus-stage`를 우선하며, 오래된 로컬 패키지는 자동 선택하지 않는다. 선택된 iiGUI와 iiSDKCore의 실행 ABI도 기존 구성 검사로 확인한다. 로컬 스테이징 패키지는 전역 SDK 설치본이나 저장소에 추적되는 배포본이 아니므로 다른 빌드 환경은 호환되는 자체 SDK 설치본을 제공해야 한다.

2026-12-11 포커스 수정의 iiSDKBuilder 제품 빌드와 전체 빌드는 성공했다. 회귀의 통과·건너뜀·직접 실행 제외 항목과 최초 사진 시험 실패 및 재시험, 자동 오프스크린 실행 이력은 [앱 메인 창 계약](AppsMainWindow.md#선택과-키보드-포커스)에 기록한다.

macOS Apple Silicon의 배포 빌드는 `resources/iiSDKBuilder/macos-arm64-release.json`을 사용한다. 이 설정은 컴파일 전용 모드와 빌드 중 앱 실행을 끄고 iiSDKBuilder의 패키지 생성을 명시적으로 켠다. 기기에 설치된 SDK의 위치와 서명 자격 증명이 자동으로 발견되지 않는 환경에서는 해당 CMake 입력을 별도로 제공한다.

```sh
../../SDK/iiSDKBuilder/build/iisdk-builder build \
  --manifest resources/iiSDKBuilder/macos-arm64-release.json --platform host
```

주 앱의 `CFBundleIconFile`과 `Society.icns`를 이용해 iiSDKBuilder가 제품 폴더의 Finder 아이콘을 패키지 페이로드에 포함한다. 설치 후 별도로 아이콘을 적용하는 단계는 필요하지 않다. 독립 Uninstaller도 패키징 전에 빌드가 선택한 LVUI와 iiSDKCore 런타임을 배치하고 필수 심벌 및 선택된 SDK의 아키텍처 UUID를 검사한다. 컴파일 전용 모드에서는 이 배치와 서명을 수행하지 않는다. `Society.MacUninstallerDeployment`는 선택된 입력과 모드별 동작을 가짜 배포 도구로 검증한다.

<a id="apple-native-platform-isolation"></a>

## Apple 보조 도구의 빌드 플랫폼 격리

macOS의 파일 도구, 모델 선택기와 모델 보정기는 상위 Society 빌드가 선택한
`CMAKE_OSX_SYSROOT`, `CMAKE_OSX_ARCHITECTURES`, `CMAKE_OSX_DEPLOYMENT_TARGET`을
각자의 CMake 캐시에 전달받는다. 여러 아키텍처는 하나의 목록으로 보존하며, 상위
값을 비우면 하위의 이전 선택도 지운다. 이 세 설정의 값에 내부 목록 구분자가 이미
포함되어 있으면 조용히 변환하지 않고 구성을 거부한다.

iiSDKBuilder가 독립 출력 트리를 사용하는 경우 플랫폼 표식은 그 트리의
`.iisdkbuilder-app-platform`에 둔다. 일반 단일 출력은 기존
`build/.single-app-platform`을 사용한다. 같은 출력 위치의 플랫폼이 바뀌면 기존
번들을 삭제하지 않고 구성을 중단한다. 심볼릭 링크 표식도 거부한다. 이전 버전이
만든 Builder 번들에 독립 표식이 없다면 플랫폼 출처를 추정하지 않으며, 해당 번들을
보존하고 `build/` 아래 새 빌드 트리를 사용해야 한다.

2026-12-16 현재 Society 전체 증분 빌드와 준비·정리를 포함한 관련 CTest 7건이
통과했다. 실제 현재 `build/`의 세 보조 도구 캐시는 상위와 같은 빈 SDK 선택 및
`arm64` 아키텍처를 보였다. 별도의 CMake fixture는 공백이 든 SDK 경로, 다중
아키텍처, 재구성·설정 해제와 독립 빌드의 기존 번들 보존을 확인했다. 이는 새
Xcode SDK 지정으로 세 도구를 다시 제품 빌드하거나 다중 아키텍처 앱을 실행한
결과가 아니었다. [시험 기록](../build/native-platform-isolation-verified-20261216.log)을
보존한다.

이후 새 독립 iiSDKBuilder 트리의 macOS ARM64 제품 빌드가 성공했다. 세 보조
도구의 캐시와 컴파일러 헤더 검색 경로가 상위 제품과 같은 Xcode SDK를 가리키고,
기존 플랫폼 표식은 보존됐음을 확인했다. Society·Daemon·Uninstaller의 ad-hoc
서명 검증과 Society·Daemon에 포함된 최신 Helper 코드의 바이트 대조도 통과했다.
이는 개발 빌드의 정적 검증이며 앱 실행, 다중 아키텍처 실행, 공증, 설치 또는
배포 결과가 아니다. [빌더 보고서](../build/iiSDKBuilder/society-sync-platform-20261216/report.json)와
[설정·서명 대조](../build/society-sync-platform-integration-evidence-20261216.json)를 보존한다.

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

## 2026-12-09 Dreamscapes 업데이트용 주 앱 교체

iiSDKBuilder의 macOS arm64 구성에서 Society·Daemon·Uninstaller 앱 빌드와 패키징 및 통합 설치기 생성이 성공했다. 빌드한 Society 주 앱의 필수 심벌·선택 SDK 식별자·번들 크기와 Developer ID 중첩 서명을 검사했다. 통합 설치기는 서명되지 않은 빌드 산출물이며 공개 배포본으로 취급하지 않는다.

Society 창 프로세스가 실행 중이지 않음을 확인하고 주 앱만 `/Applications/Society/Society.app`에 교체한 뒤 Launch Services에 등록했다. 이전 앱의 압축 무결성과 실행 파일 해시를 확인했으며 원본 번들과 압축본을 `/Volumes/Workspace/.codex-artifacts/Society-backups/20261209-170050-dreamscapes-update/`에 보존했다. 교체한 실행 파일 SHA-256은 `984b86ff7efd6d7978a8a17eac34c1d92210d46cc3166967551fdbcb4ca62b64`이고 번들 식별자와 entitlement는 이전 앱과 같다. 별도 Daemon과 Uninstaller는 교체하거나 재시작하지 않았다.

새 주 앱은 이전 설치본과 같이 유효한 Developer ID 서명을 가지지만 공증되지 않아 `spctl`의 명시적 실행 평가에서 `Unnotarized Developer ID`로 거부된다. 새 번들에는 격리 속성이 없었으나 실제 앱 실행은 확인하지 않았다. Dreamscapes 0.1.1과 실행 중인 프로세스는 유지했으며 Society를 통한 실제 업데이트와 관리자 인증은 사용자의 시험 범위이다.

## 2026-12-09 입력 및 업데이트 표시 수정의 주 앱 교체

닫힌 계정 화면이 포인터 입력을 가로채던 문제와 로그인 전 Dreamscapes 업데이트 버튼이 표시되지 않던 문제를 수정했다. 관련 자동 검사 13건과 iiSDKBuilder의 macOS arm64 전체 앱 빌드·패키징·설치기 생성이 통과했다. 테스트에는 실제 위젯 트리의 합성 포인터 입력과 업데이트 버전·인증된 조회 순서가 포함된다. 생성된 통합 설치기는 서명되지 않은 빌드 산출물이며 로컬 주 앱 교체에 사용하지 않았다.

Society 창 프로세스가 실행 중이지 않은 상태에서 `/Applications/Society/Society.app`만 교체하고 Launch Services에 등록했다. 설치된 주 앱의 실행 파일 SHA-256은 `488d68bd7a19c9b2da37c3659a49d1e0444fde0dc37d97b340a6399342d65dbb`이다. 기존 앱과 식별자·버전·entitlement·Developer ID가 같고 중첩 서명과 실행 파일 해시가 유효하다. 교체 전 앱의 번들·압축 백업과 교체 후 보존한 원본은 `/Volumes/Workspace/.codex-artifacts/Society-backups/20261209-182328-gui-input-heka1lcf/`에 있으며 압축 무결성과 실행 파일 해시를 검증했다.

이 주 앱은 이전 버전처럼 Apple 공증을 받지 않았으므로 `spctl`의 명시적 실행 평가에서 `Unnotarized Developer ID`로 거부된다. 설치된 앱에 격리 속성은 없으며 실제 Society 창을 열어 검증하지는 않았다. Dreamscapes 0.1.1, 별도 Daemon과 Uninstaller 및 사용자 데이터는 변경하지 않았다. Society를 통한 로그인과 실제 업데이트 설치는 사용자가 시험한다.

## 2026-12-09 Society.pkg 전체 재설치

사용자가 전체 패키지 재설치를 선택하여 Society, Daemon, Uninstaller의 Developer ID 서명 번들을 기존 제품 폴더의 소유권과 권한을 유지하는 단일 설치 패키지에 담았다. 기존 영수증과 같은 식별자 `com.iisacc.society.pkg`, 버전 `0.1.0`, 설치 경로 `/Applications/Society`를 사용하며 세 앱 번들을 각각 완전히 교체하도록 구성했다. 패키지와 복구용 패키지는 Developer ID Installer로 서명했고 설치 전 페이로드에서 세 앱의 서명과 실행 파일 해시를 확인했다.

2026-12-09 20:33:28 KST macOS 설치기가 업그레이드 성공을 반환했고 같은 시각으로 설치 영수증이 갱신됐다. 설치된 세 앱은 모두 버전 `0.1.0`이며 중첩 서명과 배포 빌드 실행 파일 해시가 일치한다.

- Society: `488d68bd7a19c9b2da37c3659a49d1e0444fde0dc37d97b340a6399342d65dbb`.
- Daemon: `cc3ef350ae78722b6286fccbbbef3d36bb50c9235070fcd4cf8f75b387480dcf`.
- Uninstaller: `68421b901613e849305764401433e3943bee15789821b9b7da05e6748dfc25fb`.

제품 폴더의 소유자·그룹·`0700` 권한, 제품 소유 표식, Finder 아이콘 정보가 설치 전 백업과 일치한다. 설치 전 폴더 전체와 영수증은 `/Volumes/Workspace/.codex-artifacts/Society-backups/20261209-195222-full-pkg-uzzur84m/`에, 서명된 설치 패키지와 복구 패키지는 `build/pkg-reinstall-20261209-195222-uo7qy93r/`에 보존했다. 관리자 프로세스가 Workspace의 패키지를 읽지 못했던 첫 시도는 설치 전 종료됐고, 두 번째 시도에서는 동일한 서명 패키지를 설치 폴더의 임시 위치에 복사해 사용했다.

Society와 Uninstaller의 GUI 프로세스는 실행하지 않았다. 기존 Daemon 프로세스는 중단하지 않고 유지했으며, 해당 프로세스가 실행 중인 파일의 inode는 새로 설치된 Daemon 실행 파일과 다르다. 새 Daemon은 프로세스를 다시 시작할 때 적용된다. Dreamscapes는 `0.1.1`로 유지했다. 이 패키지는 Developer ID Installer 서명이 유효하지만 Apple 공증을 받지 않아 `spctl`의 명시적 설치 평가는 `Unnotarized Developer ID`로 거부한다.

## 2026-12-10 테스트 런타임 경로

macOS 테스트 빌드는 선택한 `iiSDKCore`의 디렉터리를 실행 경로 앞에 둔다. 서로 다른
설치본이 같은 라이브러리 이름을 제공할 때 테스트와 하위 프로세스가 다른 Core를 불러와
이벤트 루프 ABI가 어긋나는 일을 방지한다. NetworkDrive에서 이전 Core 로딩으로 발생한
비정상 종료를 재현했으며 선택된 Core를 지정한 재실행에서는 해당 사례가 통과했다.
테스트 출력 디렉터리의 무작위 식별자는 빌드별 캐시에 유지하므로 CMake 재구성 후에도
기존 테스트 실행 파일과 CTest 픽스처가 같은 디렉터리를 사용한다. 전체 회귀 결과는
별도로 확인해야 하며 이 개별 검사만으로 전체 성공을 뜻하지 않는다.

## 2026-12-10 서명된 직접 업데이트 빌드

iiSDKBuilder의 macOS arm64 빌드로 Society와 독립 Uninstaller를 생성했다. 계정 Native
라이브러리는 선택된 iiSDKCore와 같은 빌드에서 선택하고 두 앱의 번들에 배치한
라이브러리 UUID를 선택된 입력과 대조한다. iOS 드롭 문법 검사는 Drive 테스트 대상의
실제 SDK 포함 경로와 컴파일 정의를 사용한다. 중단된 슬라이싱이 남긴 임시 파일은
같은 이름의 원본이 있는 경우에만 번들 서명 전에 정리한다.

서명된 0.1.1 앱과 작업자는 각각 공증을 받았다. 별도로 만든 0.1.0 기준에서 앱 트리
증분을 복원해 대상 해시와 서명을 확인하고 공개 ZIP의 압축 해제 결과도 검사했다.
서명된 앱의 네이티브 창 실행, 로컬 서비스 명령, 데몬 SQLite·TLS와 번들 내 라이브러리
매핑을 확인했다. 실제 로그인 세션에서 Society의 증분 업데이트를 실행하고 재시작한 창의 0.1.1 표시와
설치된 앱의 대상 이미지 해시, 서명 및 Gatekeeper 통과를 확인했다. 전체 회귀 결과는 별도로 기록한다.

## 2026-12-10 Society 전체 회귀 결과

macOS arm64의 전체 CTest 196개 중 164개가 통과하고 23개가 실패했으며 9개는
건너뛰었다. 따라서 전체 회귀는 성공하지 않았다. `Society.ManagedApplicationUpdate`,
`Society.IncrementalGrant`, `Society.LocalLicense`, `Society.LocalLicenseInMemory`,
`Society.IosDropSyntax`, `Society.Pairing`, `Society.Account`과 `Society.NetworkDrive`는
이번 전체 실행에서 통과했다. 별도 macOS 배포 단위 검사 14개도 통과했다.

실패에는 새 파일의 본문 복제를 중단한 현재 저장 정책과 과거 페이로드·리비전 생성
전제의 충돌, 기존 QML 루트와 LVRS 동적 라이브러리를 기대하는 검사, 모델 범주와
초기 디렉터리 기대 불일치, 내장 GGUF를 읽지 못하는 iiLocalLLM, 일부 프로세스
종료·시작 시간 초과가 포함된다. 이는 테스트의 기대나 원래 저장 정책을 임의로
바꾸지 않고 해결해야 한다. 서명된 앱의 실제 네이티브 창과 로딩 라이브러리 검사,
운영 카탈로그를 통한 Society 자체 증분 업데이트 성공은 이 전체 회귀와 별도의
검증이다. 다른 제품용 직접 설치 이미지와 잠금 호환 기준 릴리스도 남아 있다.

## 2026-12-10 Society 0.1.2 빌드와 회귀

macOS arm64 Society 전체 빌드와 iiSDKBuilder 배포용 빌드가 성공했다. 전체 CTest
198개 중 189개가 통과하고 9개는 제거된 QML 메인 창에 의존해 건너뛰었으며 실패는
없었다. 일부 통과한 시험 그룹에도 이전 창, 비활성 콘텐츠 임베딩 또는 별도 장비를
필요로 해 건너뛴 하위 사례가 있다. 따라서 전체 기능의 공백 없는 검증을 뜻하지
않는다. LVUI 앱 화면과 뷰모델, 직접 설치·증분 업데이트, 데몬 및 실제 창 MCP 시험은
통과했다.

공개 ZIP에서 추출한 앱을 깨끗한 환경에서 세 번 실행했고 이미지 해시, 두 기준
증분의 복원, Developer ID 서명, Apple 공증과 Gatekeeper를 확인했다. 설치된
0.1.1에서 0.1.2까지 실제 증분을 적용한 뒤 새 앱을 수동으로 열고 대상 해시와
서명을 확인했다. Windows·Linux에서의 직접 설치와 다른 제품의 서명된 앱 이미지
게시 및 적용 검증은 별도 범위이다.


## 2026-12-11 Society 0.1.4 빌드와 후속 회귀

macOS arm64 iiSDKBuilder 배포 빌드와 전체 앱 빌드가 성공했고 앱 관리 관련 CTest 14건이 통과했다. 전체 CTest 재실행 199건 중 189건이 통과하고 9건이 제거된 이전 화면 시험으로 건너뛰었으며, `Society.Drive` 1건이 실패했다. 이 검사는 준비·정리 포함 단독 재실행과 세 차례 반복에서는 통과했다. 해당 전체 실행을 전체 통과로 기록하지 않는다.

실제 Society의 자체 증분과 두 제품의 제거·재설치·증분 갱신은 [Apps 창 계약](AppsMainWindow.md)에 기록한다. 이후 전체 회귀 재시도에서 모델 병합 신호의 시간 초과가 발생하고 공통 시험 디렉터리가 실행 중 사라져 여러 파일 시험이 연쇄 실패했다. 별도 Storage 작업이 같은 `build/`를 사용하여 이 회귀를 중단했다. 이후 Storage 및 리본 작업이 종료된 뒤 같은 `build/`에서 전체 앱 빌드를 다시 완료하고 전체 CTest 199건을 실행했다. 190건이 통과하고 제거된 QML 화면에 의존하는 9건이 건너뛰었으며 실패는 없었다. 앞선 모델 병합·파일 저장소·Drive 검사도 이 전체 실행에서 통과했고 임시 시험 디렉터리는 정리됐다. 이 후속 검증은 Storage 변경을 포함한 현재 소스에 대한 것이며, 앞서 게시한 0.1.4가 이후 Storage 변경을 포함한다는 뜻은 아니다.

## 2026-12-11 Society 0.1.5 빌드와 회귀

Storage와 리본 후속 변경을 포함한 macOS arm64 앱의 iiSDKBuilder 배포 빌드와 `build/` 전체 빌드가 성공했다. 0.1.5에서 앱 관리·설치·제거·증분 갱신 관련 CTest는 준비와 정리를 포함해 13건 모두 통과했다. 앞 절의 전체 CTest 199건 결과는 버전 번호를 0.1.5로 올리기 전 같은 후속 소스에 대한 결과이며 이번에 전체 시험을 재실행했다는 뜻은 아니다. 서명된 운영 릴리스와 실제 자체 업데이트 결과는 [Apps 창 계약](AppsMainWindow.md)에 기록한다.

## 2026-12-15 iOS 스토어 아카이브

사용자의 결정에 따라 iOS·iPadOS 스토어 앱은 [업데이트 정책](UpdatePolicy.md)에 명시한 대로 Apple App Store가 갱신한다. `SOCIETY_IOS_STORE_ARCHIVE`는 기본적으로 꺼져 있으며 iOS 스토어 아카이브에서만 주 앱의 Xcode `SKIP_INSTALL`을 끄고 설치 경로를 지정한다. 내장 확장은 독립 아카이브 제품으로 설치하지 않는다. 별도 CMake 계약 검사는 실제 생성된 Xcode 대상 설정과 기본 구성을 비교한다.

iOS 0.1.11 후보는 실제 iPad Test 8에서 입력과 로그인이 가능했던 iiGUI와 계정 프레젠테이션 패키지를 사용한다. iiGUI, iiGUIPainter, lunasvg, plutovg의 패키지 경로를 같은 prefix로 지정하여 이전 캐시가 입력 그리기 수정을 되돌리지 않게 한다. iiSDKBuilder의 기기용 제품 빌드, 개발 빌드의 네이티브 진입점·Qt·SQLite 심볼 검사와 서명 검증이 통과했다. Xcode 아카이브와 App Store 배포용 IPA 내보내기도 성공했다. 아카이브 실행 파일의 심볼이 제거되어 기존 `_main` 심볼 검사는 아카이브 자체에 적용하지 못했으며, 아카이브와 IPA의 실행 코드가 일치한다. 당시 SQLite 검사는 심볼이 하나도 보이지 않는 경우에도 성공했으므로 그 성공만으로 배포 실행 파일이나 모든 프레임워크에 SQLite 구현이 하나라고 결론 내릴 수 없다. 아래 후속 정적 대조가 이 검사 범위를 명확히 한다.

추가 정적 대조에서 아카이브 링크가 `main.o`의 `_main`을 진입점으로 지정하고, 이 객체가 네이티브 `runSocietyAppsMain`으로 분기하는 것을 확인했다. 심볼이 제거된 아카이브의 `LC_MAIN` 분기 대상은 네이티브 객체의 처음 36바이트와 일치하며 이 36바이트는 아카이브 실행 파일에서 한 번만 나타난다. 이어지는 128바이트 중 재배치 항목을 제외한 100바이트도 일치했다. IPA와 아카이브의 실행 코드·진입 오프셋·iiGUI 장면 설정도 일치한다. 이 확인은 보존된 링크 로그와 중간 객체에 의존하는 정적 증거이며, 배포용 IPA를 실제 기기에서 실행한 결과는 아니다. [정적 대조 결과](../build/ios-store-native-entry-static-evidence-20261215.json)에 아카이브·IPA·링크 입력의 SHA-256을 함께 기록하므로 입력이 달라지면 다시 확인해야 한다.

IPA의 주 앱과 두 확장은 원래 번들 식별자, 버전 0.1.11, 같은 서명 팀과 유효한 배포 프로비저닝을 사용하며 중첩 서명이 유효하다. 주 앱과 파일 제공자에는 원래 App Group이 있다. App Store Connect 업로드 시 현재 Xcode 계정에서 `com.iisacc.society`의 앱 레코드를 찾을 수 없다는 응답을 받아 업로드가 실패했다. 따라서 스토어 심사, 게시, 원래 iPad 앱의 갱신과 데이터 보존은 아직 검증하지 않았다. [아카이브 로그](../build/ios-store-archive-automatic-signing-20261215.log), [내보내기 로그](../build/ios-store-export-0.1.11-20261215.log), [업로드 실패 로그](../build/ios-store-upload-0.1.11-20261215.log)를 보존한다.

보존된 0.1.11 IPA는 이후 원격 목록 페이지의 계정·호스트·커서 결합 수정 전에
만들어졌다. 아카이브 로그는 당시 `RemoteContainerAccess.cpp` 컴파일을 기록한다.
최신 수정의 스토어 배포에는 새 iOS 빌드와 아카이브가 필요하며, 앱 레코드 조회와
아래 개인정보 선언·링크 검토도 해결되지 않았다.

### 2026-12-16 스토어 후보의 정적 정합성 확인

보존된 IPA의 SHA-256은 `da519ebec299e64ec66c7fdda0529226502b4c2d14d7e09052de4f9011209f25`이다. 주 앱, 확장과 프레임워크의 24개 번들을 확인했으며 IPA 안에서 `PrivacyInfo.xcprivacy`는 발견되지 않았다. 그중 주 앱과 파일 제공자 확장을 포함한 11개 번들의 실행 파일에는 파일 메타데이터, 디스크 공간, 시스템 부팅 시각 또는 사용자 기본 설정에 관한 Apple의 사용 사유 선언 대상 API에 해당하는 가져오기 심볼이 보였다. [번들별 정적 검사 결과](../build/ios-store-011-privacy-static-audit-20261216.json)는 호출 여부나 승인된 사용 사유를 증명하지 않으며 동적 호출과 정적으로 해결된 호출을 놓칠 수 있다.

[Apple의 사용 사유 API 지침](https://developer.apple.com/documentation/bundleresources/describing-use-of-required-reason-api)은 해당 API를 사용하는 실행 파일과 동적 라이브러리의 번들에 실제 사용에 맞는 개인정보 매니페스트를 요구한다. 번들별 호출 경로와 데이터 흐름을 확인하여 적합한 사유를 정한 뒤 선언하고 스토어 검증을 다시 해야 한다. SQLite 3.49.1을 포함한 프레임워크 네 개에서 `statfs` 계열 가져오기 심볼도 확인됐으며 이 SQLite 소스에도 해당 계열의 호출 코드가 있다. 파일 시스템 식별과 잠금 선택만을 위한 호출은 공간 부족에 대한 동작을 뜻하지 않는다. [Apple 개발자 포럼의 DTS 답변](https://developer.apple.com/forums/thread/861564)은 이 용도에 맞는 기존 디스크 공간 사유가 없다고 설명하므로, 실제 용도를 조사하기 전에 다른 사유를 추정하여 선언하지 않는다. 아카이브 링크 로그와 실행 파일 문자열에는 정적 OpenSSL 링크의 흔적이 있고 OpenSSL은 [Apple의 서드파티 SDK 목록](https://developer.apple.com/support/third-party-SDK-requirements/)에 있으므로 패키징 형태와 해당 버전의 개인정보 매니페스트·서명 의무도 따로 확인해야 한다. 이 정적 발견은 App Store Connect의 실제 심사 결과가 아니다.

SQLite 재확인에서 아카이브 주 실행 파일은 `_sqlite3Malloc` 정의가 보이지 않지만 UUID가 일치하는 dSYM에는 정의 하나가 보인다. `iiFileProviderCatalog`, `iiFileProviderNative`, `iiFileProviderObjects`, `iiSocietyContainerFileTree` 프레임워크에는 각각 비공개 정의 하나가 보인다. [심볼·해시 대조 결과](../build/ios-store-011-sqlite-static-audit-20261216.json)는 각 바이너리에서 관찰한 심볼만 기록하며, 여러 구현의 런타임 충돌이나 실제 크래시를 입증하지 않는다. 빌드 후 검사는 이제 주 실행 파일에서 해당 정의가 보이지 않을 때 미확인으로 실패하고, 하나가 보일 때도 그 관찰 범위만 보고한다. Society의 macOS 전체 증분 빌드와 iOS 빌드·스토어 아카이브 계약 시험은 통과했다. 수정된 검사로 새 iOS 아카이브를 빌드하지는 않았다. 프레임워크 전체의 링크 일관성과 심볼이 다른 구현의 존재 여부는 별도 검토가 필요하다.

아카이브 링크 로그에 기재된 Qt iOS `libqsqlite.a`와 iiFileProvider의 SQLite 정적
라이브러리는 각각 비공개 `_sqlite3Malloc` 정의를 포함한다. Qt 드라이버의 별도
객체는 `sqlite3_open_v2`도 참조한다. [링크 입력 정적 대조](../build/ios-store-011-sqlite-link-input-audit-20261216.json)는 라이브러리의 해시와 심볼을 보존하지만, 이 사실만으로 각 객체가 최종 실행 파일에 추출되거나 실행됐다고 입증하지는 않는다. 따라서 파일 공급자 설정만 시스템 SQLite로 바꾸어도 Qt에 포함된 구현이 사라진다고 가정하지 않는다. 스토어용 해결책은 드라이버와 각 프레임워크의 링크 경계 및 실제 호출을 함께 확인해야 한다.

후속 정적 대조에서 보존된 iOS FileTree의 `InventoryIndex.o`는 파일 제공자
프레임워크의 `openDatabase`를 가져오고, FileTree는 별도 비공개 SQLite의
처리 함수를 보유한 것으로 확인됐다. 다른 SQLite 구현에서 만든 연결 포인터가
파일 목록 처리에 전달될 수 있는 경계를 제거하여, 인벤토리 연결의 생성·사용·
종료가 FileTree에 연결된 SQLite를 사용하도록 수정했다. 수정 전후의 iOS 객체와
프레임워크 심볼 대조 및 macOS 격리 회귀는 [파일 로딩 계약](../../../SDK/iiSocietyContainer/docs/FileLoading.md)을 따른다.
이는 기존 크래시의 원인을 확정하거나 모든 프레임워크의 SQLite 경계를 검증한
결과가 아니다. 보존된 0.1.11 IPA에는 수정이 없고 새 iOS 앱 아카이브·기기 실행·
스토어 검증은 남아 있다.

### 2026-12-16 최신 SDK의 iOS 개발 빌드

수정된 iOS iiSocietyContainer와 최신 iiSocietyHelper를 명시한 arm64 Society
개발 번들을 별도의 `build/` 하위 iiSDKBuilder 트리에서 빌드했다. 첫 시도에서는
정적 사진 브리지의 Qt 플러그인 자동 탐색이 없는 `FFmpeg::avformat` 대상을
참조하는 CMake 오류를 기록했다. 빌더는 해당 브리지 단계를 성공으로 표시했으므로
앱 구성 단계에서 이 시도를 의도적으로 중단하고 오류 로그를 보존했다. 다음
빌드에서는 그 정적 브리지에만 플러그인 자동 탐색 제외를 지정하고 앱의 플러그인
설정은 유지했다. [첫 시도 보고서](../build/iiSDKBuilder/ios-sync-integrated-20261216/report.json)와
[당시 개발 빌드 보고서](../build/iiSDKBuilder/ios-sync-integrated-clean-20261216/report.json)를 구분한다.
당시 개발 빌드의 각 구성 로그에는 `CMake Error:`가 없고 Society 대상 빌드가 완료됐다.
이 플래그는 당시 격리 빌드 설정에만 적용했고 일회성 매니페스트는 정리했다.
이후 독립적인 iOS 정적 사진 브리지에 한하여 플러그인 자동 탐색의 기본 범위를
소스에 반영했다. 실제 iOS SDK의 독립 브리지 빌드는 호출자 플래그 없이 통과했고,
이전 Society 빌드에 링크된 브리지 객체와 새 객체는 바이트 단위로 일치했다.
상위 앱의 설정과 명시적 재정의는 보존한다. 이는 브리지의 빌드 정합성 확인이며
수정 이후 전체 Society 스토어 아카이브를 다시 만든 결과는 아니다.
[사진 브리지 대조 결과](../../../SDK/iiPhotoLibrary/build/qt-bridge-plugin-scope-evidence-20261216.json)를 보존한다.
이후 새 사진 모듈, 수정된 컨테이너와 최신 Helper를 함께 선택해 Society iOS
개발 번들을 다시 빌드했다. 사진 브리지에는 호출자 플러그인 제외 플래그를
전달하지 않았고 모든 구성 로그에 `CMake Error:`가 없었다. 실제 앱 링크에는
새 사진 모듈·브리지와 Helper가 포함됐으며, FileTree 코드도 선택한 SDK와
일치했다. 네이티브 진입점과 Qt·주 실행 파일 SQLite의 정적 검사도 통과했다.
[후속 제품 빌드](../build/iiSDKBuilder/ios-bridge-defaults-20261216/report.json)와
[정적 대조](../build/ios-bridge-defaults-static-evidence-20261216.json)를 보존한다.
스토어 아카이브 설정과 iOS 빌드 계약의 CTest는 준비·정리를 포함해 4건
통과했으며 시험용 자원 디렉터리는 정리됐다. [계약 시험 기록](../build/ios-sync-integrated-contract-tests-20261216.log)을 보존한다.

앞선 개발 번들의 FileTree `__TEXT,__text`는 선택한 수정 SDK와 해시가 같으며 파일 제공자의
SQLite 연결 생성 함수를 가져오지 않는다. 최신 Helper 정적 라이브러리는 주 실행
파일의 링크 입력에 있고 `RemoteFiles::browse()` 정의도 보인다. 링크 입력의 객체는
같은 Helper 빌드에서 생성된 객체와 해시가 일치한다. 선택한 계정 화면 리소스도
현재 원본과 해시가 같다. 네이티브 진입점, 프레임워크의 중복 Qt Core와 주 실행
파일의 SQLite 할당자에 관한 빌드 후 정적 검사도 다시 통과했다. SQLite 검사는
다른 프레임워크의 독립 구현까지 하나라고 보장하지 않는다. 경로와 해시는
[정적 대조 결과](../build/ios-sync-integrated-static-evidence-20261216.json)에 있다.

위에서 비교한 두 번들은 식별자 `com.iisacc.society`, 버전 0.1.8의 서명되지 않은 개발 빌드이다.
두 번들 안에서 `PrivacyInfo.xcprivacy`는 발견되지 않았다. 새로운 스토어용
아카이브·IPA 작성, 업로드, 설치 및 실제 기기 실행은 하지 않았다. 위의 개인정보
선언과 App Store Connect 앱 레코드 문제는 여전히 별도 해결 대상이며, 보존된 기존
0.1.11 아카이브 실행 파일의 해시는 바뀌지 않았다.

그 후 직접 쓰기의 수신 상태 수정을 포함한 iOS 개발 번들을 같은 식별자와
버전 0.1.8로 다시 빌드했다. 호출자가 사진 브리지의 플러그인 제외 옵션을
전달하지 않았으며 모든 구성 로그에 `CMake Error:`가 없었다. 주 실행 파일은
지정한 Helper·사진 라이브러리·브리지를 링크했고 FileTree 코드 영역은 선택한
SDK와 같았다. 네이티브 진입점, 내장 프레임워크의 중복 Qt Core와 주 실행 파일의
SQLite 할당자에 대한 정적 검사도 통과했다. SQLite 검사는 다른 프레임워크까지
포함하지 않는다. 이후 Windows 전용 게시 경로를 변경하고 다시 빌드한 iOS Helper의
48개 객체는 이 제품 링크 입력의 객체와 모두 같지만 아카이브 전체 해시는 달랐다.
[제품 빌드](../build/iiSDKBuilder/write-receipt-product-ios-20261216/report.json),
[정적 확인](../build/write-receipt-product-ios-evidence-20261216.json)과
[객체 대조](../build/direct-publication-verification-20261216.json)를 보존한다.

이 개발 번들은 서명되지 않았고 `PrivacyInfo.xcprivacy`는 발견되지 않았다.
새 스토어 아카이브·IPA 작성, 업로드, 설치와 실기기 실행은 하지 않았다.
이전 아카이브와 개발 번들은 보존했고 App Store Connect 앱 레코드 및 개인정보
선언의 확인 상태를 이 빌드로 해결된 것으로 취급하지 않는다.

후속 개발 번들의 주 앱·확장·프레임워크 24개를 이전 IPA와 같은 가져오기
심볼 분류로 대조했다. 11개 번들에 후보 심볼이 있었고 번들별 후보 집합은
이전 감사와 같았다. 개발 번들에서 개인정보 매니페스트는 발견되지 않았다.
이 관찰은 실제 호출·데이터 흐름·허용된 사용 사유나 App Store 심사 결과를
증명하지 않으며 동적 호출과 정적으로 해결된 호출은 놓칠 수 있다. 서로 다른
시점의 이전 IPA와 서명되지 않은 개발 빌드를 비교한 결과이다.
[개발 번들 정적 감사](../build/ios-development-privacy-imports-20261216.json)를 보존한다.

당시 네트워크 소스의 macOS 0.1.11 iiSDKBuilder 제품 빌드는 Society·Daemon·Uninstaller를 모두 생성했다. 세 구성요소의 Apple 공증이 승인되었고 전체 배포 디렉터리 이미지와 공개 ZIP을 서로 대조했다. 0.1.10을 기준으로 만든 `iibundle1` 증분을 별도 디렉터리에 복원해 대상 이미지 해시와 세 구성요소의 서명·공증을 확인했다. 운영 카탈로그 반영과 실제 설치본 적용은 별도 단계이다.

이후 최신 페이지 출처 수정과 Helper를 포함한 macOS 0.1.12 로컬 후보도 별도
빌드·서명·공증하고 0.1.10 기준의 직접 증분 복원을 확인했다. 이 후보는 아직
릴리스 저장소에 업로드하거나 설치·실행하지 않았고 운영 카탈로그에도 반영하지
않았다. 제품 이미지와 증분의
정확한 해시 및 남은 확인은 [자체 호스팅 기록](SelfHosting.md#2026-12-16-macos-0112-로컬-후보)에 있다.


### 2026-12-16 계정 수명 수정 이후 iOS 개발 빌드

계정 수명 수정 이후의 Helper와 기기별 다중 클라이언트 중계를 반영한
WebServer를 지정하여 Society iOS 개발 번들을 별도의 `build/`에서 다시 빌드했다.
첫 시도는 컴파일과 링크가 성공했으나 컴파일 전용 설정에 패키징 중지 옵션이
빠져 두 정적 브리지에서 Builder의 패키징 정책 검사에 실패했다. 기존 iOS
빌드처럼 패키징을 요청하지 않는 설정을 명시한 뒤 재빌드가 성공했으며, 두
번의 컴파일 계획은 같다. 정적 연결을 전역 허용하지 않았고 계정·사진 브리지의
정적 연결은 보고서에 남는다. [최초 실패 보고서](../build/account-lifetime-product-ios-static-policy-initial-report-20261216.json),
[컴파일 전용 입력](../resources/iiSDKBuilder/account-lifetime-product-ios-compile-only-20261216.json),
[완료 보고서](../build/iiSDKBuilder/account-lifetime-product-ios-20261216/report.json)를
구분해 보존한다.

번들은 iOS arm64, 버전·빌드 0.1.8이며 지정한 Helper와 WebServer 아카이브가
링크 명령의 입력에 있다. 번들 FileTree의 `__TEXT,__text`는 선택한 SDK와 같다.
네이티브 진입점, 내장 프레임워크의 중복 Qt Core, 주 실행 파일의 SQLite 할당자,
`@rpath` 프레임워크 의존성에 관한 정적 검사 네 가지가 통과했다. SQLite 검사는
다른 프레임워크의 구현을 보장하지 않는다. 주 실행 파일에 표시되는 심볼에서
독립 `iiSocietyHelper::Client`는 관찰되지 않았고 제품의
`NetworkDriveController` 심볼은 관찰되었다. 아카이브가 링크 입력에 있다고
그 모든 객체가 포함되거나 실행되었다고 단정하지 않는다.
[검사와 빌드 입력 대조](../build/account-lifetime-product-ios-evidence-20261216.json)를
보존한다.

이 번들은 서명과 프로비저닝 프로파일이 없고 `PrivacyInfo.xcprivacy`도 발견되지
않았다. 개인정보 선언의 필요 여부와 내용은 별도로 확인해야 한다. 이번 빌드에서
스토어 아카이브·IPA 작성, 업로드, 기기 설치 또는 실행은 하지 않았다. 기존
Test 8의 실기기 시험 결과를 이 최신 번들의 동작 검증으로 취급하지 않는다.


### 2026-12-16 제품 계정 수명 수정 이후 iOS 개발 빌드

공유 계정의 중계 탐색 소유권과 계정 소멸·교체 시 정리 순서 수정을 반영하여
Society iOS arm64 개발 번들을 별도의 iiSDKBuilder 트리에서 다시 빌드했다.
선택한 Helper와 웹서버가 링크 입력에 있고, 소유자별 탐색 API의 정의가 주 실행
파일의 심볼에 보인다. FileTree 코드 영역은 선택한 SDK와 같으며 네이티브
진입점, 내장 프레임워크의 Qt Core, 주 실행 파일의 SQLite 할당자와 프레임워크
의존성에 관한 정적 검사 네 가지가 통과했다. SQLite 검사는 다른 프레임워크의
구현까지 하나라고 보장하지 않는다. [빌드·정적 증거](../build/relay-owner-product-ios-evidence-20261216.json)를 보존한다.

번들의 버전·빌드는 0.1.8이고 서명 및 프로비저닝 프로파일이 없다.
`PrivacyInfo.xcprivacy`는 발견되지 않았다. 이 산출물로 스토어 아카이브·IPA를
작성하거나 업로드·설치·실기기 실행하지 않았고, 개인정보 선언과 App Store
Connect 앱 레코드는 별도 확인이 필요하다.

---
수정: Codex (OpenAI Codex) · 2026-12-09 17:27 KST · 업데이트 지원 주 앱 빌드와 로컬 교체 기록
수정: Codex (OpenAI Codex) · 2026-12-09 19:01 KST · GUI 입력 및 업데이트 표시 수정의 검증과 주 앱 교체 기록
수정: Codex (OpenAI Codex) · 2026-12-09 20:35 KST · Society 전체 패키지 재설치와 세 앱 상태 기록
수정: Codex (OpenAI Codex) · 2026-12-10 12:44 KST · 테스트 Core 실행 경로와 픽스처 식별자 고정 기록

수정: Codex (OpenAI Codex) · 2026-12-10 14:21 KST · Core와 Native SDK 일치 및 공증된 직접 업데이트 빌드 기록

수정: Codex (OpenAI Codex) · 2026-12-10 14:24 KST · 운영 백엔드와 Society 실제 증분 업데이트 결과 기록

수정: Codex (OpenAI Codex) · 2026-12-10 14:34 KST · 전체 회귀의 성공·실패·건너뜀과 잔여 범위 기록

수정: Codex (OpenAI Codex) · 2026-12-10 21:06 KST · Society 0.1.2 전체 빌드·회귀 및 건너뛴 검증 범위 기록

수정: Codex (OpenAI Codex) · 2026-12-11 12:02 KST · Society 0.1.5 전체 빌드와 앱 관리 관련 회귀의 범위를 기록한다.

수정: Codex (GPT-6) · 2026-12-15 23:10 KST · iOS 스토어 아카이브와 배포 서명 및 업로드 한계를 기록
수정: Codex (GPT-6) · 2026-12-15 23:42 KST · 심볼이 제거된 iOS 아카이브의 진입 분기 정적 대조를 기록
수정: Codex (GPT-6) · 2026-12-16 01:13 KST · 스토어 후보의 개인정보 매니페스트와 SQLite 심볼 검사 범위를 정정

## 작성·변경 기록

- 변경: Codex | 2026-12-09T17:27:00+09:00 | 업데이트 지원 주 앱 빌드와 로컬 교체 기록
- 변경: Codex | 2026-12-09T19:01:00+09:00 | GUI 입력 및 업데이트 표시 수정의 검증과 주 앱 교체 기록
- 변경: Codex | 2026-12-09T20:35:40+09:00 | Society 전체 패키지 재설치와 세 앱 상태 기록
- 변경: Codex | 2026-12-10T12:44+09:00 | 테스트 Core 실행 경로와 픽스처 식별자 고정 기록
- 변경: Codex | 2026-12-10T14:21:21+09:00 | Core와 Native SDK 일치 및 공증된 직접 업데이트 빌드 기록
- 변경: Codex | 2026-12-10T14:24:38+09:00 | 운영 백엔드와 Society 실제 증분 업데이트 결과 기록
- 변경: Codex | 2026-12-10T14:34:28+09:00 | 전체 회귀의 성공·실패·건너뜀과 잔여 범위 기록
- 변경: Codex | 2026-12-10T21:06:51+09:00 | Society 0.1.2 전체 빌드·회귀 및 건너뛴 검증 범위 기록
- 변경: Codex | 2026-12-11T08:23:48+09:00 | 0.1.4 빌드와 전체 회귀의 실패·건너뜀·충돌 중단을 기록한다.
- 변경: Codex | 2026-12-11T10:54:51+09:00 | Storage 작업 종료 후 전체 빌드와 CTest 190건 통과·9건 건너뜀을 기록한다.
- 변경: Codex | 2026-12-11T12:02:48+09:00 | Society 0.1.5 전체 빌드와 앱 관리 관련 회귀의 범위를 기록한다.
수정: Codex (OpenAI Codex) · 2026-12-11 16:42 KST · 키보드 포커스 계약을 지원하는 iiGUI 선택 기준을 기록한다.
- 변경: Codex | 2026-12-11T16:42:00+09:00 | Society와 보조 뷰의 iiGUI 최소 버전과 로컬 패키지 선택 기준을 명시한다.
수정: Codex (OpenAI Codex) · 2026-12-11 17:51 KST · iiGUI 포커스 계약 수정의 빌드 결과와 회귀 기록을 연결한다.
- 변경: Codex | 2026-12-11T17:51:32+09:00 | iiGUI 포커스 계약 수정의 빌드 결과와 회귀 기록을 연결한다.
- 변경: Codex | 2026-12-15T23:10:00+09:00 | iOS 스토어 빌드 설정, 배포 IPA 검증과 앱 레코드 조회 실패를 기록한다.
- 변경: Codex | 2026-12-15T23:42:00+09:00 | 아카이브 진입 분기와 링크 객체·IPA 실행 코드의 정적 일치 범위를 기록한다.
- 변경: Codex | 2026-12-16T01:13:07+09:00 | iOS 스토어 후보의 개인정보 선언 미확인과 SQLite 심볼 검사의 한계를 기록한다.
수정: Codex (GPT-6) · 2026-12-16 01:45 KST · iOS SQLite 링크 입력의 별도 구현과 추론 한계를 기록한다.
- 변경: Codex | 2026-12-16T01:45:46+09:00 | Qt와 iiFileProvider SQLite 정적 라이브러리의 심볼·해시 대조를 추가한다.
수정: Codex (GPT-6) · 2026-12-16 02:11 KST · Apple 보조 도구의 상위 플랫폼 전달과 독립 빌드 출력 보존 계약을 기록한다.
- 변경: Codex | 2026-12-16T02:11:11+09:00 | SDK 설정 전달, 플랫폼 표식 격리 및 빌드·회귀 범위를 명시한다.
수정: Codex (GPT-6) · 2026-12-16 02:12 KST · 최종 회귀와 목록 구분자 검사의 범위를 정리한다.
- 변경: Codex | 2026-12-16T02:12:31+09:00 | 기존 무표식 번들 보존까지 검증한 시험 기록으로 갱신한다.

---
수정: Codex (GPT-6) · 2026-12-16 02:31 KST · 실제 격리 제품 빌드의 SDK 전달과 정적 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T02:31:10+09:00 | Xcode SDK 제품 빌드와 보조 도구·서명·Helper 대조 결과를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 03:24 KST · 최신 macOS 로컬 후보와 이전 iOS IPA의 소스 시점을 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T03:24:01+09:00 | 공증된 0.1.12 후보와 iOS 스토어 재빌드 필요성을 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 05:51 KST · iOS 인벤토리 SQLite 연결 경계 수정과 보존된 아카이브의 차이 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T05:51:02+09:00 | 프레임워크 간 SQLite 연결 소유권과 실제 크래시·스토어 검증의 차이를 명시한다.

---
수정: Codex (GPT-6) · 2026-12-16 06:18 KST · 최신 iOS 개발 번들의 의존성, 정적 검사와 스토어 미완료 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T06:18:00+09:00 | iOS 개발 빌드의 브리지 설정 오류, SDK 링크 대조와 배포 제한을 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 06:20 KST · iOS 빌드 및 아카이브 계약 시험 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T06:20:05+09:00 | 격리된 iOS 빌드·스토어 아카이브 계약 시험 결과를 추가한다.

---
수정: Codex (GPT-6) · 2026-12-16 06:21 KST · 일회성 브리지 빌드 설정과 지속 설정의 차이 명시

## 작성·변경 기록

- 변경: Codex | 2026-12-16T06:21:14+09:00 | 사진 브리지의 빌드별 플래그와 스토어 설정의 미검증 범위를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 06:36 KST · iOS 사진 브리지의 지속 설정과 별도 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T06:36:00+09:00 | 사진 브리지 기본 설정의 소스 반영과 iOS 객체 대조 및 남은 스토어 빌드를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 06:52 KST · 최신 사진 모듈을 포함한 Society iOS 개발 빌드 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T06:52:00+09:00 | 우회 플래그 없는 사진 브리지와 최신 SDK들의 제품 링크·정적 검사 결과를 추가한다.

---
수정: Codex (GPT-6) · 2026-12-16 07:46 KST · 후속 iOS 개발 빌드의 객체 대조와 스토어 미완료 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T07:46:14+09:00 | 후속 iOS 개발 빌드의 객체 대조와 스토어 미완료 범위 기록.

---
수정: Codex (GPT-6) · 2026-12-16 07:55 KST · 후속 iOS 개발 번들의 개인정보 후보 심볼 대조 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T07:55:48+09:00 | 개발 번들과 이전 IPA의 후보 심볼 및 미검증 범위를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 11:16 KST · 최신 iOS 개발 빌드와 정적 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T11:16:27+09:00 | iOS 컴파일 전용 결과, 제품 경로와 스토어 미완료 범위를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 12:27 KST · 공유 계정 탐색과 플랫폼 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T12:27:09+09:00 | 계정 수명과 각 플랫폼의 빌드·회귀 및 미배포 범위를 기록한다.


## 2026-12-16 0.12.1 후보의 계정 수명 빌드

이 절은 당시 0.12.1 후보의 기록이며, 현재 결과는 아래 Helper 0.13 빌드 기록을 따른다.

계정 전환과 로그아웃 경합을 수정한 동일 소스 및 선택한 Helper·웹서버로 iiSDKBuilder 빌드를 수행했다. macOS arm64의 Society, Daemon, Uninstaller 개발 번들은 서명 검증을 통과했고 서명은 임시 개발용이다. Society와 Daemon에 포함된 Helper 실행 코드 영역은 선택한 Helper와 일치했다. 빌드 후의 계정 수명 시험은 선택한 Helper와 웹서버 라이브러리를 실제로 불러와 통과했다. [macOS 증거](../build/nearby-lifecycle-product-macos-evidence-20261216.json)는 바이너리와 시험 로그를 기록한다.

iOS arm64 기기용 개발 번들은 네 가지 정적 진입점·런타임 검사를 통과했다. 해당 번들은 서명되지 않았고 프로비저닝 파일 및 `PrivacyInfo.xcprivacy`가 관찰되지 않았다. App Store 제출용 아카이브, 스토어 심사와 실제 설치는 확인하지 않았다. [iOS 증거](../build/nearby-lifecycle-product-ios-evidence-20261216.json)는 최초 플랫폼 판독을 `vtool` 결과로 교정한 내역도 보존한다.

Windows x64 Society·Daemon·Uninstaller는 교차 컴파일되었으며 앞의 두 실행 파일이 선택된 Helper와 웹서버 DLL을 가져오도록 연결되었다. 패키징을 요청하지 않은 빌드 출력에는 실행에 필요한 DLL이 없고 컴파일 경고가 88건 관찰되었다. 실제 Windows 실행이나 패키지 검증은 하지 않았다. [Windows 증거](../build/nearby-lifecycle-product-windows-evidence-20261216.json)에 경로와 해시를 기록한다.

해당 0.12.1 후보는 공개 클래스 내부 배치가 이전과 달랐지만 공유 라이브러리 설치 이름이 같았다. 당시에는 제품과 Helper를 같은 빌드로 묶어야 했고 공유 SDK의 독립 배포 전 ABI 분리가 필요했다. 이 문제의 후속 조치는 아래 0.13 기록에 있다. 위 세 플랫폼 결과는 개발·교차 빌드이며 설치된 앱의 갱신, 실행 중인 호스트의 교체 또는 운영 서비스 배포를 뜻하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-16 13:27 KST · 계정 수명 수정의 플랫폼별 빌드 증거와 미배포 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T13:27:40+09:00 | 계정 수명 수정의 플랫폼별 빌드 증거와 미배포 범위 기록.


## 2026-12-16 Helper 0.13 플랫폼 빌드

새 Helper ABI를 명시적으로 선택해 iiSDKBuilder로 제품을 다시 빌드했다. macOS arm64 Society·Daemon·Uninstaller 개발 번들은 서명 검증을 통과했으며 서명은 임시 개발용이다. Society와 Daemon은 번들 내부의 `libiiSocietyHelper.0.13.dylib`을 참조하고 실행 코드 영역은 선택한 SDK와 일치한다. 세 앱의 버전 및 빌드 번호는 모두 0.1.8로 유지되었다. 빌드 후 7개 CTest 항목이 통과했고 선택한 Helper·웹서버 로딩도 확인했다. [macOS 증거](../build/abi-013-product-macos-evidence-20261216.json)를 보존한다.

iOS arm64 기기용 개발 번들은 선택한 0.13 정적 Helper를 연결하고 진입점·Qt·SQLite·프레임워크 관련 네 가지 정적 검사를 통과했다. 번들은 서명되지 않았고 프로비저닝 파일과 `PrivacyInfo.xcprivacy`는 관찰되지 않았다. 스토어 제출용 아카이브나 실제 기기 갱신은 수행하지 않았다. [iOS 증거](../build/abi-013-product-ios-evidence-20261216.json)를 보존한다.

Windows x64 Society·Daemon·Uninstaller 교차 빌드는 성공했다. Society와 Daemon은 `libiiSocietyHelper-0.13.dll`과 웹서버 DLL을 가져오고 이전 `libiiSocietyHelper.dll`은 가져오지 않는다. 패키징하지 않은 출력에는 실행 DLL이 없으며 컴파일 경고 88건이 남았다. Windows 실행과 배포는 검증하지 않았다. [Windows 증거](../build/abi-013-product-windows-evidence-20261216.json)를 보존한다.

이전 0.12와 새 0.13 Core 파일은 격리 설치 경로에서 별도 이름으로 공존했다. 이는 파일과 로더 이름의 정적 검사이며 동일 프로세스 혼합 실행이나 실제 SDK 설치의 증거가 아니다. 기존 호스트·중계와 설치 앱은 교체하지 않았다.

---
수정: Codex (GPT-6) · 2026-12-16 14:03 KST · Helper 0.13 제품 빌드와 ABI 분리 증거 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T14:03:56+09:00 | Helper 0.13 제품 빌드와 ABI 분리 증거 기록.

## 2026-12-16 발견 수명 수정의 최종 플랫폼 빌드

발견 인증 만료와 초대 재진입을 수정한 Helper를 지정해 세 플랫폼의 제품을
iiSDKBuilder로 다시 빌드했다. macOS arm64의 Society·Daemon·Uninstaller는
버전과 빌드가 모두 0.1.8인 개발 번들이고 세 번들의 서명 검증은 통과했다.
서명은 임시 서명이다. Society와 Daemon에 포함된 Helper의 실행 코드 영역은
선택한 최종 Helper와 일치하며, 관련 제품 CTest 7개도 통과했다.
[macOS 증거](../build/nearby-final-product-macos-evidence-20261216.json)를 보존한다.

iOS arm64 개발 번들은 최종 Helper 정적 아카이브를 링크하고 네이티브 진입점,
내장 Qt Core, 주 실행 파일의 SQLite 할당자와 프레임워크 의존성에 대한 정적
검사 네 가지가 통과했다. 주 실행 파일에는 발견 수신·만료·취소·초대 심볼이
관찰되었다. 이 번들은 버전·빌드 0.1.8이며 서명·프로비저닝 프로파일과
`PrivacyInfo.xcprivacy`가 없다. SQLite 검사는 다른 프레임워크의 구현 전체를
보장하지 않는다. 스토어 아카이브·업로드·실기기 실행은 하지 않았다.
[iOS 증거](../build/nearby-final-product-ios-evidence-20261216.json)를 보존한다.

Windows x64의 Society·Daemon·Uninstaller 교차 빌드는 성공했다. Society와
Daemon의 PE 가져오기는 `libiiSocietyHelper-0.13.dll`과 웹서버 DLL을 지정한다.
개발 출력 폴더에는 실행에 필요한 DLL이 복사되지 않았고 경고 88건이 관찰되었다.
선택한 최종 Helper DLL은 별도 SDK 빌드에 존재하지만 이 결과는 Windows에서의
DLL 로딩·앱 실행·기기 통신을 증명하지 않는다.
[Windows 증거](../build/nearby-final-product-windows-evidence-20261216.json)를 보존한다.

모든 결과는 개발 또는 교차 빌드이다. 실행 중인 호스트와 운영 중계, 설치된 앱을
교체하지 않았고 iOS·iPadOS의 실제 갱신은 App Store 경로로 남는다.

## 2026-12-16 동기화 재시작 경계의 제품 빌드

알림을 받는 도중 동기화를 중단하고 재시작해도 이전 세대의 요청이 새 세대에
섞이지 않도록 수정한 Helper로 제품을 다시 빌드했다. macOS arm64 개발용
Society와 Daemon에 포함된 Helper의 실행 코드가 선택한 Helper와 일치했고,
합성 계정과 로컬 시험을 사용하는 관련 제품 CTest 7개가 통과했다. 이 7개에는
시험 저장소 준비와 정리 항목이 포함된다. 네 시험 프로세스가 선택한 Helper를
불러온 것도 확인했다. [macOS 증거](../build/synchronizer-reentrant-product-macos-evidence-20261216.json)를
보존한다.

iOS arm64 개발 번들은 수정된 Helper 아카이브 경로를 링크했고 실행 파일의
해시가 이전 개발 빌드와 달라졌다. 네이티브 진입점, 내장 Qt Core, 주 실행
파일의 SQLite 할당자와 프레임워크 의존성에 관한 정적 검사 네 가지가 통과했다.
이 번들은 서명되지 않았으며 `PrivacyInfo.xcprivacy`는 발견되지 않았다.
첫 검사 호출은 번들 대신 실행 파일을 요구하는 인수에 번들을 전달하여 실패했고,
올바른 인수로 다시 실행한 결과를 기록했다. [iOS 증거](../build/synchronizer-reentrant-product-ios-evidence-20261216.json)는
실행이나 스토어 심사 결과가 아니다.

Windows x64의 Society·Daemon·Uninstaller 교차 빌드도 통과했다. Society와
Daemon은 Helper 0.13과 웹서버 DLL을 가져오지만 개발 출력 폴더에는 DLL이
없다. [Windows 증거](../build/synchronizer-reentrant-product-windows-evidence-20261216.json)는
패키지·DLL 로딩·실기기 실행을 입증하지 않는다. 이전에 확인된 개인정보 선언,
App Store Connect 앱 레코드와 실제 스토어 갱신은 별도로 남아 있다.

이전 증거가 가리키던 일부 `build/` 경로는 이번 증분 빌드에서 갱신되었다.
이전 증거의 해시는 당시 산출물의 기록이며 현재 같은 경로의 파일과 일치한다고
가정하지 않는다. 실행 중인 호스트와 운영 중계, 설치 앱은 교체하지 않았다.

## 2026-12-16 독립 Client 수명 수정의 제품 대조

독립 iiSocietyHelper `Client`의 시작·중단 알림 재진입을 수정한 뒤 iOS arm64
Society 개발 번들을 별도 경로에 다시 빌드했다. 빌드는 성공했고 네이티브
진입점, 내장 Qt Core, 주 실행 파일의 SQLite 할당자와 프레임워크 의존성에 대한
정적 검사 네 가지가 통과했다. 링크 로그는 새 Helper 아카이브 경로를 기록한다.
그러나 주 실행 파일에서 독립 `Client`의 정의 심볼은 관찰되지 않았으므로 그
아카이브에 있는 모든 객체, 특히 해당 수정이 앱에 포함되었다고 단정하지 않는다.
Society의 `NetworkDriveController`와 독립 `Client`의 경로는 별도이다.

개발 번들은 버전·빌드 0.1.8이고 서명·프로비저닝 프로파일과
`PrivacyInfo.xcprivacy`가 없다. 스토어 아카이브·업로드·설치나 실기기 실행은
하지 않았다. [iOS 빌드 증거](../build/client-start-reentrancy-product-ios-evidence-20261216.json)를
보존한다.

macOS에서 기존 제품 시험 실행 파일에 새 Helper를 지정한 합성 계정·루프백
실행은 세 데스크톱 복제와 클라이언트 중계 탐색의 세 사례가 통과했다. 동적
로더 로그에서 새 Helper 경로와 시험용 저장소 정리를 확인했다. 앞선 CTest
네 항목은 통과했지만 CTest의 환경 설정이 이전 Helper를 선택했으므로 새 Helper
검증으로 집계하지 않는다. [제품 회귀 증거](../build/client-start-reentrancy-product-macos-evidence-20261216.json)를
보존한다. 이는 제품 앱 실행, 운영 중계 적용이나 실제 기기 통신의 증거가 아니다.

이번 제품 iOS 빌드와 세 플랫폼 Helper 빌드는 새로운 `build/` 경로에 두어
이전 산출물을 덮어쓰지 않았다. 실행 중인 호스트와 설치 앱은 교체하지 않았고,
iOS·iPadOS 실제 갱신은 App Store 경로로 남는다.

## 2026-12-16 컨테이너 전환 수정과 빌드 보고서 격리

제품 컨테이너 선택과 준비 상태의 알림 순서를 수정한 뒤 macOS 제품 전체를
iiSDKBuilder로 빌드했다. 같은 소스의 iOS arm64 개발 번들과 Windows x64 제품도
별도 빌드에서 컴파일·링크했다. Windows 구성은 런타임 리소스 배치와 패키징을
하지 않는 컴파일 전용 구성이며 실행 결과가 아니다. macOS의 선택된 계정·복제
회귀는 준비와 정리를 포함해 CTest 10개 항목이 통과했다. 테스트 실행기는 지정한
새 Helper와 FileProvider 라이브러리를 실제로 불러왔다.

iOS 개발 실행 파일에서 제품 `NetworkDriveController::setContainerPath()` 정의가
관찰되고 네이티브 진입점, 임베디드 Qt Core 중복, 주 실행 파일의 SQLite 할당자와
프레임워크 의존성에 대한 정적 검사 네 가지가 통과했다. SQLite 검사는 다른
프레임워크의 구현 전체를 보증하지 않는다. `bindClientReplication()` 정의는 이
iOS 실행 파일에서 관찰되지 않았으며 해당 호출은 제품의 Android 분기에 있다.
Android 제품 빌드와 기기 실행은 이번에 확인하지 않았다.
번들은 미서명이고 개인정보 매니페스트가 발견되지 않았다. 스토어 아카이브·업로드,
기기 설치와 실행은 하지 않았다. 이전 App Store Connect 앱 레코드 및 개인정보
선언 검토도 이 빌드만으로 해결되지 않는다.

macOS Society와 Daemon의 빌드 중 임시 런타임 보고서는 이제 각각 해당
`CMAKE_CURRENT_BINARY_DIR`에 생성하고 성공한 후 정리한다. 이전에는 서로 다른
빌드가 소스 트리의 같은 보고서 경로를 덮어쓰거나 지울 수 있었다. 분리된 경로와
정리 계약을 검사했으며, 앱 번들의 배포·설치 방식은 바꾸지 않았다.
[빌드와 검증 증거](../build/container-readiness-evidence-20261216.json)를 보존한다.


## 2026-12-16 최신 웹서버를 포함한 로컬 증분 후보

iiSDKBuilder로 가칭 0.1.13 macOS 제품 디렉터리를 별도 빌드했다. Society,
Daemon, Uninstaller의 버전·식별자와 직접 업데이트 관련 플래그를 확인했고
세 구성 요소의 임시 서명 무결성 검사가 통과했다. Society와 Daemon에 포함된
iiWebServer, iiSocietyHelper, iiSocietyContainerFileTree의 Mach-O
`__TEXT,__text` 섹션은 이번에 지정한 SDK 라이브러리의 해당 섹션과 일치했다.
이는 라이브러리 전체나 런타임 동작의 동일성을 증명하는 검사는 아니다.
빌더는 별도의 미서명 설치 패키지도 생성했으나 실행하거나 업데이트에 사용하지
않았다. 빌더 보고서의 실행과 배포 항목은 모두 요청되지 않은 상태이다.

보존된 0.1.10 제품 이미지와 로컬 후보 이미지로 증분 파일을 만들고, 보존된
0.1.10 디렉터리 사본에서 별도 임시 경로에 복원했다. 복원 결과를 다시 만든
이미지의 SHA-256은 로컬 후보 이미지와 일치했고 세 구성 요소의 임시 서명도
재검사했다. 목표 이미지는 511,185,214바이트, 증분 파일은 61,868,947바이트이다.
준비 도구가 플랫폼 신뢰를 검증했다고 보고하지 않았으며 임시 복원 폴더는
정리했다. 이 시험은 Society가 실제 설치본에 증분을 적용한 결과가 아니다.
[로컬 후보와 복원 증거](../build/current-webserver-candidate-013-local-only-20261216/evidence.json),
[빌더 보고서](../build/iiSDKBuilder/current-webserver-candidate-013-20261216/report.json)를
보존한다.

이 후보는 임시 서명되었고 Developer ID 서명·공증·게시·설치를 하지 않아
배포할 수 없다. 정식 서명 후에는 목표 이미지와 증분을 새로 만들어 검증해야
한다. 0.1.13의 원격 버전 사용 가능 여부도 확인하지 않았다. 현재 설치된 세 앱의
버전 표시는 0.1.10이지만 실제 설치 디렉터리가 위 보존 기준본과 바이트 단위로
같은지는 잠금 하에 확인하지 않았다. iOS·iPadOS 갱신은 App Store 경로이다.


## 2026-12-16 연결 수명 보강 이후 빌드 범위

위 0.1.13 로컬 증분 후보를 만든 뒤 계정·컨테이너 전환과 LAN·중계의 연결
수명 보호를 추가했다. 따라서 위 후보와 증분은 후속 수정을 포함하지 않으며
그대로 최신 배포 후보로 사용할 수 없다. 후속 macOS Society·Daemon·Uninstaller
격리 빌드와 서명하지 않은 iOS arm64 제품 빌드, Windows 컴파일 전용 제품
교차 빌드가 성공했다. 세 빌더의 실행·배포·패키지 생성은 요청하지 않았다.
macOS Society와 Daemon에 포함된 iiWebServer 코드 섹션은 선택한 최신 모듈과
각각 일치했다. [macOS 코드 대조](../build/transport-selection-webserver-code-evidence-20261216.json),
[macOS 빌더 보고서](../build/iiSDKBuilder/transport-selection-tests-macos-20261216/report.json),
[iOS 빌더 보고서](../build/iiSDKBuilder/transport-selection-product-ios-20261216/report.json),
[Windows 빌더 보고서](../build/iiSDKBuilder/transport-selection-product-windows-20261216/report.json)를
보존한다.

이 빌드는 제품 설치, Society의 직접 증분 적용, Developer ID 공증, App Store
서명·제출 또는 실제 기기 시험을 뜻하지 않는다. 스토어 제출 전 SQLite·TLS·그래픽
라이브러리의 개인정보 선언 근거 검토도 계속 필요하다.


## 2026-12-16 기기 인증 보강 빌드와 iOS 정적 점검

기기 인증 정책 순서를 보강한 뒤 Society와 iiWebServer의 macOS 빌드 및
iOS·Windows 교차 빌드가 성공했다. macOS와 iOS의 제품 산출물은 개발용
0.1.8이며 기존 0.1.13 증분 후보를 갱신하거나 설치하지 않았다. Windows 제품은
컴파일 전용 구성이다. 세 제품 빌더의 실행·배포·패키지 생성은 요청하지
않았다. macOS 앱·데몬의 웹서버 코드 대조와 iOS 실행 파일의 선택된 정적
라이브러리 링크 명령·인증 메서드 심볼을 각각 확인했다. Windows의 빌드 계획은
선택한 새 가져오기 라이브러리를 참조하지만 DLL 패키징이나 로딩은 검증하지
않았다. [macOS 대조](../build/binding-policy-product-webserver-code-evidence-20261216.json),
[iOS 링크 근거](../build/ios-binding-policy-link-evidence-20261216.json),
[Windows 링크 계획](../build/windows-binding-policy-link-evidence-20261216.json)을
보존한다.

서명하지 않은 iOS 개발 번들의 24개 앱·확장·프레임워크 번들에는
`PrivacyInfo.xcprivacy`가 없었다. 그중 11개 실행 파일에서 파일 메타데이터,
디스크 공간, 부팅 시각 또는 사용자 기본 설정 관련 검토 대상 가져오기 심볼이
보였다. 이는 해당 API의 실제 호출, 사용 목적, 적합한 신고 사유, 간접 호출의
부재 또는 App Store 심사 결과를 입증하지 않는다. `mach_continuous_time`은
검토 시점의 Apple 명시 목록에 없으므로 별도로 기록했으며 신고 의무가 없다고
판단하지 않았다. [번들별 정적 점검](../build/ios-binding-policy-privacy-static-20261216.json)과
분류를 바로잡기 전의 [최초 점검](../build/ios-binding-policy-privacy-static-initial-20261216.json)을
함께 보존한다.

[Apple의 사용 사유 API 지침](https://developer.apple.com/documentation/bundleresources/describing-use-of-required-reason-api)은
실제 사용을 반영하는 선언을 요구한다. [Apple DTS의 SQLite 사례 설명](https://developer.apple.com/forums/thread/861564)은
파일시스템 판별·잠금 선택 용도에 맞는 기존 디스크 공간 사유가 없다고 설명한다.
따라서 다른 용도의 사유를 임의로 선언하지 않았다. 현재 iPhoneOS SDK의 SQLite
링크 스텁에는 Qt 드라이버가 참조하는 `sqlite3_column_table_name16` 심볼이
있다. 이는 실제 iOS 기기의 SQLite 버전·메타데이터 동작이나 SQLite 구현을
안전하게 교체할 수 있음을 입증하지 않는다. Qt 드라이버 자체의 번들 SQLite와
각 프레임워크의 링크·잠금도 함께 해결해야 한다. [정적 심볼 대조](../build/ios-system-sqlite-symbol-feasibility-20261216.json)를
보존한다. 실제 스토어 아카이브·개인정보 선언·서명·제출과 기기 갱신은
미완료이다.


## 2026-12-16 최신 iOS 개발 번들의 SQLite·TLS 정적 출처

컨테이너 전환 수정 뒤 만든 서명되지 않은 iOS 0.1.8 개발 번들을 다시 읽어
주 실행 파일과 iiFileProvider Native·Catalog·Objects,
iiSocietyContainer FileTree 네 프레임워크의 함수별 기계어를 대조했다. 다섯
바이너리 모두 `unixOpen`의 `fstatfs`, `autolockIoFinderImpl`과
`proxyTransformUnixFile`의 `statfs` 호출 지점이 보였다. 저장소의 SQLite
3.49.1 소스에서는 이 함수들이 파일시스템 유형·마운트 상태와 잠금 방식을
다룬다. 네 프레임워크의 코드 섹션은 각각 현재 빌드가 선택한 SDK 스테이징의
코드 섹션과 일치했다. 함수 이름과 호출 지점의 정적 대조는 실제 호출 여부나
모든 데이터 이용 목적을 입증하지 않는다.

앱의 CMake 캐시에는 iPhoneOS의 시스템 SQLite 경로가 있지만 실제 앱 링크
명령에는 iiFileProvider의 정적 SQLite 아카이브와 Qt 정적 SQLite 드라이버도
기록되어 있다. 따라서 캐시 경로만으로 시스템 SQLite만 사용한다고 판단할 수
없다. 최초 호출 지점 증거에 함께 기록한 아카이브는 오래된 foundation
스테이징의 것이었다. 그 증거의 바이너리 분해 대상은 실제 개발 번들이었으며,
[정정된 출처 대조](../build/ios-current-sqlite-privacy-provenance-corrected-20261216.json)는
현재 빌드가 지정한 다른 아카이브와 두 해시를 구분한다.

같은 개발 번들의 링크 입력에는 OpenSSL `libssl.a`와 `libcrypto.a`가 있고
주 실행 파일에는 OpenSSL 함수 정의와 3.6.5 버전 문자열이 있다. 번들 안에서
`PrivacyInfo.xcprivacy`는 발견되지 않았다. [정적 링크 증거](../build/ios-current-openssl-link-static-20261216.json)를
보존한다. OpenSSL은 [Apple의 서드파티 SDK 목록](https://developer.apple.com/support/third-party-SDK-requirements/)에
있으므로 이번 갱신의 도입 여부와 패키징·서명 조건을 따로 확인해야 한다.
[Apple의 사용 사유 API 지침](https://developer.apple.com/documentation/bundleresources/describing-use-of-required-reason-api)은
해당 API를 실제 사용하는 각 실행 파일·동적 라이브러리 번들의 선언을 요구한다.
이 개발 빌드의 정적 발견은 각 호출의 허용 사유나 App Store Connect의 검증
결과가 아니므로, 맞지 않는 사유를 임의로 선언하지 않았다. 새 스토어 아카이브,
업로드, 기기 설치와 실행도 하지 않았다.


같은 개발 번들의 `iiGUI.framework`를 함수 경계별로 분해하면
`mach_absolute_time`으로 향하는 직접 호출 네 곳이 `mvkGetTimestamp`,
`mvkGetRuntimeNanoseconds`, `mvkGetElapsedNanoseconds`,
`mvkGetElapsedMilliseconds`에 있다. 선택한 iiGUI SDK의 코드 섹션은 앱에
포함된 것과 같고, 그 SDK가 지정한 MoltenVK 정적 라이브러리에도 같은 이름의
함수 정의가 있다. [MoltenVK 1.4.2 원문](https://github.com/KhronosGroup/MoltenVK/blob/v1.4.2/Common/MVKOSExtensions.mm)은
이 함수들의 시간값과 경과 시간 계산을 설명한다. [정적 대조](../build/ios-current-iigui-boottime-static-20261216.json)는
해당 원문이 로컬 아카이브의 정확한 빌드 출처라는 뜻이 아니며, 실제 호출·
전송 데이터나 개인정보 사용 사유의 적합성을 증명하지 않는다.


## 2026-12-16 기기 인증 수정의 격리 증분 대조

기기 인증 정책과 연결 수명 후속 수정을 포함한 macOS 가칭 0.1.13 제품을
iiSDKBuilder로 별도 빌드했다. Society, Daemon, Uninstaller의 식별자·버전과
업데이트 표식, 임시 서명 무결성을 확인했다. Society와 Daemon에 포함된
iiWebServer, iiSocietyHelper, iiSocietyContainerFileTree의 코드 섹션은
선택한 SDK의 코드 섹션과 일치했다. 이는 전체 파일의 바이트 동일성이나 실제
프로세스 동작을 증명하지 않는다.

제품에 포함된 iiSharedCanvasCore는 두 앱 모두 선택한 SDK의 코드 섹션 및
Mach-O UUID와 일치했다. Helper가 참조하는 로더 경로와 저장 시험 시작 시
문제가 된 한 심볼의 정의도 정적으로 확인했다. 모든 의존성의 실행 중 로딩이나
운영체제 신뢰를 검사한 것은 아니다. [의존성 대조](../build/binding-policy-candidate-013-local-only-20261216/dependency-audit.json)를 보존한다.

보존된 0.1.10 제품 기준본에서 새 후보로 가는 증분을 만들고 임시 경로에
복원한 뒤 다시 만든 이미지의 SHA-256이 목표 이미지와 일치했다. 목표 이미지는
511,202,587바이트이고 증분은 61,886,320바이트이다.
기준본·증분·목표의 해시를 각각 다르게 제시한 세 경우에는 준비가 거부되고
복원 제품이 생성되지 않았다. 시험용 임시 디렉터리는 정리했다.
[복원 증거](../build/binding-policy-candidate-013-local-only-20261216/evidence.json),
[해시 불일치 거부](../build/binding-policy-candidate-013-local-only-20261216/rejection-audit.json),
[빌더 보고서](../build/iiSDKBuilder/binding-policy-candidate-013-20261216/report.json)를 보존한다.

이 결과는 보존된 로컬 기준본에 대한 검증이며 현재 설치 디렉터리와의 정확한
일치나 Society의 실제 업데이트 적용을 입증하지 않는다. 후보는 임시 서명이므로
게시할 수 없고 정식 서명·공증 후 이미지와 증분을 다시 만들어야 한다. 버전
0.1.13의 원격 사용 가능 여부도 미확인이다. 빌더가 만든 미서명 설치 패키지는
업데이트에 사용하지 않았으며 실행·설치·배포는 요청하지 않았다. iOS·iPadOS
스토어 앱은 App Store가 갱신한다.


## 2026-12-16 설치 기준과 백그라운드 진입점 대조

22:54 KST에 현재 사용자의 Society 제품 디렉터리를 읽기 전용으로 이미지화했다.
Society·Daemon·Uninstaller의 버전과 빌드 번호는 모두 0.1.10이고 세 번들의
서명 무결성 검사는 통과했다. 생성한 이미지의 크기와 SHA-256은 보존된 0.1.10
기준 이미지와 일치했으며 임시 이미지는 정리했다. 이 관찰은 업데이트 잠금을
보유하지 않은 시점의 결과이다. 나중에 실제 증분을 적용할 때는 설치 기준과
서명 신뢰를 다시 검증해야 한다. [설치 기준 관찰](../build/binding-policy-installed-baseline-readonly-20261216.json)을 보존한다.

가칭 0.1.13 로컬 후보의 LaunchAgent plist는 현재 소스와 일치하며 내장
SocietyDaemon에 `--sync`를 전달하고 로그인 시 실행과 재시작을 요청한다.
내장 데몬과 독립 Daemon의 코드 섹션·Mach-O UUID가 같고 주 앱과 내장
데몬의 App Group entitlement도 일치한다. 내장 데몬이 가리키는 Helper·
웹서버·FileTree의 코드 섹션은 후보에서 선택한 SDK와 일치했다.
이는 정적 임시 서명 검사이며 서비스 등록, 실제 재로그인, 공증 또는
동기화 성공의 증거가 아니다. [진입점 정적 대조](../build/binding-policy-candidate-013-local-only-20261216/launch-agent-static-evidence-v2.json)를
보존한다.


## 2026-12-16 Windows 시작 조각 수정 후 빌드

가칭 0.1.13 macOS 로컬 후보를 만든 뒤 Windows 스토어 시작 작업 조각과
그 CTest 등록을 수정했다. 이전 후보는 이 수정 이전의 산출물이며 Windows
패키지를 포함하지 않는다. 수정 후 iiSDKBuilder의 macOS 개발용 0.1.8 제품
빌드와 Windows x64 교차 빌드는 성공했다. 두 빌더의 실행·패키징·배포는
요청하지 않았고, macOS 세 개발 번들의 서명 무결성과 앱·데몬에 포함된
웹서버의 선택된 코드 섹션을 확인했다. Windows 데몬의 두 빌드 이름은 같은
PE 파일이다. [빌드와 시험 증거](../build/windows-startup-contract-evidence-20261216.json)를 보존한다.

이는 새로운 정식 배포본, Windows MSIX, 실제 기기 실행 또는 Society의
직접 증분 적용 결과가 아니다. Windows 시작 옵션의 버전 조건과 미검증 범위는
[Windows 검증](WindowsValidation.md)을 따른다.

## 2026-12-17 SQLite 공유 런타임과 iOS 빌드

iiFileProvider의 내장 SQLite를 공식 3.49.1에서 3.55.0으로 갱신했다. 상류는
3.49.1을 포함한 이전 버전에서 여러 연결이 드문 타이밍에 동시 기록과
체크포인트를 수행하면 WAL 재설정으로 손상될 수 있다고 설명하며, 3.51.3
이후에 수정되었다고 밝힌다. 이는 기존 기기에서 손상이 발생했다는 뜻이 아니다.
[SQLite 상류 설명](https://www.sqlite.org/wal.html#the_wal_reset_bug)과
[3.55.0 배포 해시](https://www.sqlite.org/releaselog/3_55_0.html)를 확인한다.

Apple 공유 구성의 파일 제공 모듈은 SQLite를 하나의 공통 동적 런타임으로
내보낸다. 시스템 SQLite를 별도로 연결하던 iiJob과 iiProjectManagerSqlite도
제품용 빌드에서 `SQLite3_INCLUDE_DIR`과 `SQLite3_LIBRARY`를 통해 같은 프레임워크를
선택했다. 프로젝트 인덱스는 호출자의 SQLite 연결을 받으므로 양쪽이 같은
구현에 연결되어야 한다. 향후 iOS 빌드도 이 의존성을 명시적으로 맞춰야 하며,
앱의 Qt 정적 SQL 드라이버가 자체 SQLite를 가져오지 않도록 공통 프레임워크를
링크 순서상 먼저 제공한다.

첫 제품 빌드는 앱과 프레임워크의 SQLite 두 개가 감지되어 실패했고, 두 번째는
iiJob과 프로젝트 인덱스의 다른 SQLite 참조가 감지되어 실패했다. 두 실패와
한 차례 경로 구성 오류를 보존한 뒤 의존성을 바로잡아 후속 빌드가 성공했다.
최종 iOS 0.1.8 개발 번들의 25개 Mach-O 이미지에서 이전 3.49.1 식별자는
보이지 않았고 새 식별자는 SQLite 프레임워크 한 곳에서 보였다. 앱 본체와
내장 프레임워크의 보이는 할당자 정의도 한 곳이며 SQLite 가져오기 심볼은
모두 그 프레임워크를 가리켰다. Qt 드라이버보다 공통 프레임워크가 먼저
링크되었다. 검사는 정적 본체가 외부 SQLite를 함께 참조하는 경우도 거부한다.
최종 증분 빌드는 재링크 없이 강화한 검사를 다시 수행했으며, 25개 이미지의
해시가 같은 것을 확인해 앞선 링크 순서 근거와 연결했다. 이 정적 확인은 앱
확장의 런타임, 모든 가능한 SQLite 구현 또는 실기기 동작을 증명하지 않는다. [번들 대조](../build/sqlite-wal-shared-product-ios-static-20261217.json)와
[통합 근거](../build/sqlite-wal-shared-consistency-evidence-20261217.json)를 보존한다.

macOS 파일 제공 모듈의 공통 런타임 회귀 75건과 별도의 설치 경로 이동
소비자 검사가 통과했고, iiJob 2건과 호출자 소유 SQLite 연결을 사용하는
iiProjectManager 검사 2건도 통과했다. 기존 전체 Workspace 소스 경계 검사는
앞선 실행에서 600초 시간 초과였으며 이번 최종 구성에서 재실행하지 않았다.
최종 iOS 번들은 개인정보 선언과 프로비저닝이 없고 서명 검사도 통과하지 않은
개발 산출물이다. 앱 실행, 기기 갱신, App Store 아카이브·심사·게시, 운영
서비스 반영은 수행하지 않았다. Android·WebAssembly·정적 빌드와 시스템 SQLite의
선택 및 기기별 버전은 별도 검증이 필요하다. 기존 macOS 증분 후보와 과거
실기기 시험은 이 후속 SQLite 수정을 포함하지 않는다.

이번에 변경한 네 Markdown과 JSON의 해시·왕복 대조 및 해당 JSON과 색인
6개의 스키마 검사는 통과했다. 두 프로젝트 전체 문서 검증에는 기존 색인
누락, 오래된 생성기 투영과 Society README의 기존 한국어 이력 등으로 58건의
문제가 남아 있다. 변경하지 않은 문서와 색인 항목을 일괄 갱신하지 않았으며
이는 제품 빌드나 SQLite 회귀 결과와 별개이다. [전체 문서 검증 결과](../build/sqlite-wal-shared-doc-verify-20261217/verify-report.json)를 보존한다.

## 2026-12-17 iOS 동기화 빌드 입력 재구성

`tools/prepare_ios_sync_manifest.py`는 이미 준비된 iOS 대상 SDK를 선택해
iiSDKBuilder의 **서명·패키징·실행·배포를 하지 않는** 애플리케이션 manifest를
만든다. 원본은 Society 소스와 단일 iOS 키트를 지정한 기존 애플리케이션
manifest이다. `iiFileProvider`, `iiJob`, `iiProjectManager`, `iiSocietyContainer`는
그 manifest의 SDK 재빌드 목록에 넣지 않고 각각 별도로 빌드한 prefix를 지정한다.
이 도구는 네 SDK나 그 외의 의존성을 처음부터 빌드하지 않는다.

각 prefix는 선택한 iOS 기기 또는 시뮬레이터 아키텍처용이어야 한다. 파일 제공
모듈은 SQLite 프레임워크를 포함한 공유 구성으로 준비하고, `iiJob`과
`iiProjectManager`는 그 프레임워크의 헤더와 바이너리를 각각
`SQLite3_INCLUDE_DIR`, `SQLite3_LIBRARY`로 선택해 iiSDKBuilder 라이브러리
모드에서 빌드한다. 컨테이너도 해당 파일 제공 모듈과 호환되는 SDK들로
준비한다. 기존 manifest의 나머지 Qt, iiSDK와 서드파티 cache 경로는 사용자가
선택한 iOS용 입력이며, 다른 기기에서 재사용하기 전에 확인해야 한다.

다음 환경 변수는 사용자가 준비한 원본 manifest와 네 SDK prefix의 **절대 경로**를
가리킨다. 새 출력 파일은 `resources/` 아래에 생성하며 기존 파일을 덮어쓰지
않는다. 빌드 디렉터리는 Society의 `build/` 아래여야 한다.

```sh
python3 -B tools/prepare_ios_sync_manifest.py \
  --base "$SOCIETY_IOS_BASE_MANIFEST" \
  --provider "$SOCIETY_IOS_PROVIDER_PREFIX" \
  --job "$SOCIETY_IOS_JOB_PREFIX" \
  --project-manager "$SOCIETY_IOS_PROJECT_MANAGER_PREFIX" \
  --container "$SOCIETY_IOS_CONTAINER_PREFIX" \
  --build-root build/iiSDKBuilder/ios-shared-sqlite \
  --output resources/iiSDKBuilder/ios-shared-sqlite.json
../../SDK/iiSDKBuilder/build/iisdk-builder plan \
  --manifest resources/iiSDKBuilder/ios-shared-sqlite.json --platform ios
../../SDK/iiSDKBuilder/build/iisdk-builder build \
  --manifest resources/iiSDKBuilder/ios-shared-sqlite.json --platform ios
```

사전 검사는 선택된 헤더의 SQLite 버전이 3.51.3 이상인지, 헤더의 source ID가
프레임워크 안에 보이는지, 두 소비 프레임워크의 보이는 SQLite 가져오기가
선택한 프레임워크를 가리키는지 검사한다. 다른 수정된 구버전을 안전하지
않다고 판정하는 검사는 아니며 이 빌드 입력에서는 허용하지 않는다. 심벌이
제거되어 확인할 수 없거나 서로 다른 런타임이 보이면 중단한다. 이 검사는
아키텍처·모든 ABI·다른 이미지의 연결을 증명하지 않는다. 완성된 앱 본체와
내장 프레임워크는 빌드 후 별도 SQLite 검사와 프레임워크 의존성 검사를
통과해야 한다. `tools/build_ios.py`의 기존 LVRS 기반 직접 빌드는 중단되며,
`--check`는 과거 입력의 사전 확인만 제공한다.

실제 준비된 네 prefix와 기존 iOS 입력을 선택해 만든 새 iiSDKBuilder 제품
빌드는 성공했다. 이 빌드는 네 SDK 자체를 다시 만들지는 않았고, Core와 두
프레젠테이션 브리지를 새로 빌드한 뒤 Society를 빌드했다. 앱 본체와 내장
프레임워크 23개 이미지 중 SQLite 3.55 source ID는 공통 프레임워크 한 곳에서
보였고 3.49.1 버전 문자열은 보이지 않았다. 두 확장 실행 파일에서는 SQLite
심벌이 보이지 않았다. 이는 시스템 프레임워크의 간접 로드나 실기기 실행을
검증했다는 뜻이 아니다. [빌더 보고서](../build/iiSDKBuilder/shared-sqlite-repro-20261217/report.json),
[정적 대조](../build/ios-sync-manifest-product-static-20261217.json),
[프레임워크 검사](../build/ios-sync-manifest-framework-closure-20261217.log)를 보존한다.

macOS 제품의 iiSDKBuilder 빌드와 별도의 전체 대상 빌드가 성공했다. 기존
`build/`가 이전 Helper 버전을 선택해 첫 전체 빌드는 구성에 실패했고, 최신
Helper를 명시한 첫 재시도는 빌더가 상속 헤더 경로를 제거해 `sodium.h`를
찾지 못했다. 설치된 같은 라이브러리의 헤더 경로를 빌드 환경에 명시한 뒤
성공했다. iOS 빌드 계약·스토어 아카이브 속성·프레임워크 관련 자동 검사는
준비·정리를 포함해 6건이 통과했으며, 그중 빌드 계약은 15개 사례를 포함한다.
[전체 빌드 로그](../build/ios-sync-manifest-full-build-retry-20261217.log)와
[시험 로그](../build/ios-sync-manifest-final-tests-20261217.log)를 보존한다.

수정한 README와 이 문서는 각각 JSON의 원문 해시·내용·참조를 현재 문서
스키마로 대조했다. 현재 스키마는 `codex-document-projection` 생성자를
허용하지만 기존 네이티브 문서 검증기의 내장 계약은 `workspace-docs`만
허용하므로 README 투영과 색인에서 이를 거부한다. 원래 생성자를 다른 값으로
표기하지 않았으며, 이 차이는 문서 검증기의 별도 정합성 문제로 남긴다.

이 iOS 번들은 개인정보 선언, 프로비저닝과 유효한 서명이 없는 개발 산출물이다.
App Store 아카이브·심사·게시 또는 실기기 갱신은 수행하지 않았다. 현재 설치된
호스트와 이전 실기기 시험도 이 후속 변경의 실행 검증으로 취급하지 않는다.

## 2026-12-17 다운로드 응답과 플랫폼별 SQLite

원격 다운로드 응답의 `data`와 `eof` 형식, 조각의 크기를 검증하는 Helper를
선택해 macOS와 iOS 제품을 다시 빌드했다. macOS는 실행 검사를 끄고 빌드
디렉터리에 Society, Daemon, Uninstaller 번들을 조립했다. Society와 Daemon에
포함된 Helper의 `__TEXT,__text` 바이트는 선택한 Helper 빌드와 일치한다.
iOS는 서명·패키징 없이 기기용으로 빌드했다. 앱 본체와 포함 프레임워크
23개 이미지에서 보이는 SQLite 할당자 구현은 하나이며, 원본 식별자는 공통
SQLite 프레임워크 한 곳에서 보였다. 이 정적 대조는 숨겨진 구현, 확장의
런타임이나 실기기 동작을 증명하지 않는다.
[macOS 빌드](../build/iiSDKBuilder/download-integrity-product-macos-20261217/report.json),
[Helper 코드 대조](../build/download-integrity-product-macos-helper-code-20261217.json),
[iOS 빌드](../build/iiSDKBuilder/download-integrity-product-ios-20261217/report.json),
[iOS SQLite 대조](../build/download-integrity-product-ios-sqlite-strings-20261217.json)와
[할당자 검사](../build/download-integrity-product-ios-sqlite-static-20261217.log)를 보존한다.

Windows에서는 같은 다운로드 수정과 공유 SQLite를 선택한 제품 교차 빌드가
성공했다. 생성된 Society와 Daemon 실행 파일은 선택한 Helper DLL 및 SQLite
DLL을 가져오며, Uninstaller에서는 해당 이름의 가져오기가 보이지 않았다.
이는 실행 파일의 정적 관찰이며 전체 패키지 의존성이나 Windows 기기의 실행을
증명하지 않는다. [Windows 빌드](../build/iiSDKBuilder/download-integrity-product-windows-20261217/report.json)와
[실행 파일 대조](../build/download-integrity-product-windows-static-20261217.json)를 보존한다.

동기화 저널은 Qt `QSQLITE` 드라이버로 WAL 데이터베이스를 연다. 선택된 기존
Qt 6.8.3의 macOS·Windows 드라이버에는 SQLite 3.49.1 식별자가 보이며,
이번에 조립한 macOS 세 번들에도 해당 드라이버가 들어갔다. 이 버전은 상류
[WAL 재설정 결함](https://www.sqlite.org/wal.html#the_wal_reset_bug)의 수정
이전이지만, 이 관찰이 실제 사용자 데이터 손상을 뜻하지는 않는다.
[기존 드라이버 대조](../build/qt-sqlite-driver-static-comparison-20261217.json)와
[macOS 번들 대조](../build/download-integrity-product-macos-qsqlite-20261217.json)를 보존한다.

별도로 빌드한 macOS·Windows Qt 드라이버는 정적으로 공통 SQLite 3.55
라이브러리를 참조한다. 그러나 두 드라이버는 제품 번들에 연결하지 않았고,
기존 Qt 내장 SQLite의 FTS3·FTS4·RTree 등 일부 빌드 기능과 새 공통 SQLite의
기능 구성이 다르다. macOS 제품의 기존 다른 SDK들도 같은 공통 SQLite를
선택하도록 다시 구성해야 한다. 따라서 이 별도 산출물은 호환성이나 전체
프로세스의 단일 런타임을 확인한 배포 후보가 아니다. Windows의 PE 검사 역시
지정한 이미지와 보이는 가져오기만 다룬다.
[macOS 연결](../build/qt-sqlite-shared-macos-linkage-20261217.json)과
[Windows 연결](../../../SDK/iiFileProvider/build/windows-shared-sqlite-all-consumers-final-20261217.json)을 보존한다.

이번 제품들은 실제로 실행·설치하지 않았고 운영 호스트나 중계도 바꾸지 않았다.
iOS 스토어 갱신과 최신 변경을 포함한 기기간 실전 검증은 완료되지 않았다.


---
수정: Codex (GPT-6) · 2026-12-16 15:18 KST · 발견 수명 수정 후 최종 플랫폼별 제품 빌드와 한계 기록
수정: Codex (GPT-6) · 2026-12-16 15:51 KST · 동기화 재시작 경계의 제품 빌드와 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-16 16:50 KST · 독립 Client 수명 수정 후 제품 링크와 회귀 범위 기록
수정: Codex (GPT-6) · 2026-12-16 18:12 KST · 컨테이너 전환 최종 빌드와 임시 보고서 격리 기록
수정: Codex (GPT-6) · 2026-12-16 19:19 KST · 최신 웹서버 후보와 로컬 증분 복원 결과 기록
수정: Codex (GPT-6) · 2026-12-16 19:32 KST · 최신 iOS 개발 번들의 SQLite 호출 위치와 OpenSSL 링크 출처 기록
수정: Codex (GPT-6) · 2026-12-16 19:36 KST · iOS 그래픽 라이브러리 시간 API 호출 위치 기록

수정: Codex (GPT-6) · 2026-12-16 21:26 KST · 연결 수명 후속 빌드와 기존 증분 후보의 범위 구분

수정: Codex (GPT-6) · 2026-12-16 22:14 KST · 기기 인증 후속 빌드와 iOS 개인정보 정적 점검 기록

수정: Codex (GPT-6) · 2026-12-16 22:44 KST · 기기 인증 반영 제품의 로컬 증분 복원과 검증 한계 기록

수정: Codex (GPT-6) · 2026-12-16 22:58 KST · 설치 기준의 읽기 전용 대조와 후보 호스트 진입점 기록

수정: Codex (GPT-6) · 2026-12-16 23:29 KST · Windows 시작 조각 수정 뒤 플랫폼 빌드 범위 기록

수정: Codex (GPT-6) · 2026-12-17 00:57 KST · SQLite 공유 런타임과 플랫폼별 검증 범위를 기록한다.

수정: Codex (GPT-6) · 2026-12-17 00:59 KST · 전체 문서 검증의 기존 불일치 범위를 기록한다.

수정: Codex (GPT-6) · 2026-12-17 01:07 KST · 정적 구성 검사와 최종 증분 검증 범위 보강

수정: Codex (GPT-6) · 2026-12-17 01:52 KST · iOS 공유 SQLite 빌드 입력의 재구성 및 검증 결과 기록

수정: Codex (GPT-6) · 2026-12-17 01:55 KST · 현재 문서 스키마와 기존 네이티브 검증기의 차이 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T15:18:35+09:00 | 최종 Helper 연결, 정적·회귀 검사 및 배포·실기기 미검증 범위 기록.
- 변경: Codex | 2026-12-16T15:51:46+09:00 | 동기화 재시작 경계의 세 플랫폼 개발 빌드와 검증·배포 한계 기록.
- 변경: Codex | 2026-12-16T16:50:51+09:00 | iOS 정적 링크와 macOS 합성 계정 회귀의 실제 Helper 선택 및 배포 한계 기록.
- 변경: Codex | 2026-12-16T18:12:03+09:00 | 최종 플랫폼 빌드와 컨테이너 전환 회귀, 빌드별 임시 보고서 경로를 기록한다.
- 변경: Codex | 2026-12-16T19:19:52+09:00 | 임시 서명 제품 후보, 기준 사본의 증분 복원 및 정식 배포 미완료 범위를 기록한다.
- 변경: Codex | 2026-12-16T19:32:56+09:00 | 개발 번들의 프레임워크별 정적 호출과 의존성 경로 정정, 스토어 검증 한계를 기록한다.
- 변경: Codex | 2026-12-16T19:36:11+09:00 | iiGUI와 선택된 MoltenVK의 정적 시간 API 호출 위치 및 출처 한계를 기록한다.
- 변경: Codex | 2026-12-16T21:26:37+09:00 | 연결 수명 후속 빌드와 기존 증분 후보의 범위 구분.
- 변경: Codex | 2026-12-16T22:14:16+09:00 | 기기 인증 후속 빌드와 iOS 개인정보 정적 점검 기록.
- 변경: Codex | 2026-12-16T22:44:39+09:00 | 기기 인증 반영 제품의 로컬 증분 복원과 검증 한계 기록.
- 변경: Codex | 2026-12-16T22:58:42+09:00 | 설치 기준의 읽기 전용 대조와 후보 호스트 진입점 기록.
- 변경: Codex | 2026-12-16T23:29:20+09:00 | Windows 시작 조각 수정 뒤 플랫폼 빌드 범위 기록.
- 변경: Codex | 2026-12-17T00:57:28+09:00 | SQLite 버전, 공유 연결, iOS 정적 빌드와 미배포 상태를 기록한다.
- 변경: Codex | 2026-12-17T00:59:34+09:00 | 변경 문서 검증과 기존 전체 문서 불일치를 구분한다.
- 변경: Codex | 2026-12-17T01:07:49+09:00 | 정적·공유 SQLite 검사와 동일 바이너리 증거를 기록한다.
- 변경: Codex | 2026-12-17T01:52:35+09:00 | iOS 빌드 입력 생성, 정적 검사, 빌드·시험과 미배포 범위를 기록한다.
- 변경: Codex | 2026-12-17T01:55:43+09:00 | 문서 스키마와 네이티브 검증기 사이의 생성자 허용 차이를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-17 02:54 KST · 다운로드 수정의 제품 빌드, SQLite 드라이버 차이와 미배포 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T02:54:16+09:00 | 다운로드 수정의 제품 빌드, SQLite 드라이버 차이와 미배포 범위를 기록한다.

## 2026-12-17 공유 SQLite 드라이버의 기능과 제품 연결

`iiFileProvider`의 번들 SQLite에는 `IIFILEPROVIDER_SQLITE_QT_FEATURES=ON`을
명시적으로 선택할 수 있다. 이 구성은 Qt SQLite 드라이버가 사용하는 FTS3·FTS4·
FTS5, RTree, Geopoly, 수학 함수와 열 메타데이터 기능을 포함한다. SQLite의 JSON
함수도 메모리 데이터베이스 질의로 확인했다. 동적 확장 로딩은 계속 비활성화되어
있으므로 기존 Qt 빌드의 모든 기능이 동일하다는 뜻은 아니다. 이동한 설치본의 소비자와
실제 선택 드라이버의 질의 검사는 [Provider 시험](../../../SDK/iiFileProvider/build/qt-features-macos-ctest-20261217.log)과
[Qt 드라이버 시험](../build/qt-sqlite-driver-test-ctest-20261217.log)에 남긴다.

macOS의 일반 제품 번들 빌드는 `SOCIETY_MAC_SQLITE_PLUGIN`과
`SOCIETY_MAC_SQLITE_HEADER` 및 Qt 질의 기능을 켠 공유 SQLite 패키지를 요구한다.
빌드는 선택한 드라이버·헤더·런타임의 원본 식별자, 수정된 SQLite 버전, 보이는
컴파일 기능 표식과 드라이버의 라이브러리 참조를 확인한다. 번들을 서명하기 전에는
포함된 Mach-O의 아키텍처별로 보이는 SQLite 정의와 가져오기가 같은 런타임을
가리키는지 확인하고, 복사된 드라이버와 런타임의 UUID를 선택한 입력과 비교한다.
이는 숨겨진 이름의 구현, 나중에 동적으로 로드되는 라이브러리 또는 실행 시 ABI와
동작을 증명하지 않는 정적 검사이다. 명시적인 컴파일 전용 구성은 이 번들 조건과
구분한다. 정책의 거부 조건은 [자동 검사](../build/qt-features-macos-policy-tests-20261217.log)에 남긴다.

선택한 의존성으로 Society·Daemon·Uninstaller의 macOS arm64 빌드가 성공했다.
세 번들의 독립 정적 검사는 각각 119·65·35개 이미지에서 선택된 드라이버와 공유
SQLite의 UUID 및 가시 심볼 연결을 확인했다. 번들은 임시 서명을 검증했으며 실행·설치·
운영 배포는 요청하지 않았다. 최초 제품 구성은 이전 사진 라이브러리의 파일 제공 헤더
불일치를 거부했고, 새 의존성으로 구성한 재시도가 성공했다.
[제품 빌드](../build/iiSDKBuilder/qt-features-product-macos-retry-20261217/report.json),
[본체 검사](../build/qt-features-Society-bundle-static-20261217.log),
[데몬 검사](../build/qt-features-daemon-bundle-static-20261217.log),
[제거 도구 검사](../build/qt-features-Uninstaller-bundle-static-20261217.log)를 보존한다.

이 macOS 후보의 SharedCanvas는 기존 제품 입력 0.35.39 대신 별도 보관된 0.35.43
소스를 사용한다. 보관본의 추적 파일 531개는 기록된 과거 커밋과 일치하지만, 이전
라이브러리에서 보이던 FileProvider 심볼 30개가 새 Core의 내보내기에는 나타나지
않는다. 사진 라이브러리도 이전 정적 아카이브 대신 새 공유 라이브러리를 사용한다.
각각의 [소스 대조](../../../SDK/iiSharedCanvas/build/qt-features-canvas-source-provenance-20261217.json),
[심볼 비교](../build/qt-features-canvas-export-comparison-20261217.json),
[사진 심볼 비교](../build/qt-features-photo-export-comparison-20261217.json)는
제품 기능이나 ABI의 동등성을 보증하지 않는다. 별도 보관한 LocalDiffusion 패키지의
FileProvider 가시 심볼 15개도 새 라이브러리와 정적으로 대조했으며 모델 추론은
실행하지 않았다. [대조 기록](../../../SDK/iiLocalDiffusion/build/qt-features-provider-abi-static-20261217.json)을 보존한다.

iOS 빌드 입력 생성기는 패키지의 Qt 기능 선택 표식뿐 아니라 실제 프레임워크에
보이는 기능 표식, 헤더의 원본 식별자와 선택한 Job·ProjectManager의 SQLite 참조를
검사한다. 표식만 있고 기능이 빠진 합성 입력은 거부한다. 새 공유 런타임을 선택한
iOS arm64 제품의 미서명 빌드가 성공했으며, 본체와 프레임워크 23개 이미지에서
보이는 SQLite 구현과 선택한 프레임워크 UUID 및 기능 표식을 정적으로 대조했다.
별도 앱 확장이나 가려진 구현, 실기기 실행은 이 검사 범위가 아니다.
[입력 검사](../build/qt-features-ios-manifest-tests-20261217.log),
[제품 빌드](../build/iiSDKBuilder/qt-features-product-ios-20261217/report.json),
[번들 연결](../build/qt-features-ios-bundle-sqlite-static-20261217.log),
[원본 식별자](../build/qt-features-ios-bundle-source-ids-20261217.json)를 보존한다.

Windows에서는 같은 SQLite 기능을 켠 공급자와 별도 Qt 드라이버를 교차 빌드하고
선택한 소비자들의 가시 PE 가져오기를 확인했다. 이 드라이버를 제품 패키지의
`sqldrivers` 경로에 통합하거나 Windows에서 실행한 것은 아니다.
[Windows 정적 연결](../build/qt-features-driver-windows-bindings-20261217.json)을
보존한다. 일회성 빌드 입력은 검증 후 제거하고 [해시 목록](../build/qt-features-manifest-inventory-20261217.json)을 남겼다.

---
수정: Codex (GPT-6) · 2026-12-17 04:18 KST · 공유 SQLite 기능, 세 플랫폼의 빌드와 정적 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T04:18:00+09:00 | 선택한 Qt SQLite 기능과 제품별 빌드·정적 검사 및 미배포 한계를 기록한다.

## 2026-12-17 Windows 플러그인과 런타임 선택

iiSDKBuilder는 Windows 패키징에서 `IISDKBUILDER_WINDOWS_PLUGINS`의
`분류|절대 DLL 경로` 목록을 `bin/<분류>/`에 배치하고 그 DLL의 의존성을 검사한다.
`IISDKBUILDER_WINDOWS_RUNTIME_DLLS`에는 같은 이름의 다른 후보와 구분하여
포함할 런타임 DLL의 절대 경로를 명시할 수 있다. 예를 들어 선택한 SQLite
드라이버는 `sqldrivers` 분류로, GUI와 TLS 플러그인은 각각 해당 Qt 분류로
지정한다. 선택한 파일과 복사본의 해시 및 PE 아키텍처가 맞지 않으면 패키지를
게시하지 않는다. 두 설정의 정확한 계약은
[Windows 런타임 선택 계약](../../../SDK/iiSDKBuilder/docs/DynamicAppPackaging.md#windows-런타임의-명시적-선택-계약)과
[플러그인 경로 계약](../../../SDK/iiSDKBuilder/docs/DynamicAppPackaging.md#windows-런타임-플러그인-경로-계약)을 따른다.

실제 선택한 Qt SQLite·화면·TLS 플러그인과 FileProvider DLL 여섯 개로 격리
패키징을 확인했다. 다른 명시 DLL의 디렉터리에 구 SQLite가 함께 있는 경우에도
선택한 SQLite가 복사되었다. 실행 파일과 Windows 시스템 DLL은 합성 입력이며,
초기 증거 기록 코드의 오류는 별도의 읽기 전용 재검사로 정정했다.
[정적 대조](../build/windows-runtime-cross-real-20261217/evidence.json)와
[빌더 최종 시험](../../../SDK/iiSDKBuilder/build/windows-runtime-final-ctest-20261217.log)을 보존한다.

이전 Windows Society·Daemon·Uninstaller 빌드와 세 Qt 플러그인의 PE 가져오기를
다시 조사했을 때, 서로 다른 바이트의 동일 파일명 8개는 어느 후보도 선택하지
않고 모호한 상태로 남겼다. 조사한 66개 이미지에서 해석되지 않은 이름에는 Windows
시스템 이름과 선택한 검색 경로에 없던 curl·ICU·Vulkan 이름이 함께 포함된다.
모호한 지점 이후는 탐색하지 않았으므로 완전한 의존성 목록이 아니다.
[읽기 전용 조사](../build/windows-society-closure-audit-20261217.json)를 보존한다.
빌더의 명시 선택은 이 충돌을 다룰 수 있지만 현재 Society Windows 기본 manifest는
여전히 패키징을 요청하지 않으며, 전체 제품의 선택·배치·실행을 검증하지 않았다.

---
수정: Codex (GPT-6) · 2026-12-17 04:55 KST · Windows 플러그인·런타임 선택과 제품 의존성 조사 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T04:55:12+09:00 | Windows 선택 DLL의 정적 패키징과 기존 제품 의존성의 미해결 범위를 기록한다.
