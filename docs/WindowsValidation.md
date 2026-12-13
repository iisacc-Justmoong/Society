# Windows 실행 검증

## 현재 Windows x64 빌드 진입점

네이티브 앱 리소스의 화면·기기·데이터 열 아이콘은 기존 Society 배포본의 동일한 리소스에서 복원하여 저장소에 포함한다. 리소스 매니페스트의 모든 입력 파일과 SVG 유효성은 독립 검사로 확인한다.

`resources/iiSDKBuilder/windows-x64.json`은 MSVC x64와 Ninja를 대상으로 하는 앱 빌드 구성이다. Workspace 루트에서 Windows x64 개발 환경과 대상용 SDK를 준비한 후 다음 명령을 사용한다.

```powershell
. ./SDK/Windows/Enter-DevEnvironment.ps1
python ./SDK/Windows/BuildApplication.py ./Product/Society/resources/iiSDKBuilder/windows-x64.json
```

Visual Studio C++ 도구, CMake 3.31 이상, Ninja, Python, iiSDKBuilder, Qt 6.8.3 MSVC x64, 일치하는 Windows x64 iiSDK 패키지와 그 의존성이 필요하다. `CMAKE_PREFIX_PATH`에 대상 SDK와 외부 라이브러리의 설치 경로를 둔다. 공통 스크립트는 이를 iiSDKBuilder 키트의 `prefixes`로 전달하고, 명시한 `PKG_CONFIG_PATH`와 `PKG_CONFIG_LIBDIR`도 전달한다. vcpkg 도구체인이 `VCPKG_ROOT`에 있으면 `x64-windows`를 사용한다. 다른 배치의 도구와 SDK를 쓰는 경우 개발 환경을 연 뒤 해당 환경 변수를 조정한다.

Windows 기본 빌드는 LVUI 네이티브 앱이며 `SOCIETY_BUILD_LEGACY_QML=OFF`이다. 이전 LVRS/QML 뷰를 보존하되 이 구성의 필수 패키지로 삼지 않는다. 기존 QML 시험 모음을 따로 구성하려면 해당 호환 패키지와 `SOCIETY_BUILD_LEGACY_QML=ON`이 필요하다. Windows 빌드는 저장된 macOS 호환 스테이지를 SDK로 선택하지 않는다.

네이티브 전용 구성에서는 계정 Quick 모듈의 화면 등록과 기존 QML 화면을 받는 전환 프레젠터를 제외한다. 네이티브 계정 화면 자체는 계속 사용한다. 사진 프레젠터는 필요한 브리지 헤더를 직접 포함하고, 데몬의 파일 작업 열거형은 Windows `CreateDirectory` 매크로와 충돌하지 않게 한다. 백엔드 프레임 경계에서는 SDK의 코어 값과 iiJson 값이 서로 다른 형식인 경우 소유된 값을 변환하며, 두 형식이 같은 이전 SDK도 지원한다.

macOS에서 Quick 임포트 없이 실제 계정 컨트롤러를 컴파일하고, Windows 매크로와 현재 사진 SDK의 모듈 임포트를 모사한 컴파일을 확인했다. 기존 iiJson과 독립된 값을 사용하는 현재 iiJson 각각으로 프레임 분할·결합 및 중첩 값과 큰 정수의 왕복을 검사했다. 전체 macOS 빌드와 iiSDKBuilder macOS 빌드, 관련 CTest 14건과 시험 환경 준비·정리 2건, 격리된 로그인·자동 페어링 계정 시험 2건이 통과했다. Bonjour 및 실제 데몬 전송 시험은 각각 같은 Mac의 별도 프로세스와 시험용 계정으로 실행했다. 이 검증은 Windows 빌드나 노트북 로그인 충돌의 재현이 아니며, 해당 충돌의 원인과 두 물리 기기 간 전송 및 Windows 호스트 수신은 확인되지 않았다.

빌드 산출물과 로그는 프로젝트 `build/iiSDKBuilder/` 아래에 둔다. iiSDKBuilder 앱 트리는 데몬을 `Daemon.exe`로 내보내므로 앱의 기존 서비스 실행 경로에 필요한 `SocietyDaemon.exe`도 같은 빌드 출력 디렉터리에 둔다. 빌드 결과를 개발 환경에서 직접 실행할 때에는 빌더가 생성한 `build/iiSDKBuilder/kits/windows-x64/Release/prefix/iiSDKCore/bin`과 선택한 SDK 런타임 디렉터리가 PATH에 있어야 한다. 이 구성은 CTest 시험 모음, 앱 실행, 패키지 생성과 설치를 요청하지 않으며 기존 제품 업데이트 정책을 변경하지 않는다. Society의 기존 CMake 구성에는 iiGUI와 iiSDKCore의 호환성을 위한 작은 실행 프로브가 있으므로 실제 빌드 시 구성 단계에서 별도로 동작한다. 현재 소스에는 데몬 연결을 위한 Windows 명명된 파이프 어댑터와 상대 사용자 SID 검사가 있지만 실제 Windows 실행은 확인하지 않았다. Windows 제품 자동 업데이트와 재시작도 이 빌드 구성만으로 제공되지 않는다.

iiSDKBuilder 제품 배포 구조에서는 실행 파일마다 별도 디렉터리를 사용하므로 `Society.exe/bin/Society.exe`와 `Daemon.exe/bin/Daemon.exe`가 나뉜다. 자동 시작기는 기존처럼 같은 디렉터리의 `SocietyDaemon.exe` 또는 `Daemon.exe`를 먼저 찾고, 없을 때 Society 제품 구조가 정확히 일치하면 형제 `Daemon.exe/bin/Daemon.exe`를 찾는다. Linux 제품의 `Society/bin`과 `Daemon/bin/Daemon`에도 같은 규칙을 적용한다. 다른 제품의 인접 실행 파일은 이 배포 경로로 선택하지 않는다.

`Society.BackendServiceExecutable`은 macOS의 임시 파일 배치로 개발 빌드와 Windows·Linux 제품 구조, 같은 폴더 우선순위와 관계없는 제품의 거부를 검사한다. 이 변경 이후 macOS arm64 iiSDKBuilder 앱 트리와 `build/` 전체 빌드, 관련 시험 9건 및 준비·정리 2건이 통과했다. 이는 Windows 실행 파일을 빌드하거나 Windows에서 데몬 기동을 시험한 결과는 아니다.

같은 계정의 LAN 기기 탐색에는 `DNSServiceGetAddrInfo`를 제공하는 Bonjour SDK와 런타임 서비스가 필요하다. 현재 변경의 Windows Qt 링크, 실제 명명된 파이프, DNS-SD, 호스트 수신과 두 기기 전송은 아직 검증하지 않았다. 사용자가 보고한 로그인 후 종료의 원인도 확인되지 않았다.

2026-12-13에 Windows x64 MSVC Release 빌드와 별도로 조립한 사용자별 MSI를 검증하였다. 제품 버전은 0.1.8이며, 설치 관리자는 디지털 서명되지 않았다. 이 검증은 위 공통 빌드 명령이 설치 관리자를 자동 생성한다는 뜻이 아니다.

- 선택한 SDK와 외부 런타임으로 앱, 데몬 및 제거기를 빌드하고 실행 파일 6개, DLL 85개와 플러그인 17개의 의존성 폐쇄를 검사하였다.
- MSI로 사용자별 설치를 수행하고 설치 파일 409개의 해시를 패키지 원본과 비교하였다. 설치된 앱은 격리한 런타임 경로에서 실제 창을 표시한 뒤 정상 종료하였다. 데몬의 SQLite 및 TLS 런타임 검사와 설치된 제거기의 삭제 없는 미리보기도 통과하였다.
- 네이티브 사진 표현기와 브리지 소비자 회귀 2건, 네이티브 계정 플랫폼 구성 11건과 백엔드 값 변환 회귀를 통과하였다. 이는 전체 제품 시험 모음이나 모든 사용자 기능의 통과를 의미하지 않는다.
- Dokan 커널 드라이버 설치와 실제 드라이브 마운트, Windows Storage 명명된 파이프 연결, 제품 자동 업데이트, 모델 추론 및 GPU 백엔드는 이 검증 범위에 포함되지 않았다. 배포 시 외부 구성요소의 라이선스와 코드 서명 상태를 별도로 확인해야 한다.

아래 내용은 이전 Windows 구성에 대한 기록으로, 새 MSVC/LVUI 빌드의 완료 근거가 아니다.

Windows GUI 검증은 windows QPA를 사용한다. GUI fixture에도 실제 앱과 동일한 Society App QML 리소스를 포함하여 qmldir의 상대 경로를 유지한다. SDK 헤더 재빌드 검증은 CMake 경로를 POSIX 표기로 직렬화하고 플랫폼 실행 파일 확장자를 적용한다.

Qt 6.8의 QML registrar가 basename으로 포함하는 QML_ELEMENT 헤더의 실제 디렉터리를 앱 include 경로에 명시한다. QrScanner를 포함한 앱 타입 등록이 누락되어 Main.qml 로드가 실패하던 문제를 실제 앱 실행 로그로 확인하였다.

암호화된 그룹 상태의 Windows 접근 범위는 POSIX mode 비트 대신 실제 NTFS DACL의 소유자 SID 및 상속 차단으로 검증한다.

모델 병합 러너의 절대 경로는 Windows에서 .exe 확장자를 해석한다. 실제 설치본을 찾는 모델 병합 통합 테스트에서 확인한다.

실행파일에서 생성된 qml_register_types_Society를 참조하여 MinGW LTO·섹션 GC가 타입 등록 코드를 제거하지 못하도록 한다. 실제 QML 시작 및 네이티브 창 생성 러너로 검증한다.

Qt의 대규모 타입 registrar는 MinGW PE big-object LTO 플러그인이 해석하지 못해 등록 함수 자체가 링크에서 사라졌다. 해당 생성 소스만 -fno-lto로 컴파일하고 나머지 제품 최적화 정책은 유지한다.

앱과 GUI 테스트는 organizationName 및 organizationDomain을 설정하여 Qt Settings가 Windows에서 정상 초기화되도록 한다. 파일 격자 테스트에는 실제 PreviewProvider를 등록하여 프로덕션 썸네일 경로를 검증한다. 번들 아이콘은 file URL과 qrc URL 모두의 경로를 판별한다.

ModelPackagingController는 SDK의 네이티브 Windows 역슬래시 출력 경로와 QML의 슬래시 경로를 정규화한 뒤 일치 여부를 검증한다. 실제 패키지 생성 및 QML 통합 테스트가 저장된 결과와 원본 보존을 함께 확인한다.

데몬의 정상 종료 검증은 Windows에서 POSIX SIGTERM 대신 기존 --exit-after-ms 옵션을 사용하며, 서비스 소유권 해제를 실제 잠금 파일로 확인한다.

Windows 런타임 선택은 네이티브 exe를 우선하며, 사용자 지정 shebang 스크립트는 명시된 Python 또는 Git Bash 인터프리터에 파일 경로와 인수를 별도로 전달한다. 실제 텐서 병합 테스트용 Python은 SOCIETY_MODEL_MERGE_TEST_PYTHON CMake 옵션으로 지정한다.

파일 썸네일 검증은 실제 society-preview 이미지 provider URL과 SDK thumbnailUrl을 비교하며, 한글 및 # 문자가 포함된 PNG의 Image.Ready 상태를 함께 검사한다.

Windows 헤더의 디렉터리 생성 매크로가 SDK 파일 작업 종류와 충돌하지 않도록
데몬 구현에서 매크로를 해제한다. 파일 작업 회귀는 실제 데몬 요청으로 새 디렉터리를
만든 뒤 해당 위치에 복사한다.
네이티브 데몬 통신은 iiSDKCore 값과 독립된 iiJson 값 사이에서 애플리케이션 소유
어댑터로 변환한다. 중첩 값과 UTF-8, 부호 없는 정수의 왕복을 프레임 검사에 포함한다.
계정 QML 뷰 등록은 해당 Quick 구성요소가 연결된 경우에만 수행한다. 레거시 계정
검사는 Quick 연결 시 QML 타입의 실제 등록 여부를 확인한다.
레거시 계정 호스트에서만 사용하는 오버레이 전환기는 레거시 QML을 선택한 경우에만
포함한다. 네이티브 앱의 계정 화면은 별도의 LVUI 계정 뷰를 계속 사용한다.
사진 호환 표현기는 별도 SDK 패키지의 브리지 헤더를 직접 포함하며, 소비자 검사는
실제 브리지 생성 계약과 표현기 동작을 함께 확인한다.
표현기 회귀는 실패 원인을 표준 오류에 출력하고 정상 실패 코드로 종료한다.

병합 결과의 output/base_model/cache_dir/additional_models 경로는 SDK 결과 검증 후 QML의 슬래시 표현으로 정규화한다. 실제 CPU 텐서 연산과 결과 재읽기 검증을 수행하는 집계 테스트의 전체 한도는 600초이며 개별 작업 제한은 유지한다.

검사 보고서의 compatibility_models, resolved_sources 및 sources[].path도 동일한 로컬 경로 표현을 사용한다. 패키지 전체 전달, 아키텍처 검사와 QML의 재선택 진단 회귀가 원본 모델 보존 및 새로운 검사 결과 반영을 검증한다.

Models 탐색 항목의 위치 검증은 StorageNavigation의 현재 계약인 그룹 내부 간격 0 px와 행 높이 32 px에 따른 Files와 Models의 상대 좌표를 검사한다. 이전의 10 px 간격에 해당하는 절대 좌표를 제거하였다.

모델 가져오기 창을 연속 열고 닫는 회귀에서 Qt 6.8 Windows native dialog helper의 null 객체 접근을 GDB로 확인하였다. Windows 모델 선택은 Qt Quick FileDialog의 DontUseNativeDialog 옵션을 사용하며, 다른 플랫폼의 기존 선택은 유지한다. Drive 회귀는 옵션과 파일 선택 흐름·모델 카드 탐색을 함께 검사한다.

---
수정: Codex (GPT-6) · 2026-12-13 17:47 KST · Windows 파이프 구현과 Bonjour 검증 범위 정정
수정: Codex (GPT-6) · 2026-12-13 20:04 KST · 제품 배포 디렉터리의 데몬 자동 시작 경로와 시험 범위 기록
수정: Codex (GPT-6) · 2026-12-13 21:38 KST · 네이티브 전용 계정·SDK 호환성 수정과 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-12T17:40:10+09:00 | 현재 Windows x64 빌드 진입점과 미구현 연결·검증 범위를 기록함.
- 변경: Codex | 2026-12-13T17:47:06+09:00 | 현재 Windows 파이프 구현과 Bonjour 전제 조건 및 실기기 검증 한계 정정
- 변경: Codex | 2026-12-13T20:04:35+09:00 | 별도 배포된 Windows·Linux 데몬의 탐색과 macOS 격리 시험 기록
- 변경: Codex | 2026-12-13T21:38:09+09:00 | 네이티브 전용 빌드 호환성 및 macOS 시험 결과와 Windows 검증 한계 기록
