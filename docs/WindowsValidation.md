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

Bonjour를 이용한 LAN 기기 탐색에는 `DNSServiceGetAddrInfo`를 제공하는 Bonjour SDK와 런타임 서비스가 필요하다. 현재 Helper 소스에는 [별도 LAN 멀티캐스트 발견 경로](../../../SDK/iiSocietyHelper/docs/Sync/NearbySync.md)도 있으나 기존 Windows 배포본에 자동 반영되지는 않는다. 현재 변경의 Windows Qt 링크, 실제 명명된 파이프, DNS-SD, 호스트 수신과 두 기기 전송은 아직 검증하지 않았다. 사용자가 보고한 로그인 후 종료의 원인도 확인되지 않았다.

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

## 2026-12-14 분리 배포의 UI 인증

로컬 데몬은 같은 디렉터리의 Society 실행 파일을 허용한다. iiSDKBuilder의 정확한 제품 배치인 Windows `Daemon.exe/bin/Daemon.exe`와 `Society.exe/bin/Society.exe`, Linux `Daemon/bin/Daemon`과 `Society/bin/Society`에서는 형제 제품의 Society 실행 파일도 후보로 인정한다. 운영체제가 알려주는 연결 상대의 프로세스 ID와 실행 파일, 동일 사용자 확인은 그대로 필요하다. 임의의 다른 제품 디렉터리는 형제 Society로 인정하지 않는다.

`Society.BackendServiceExecutable`은 macOS의 임시 경로에서 Windows·Linux 배치와 거부 경로를 검사한다. `Society.PackagedUiPeerIdentity`는 Unix에 등록된 별도 프로세스·로컬 소켓 시험으로 올바른 앱과 무관한 앱의 요청을 구별하고, 두 프로세스가 같은 요청 ID를 사용해도 응답을 공유하지 않는지 확인한다. 병합본의 macOS 전체 빌드와 이 시험들을 포함한 관련 회귀 15건 및 준비·정리 2건이 통과했다. Windows 파이프를 통한 이 인증 시험은 실행하지 않았다.

위의 기존 Windows 0.1.8 실행 기록은 해당 당시 빌드에 대한 것이다. 이번 병합본의 Windows 로그인 종료는 재현·원인 확인·수정을 검증하지 않았으며 실제 Windows 호스트의 수신과 두 기기 전송도 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 09:17 KST · 분리 배포의 UI 인증과 Windows 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T09:17:32+09:00 | 제품 배치별 로컬 UI 인증과 macOS 회귀, 미확인 Windows 충돌 및 수신 범위 기록.

## 2026-12-14 계정 전환 후 사용권 확인

네이티브 앱의 로그인 전환에서 즉시 시작한 사용권 확인이 세션 변경 신호로 취소되는 결함을 격리된 macOS 계정 시험으로 재현했다. 신호 처리가 끝난 뒤 확인하도록 수정했으며 로그인 전·후 관찰자 연결, 이미 확보한 토큰의 재사용과 중복 서버 요청 억제를 확인했다. 수정한 계정 어댑터는 Windows 대상 컴파일러와 macOS Qt 헤더를 조합한 문법 검사를 통과했다. 이는 Windows 빌드나 실행이 아니며 사용자가 보고한 로그인 종료의 원인 또는 해결을 입증하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-14 09:53 KST · 로그인 전환의 사용권 확인 누락과 Windows 검증 한계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T09:52:58+09:00 | 계정 전환 직후 확인 누락의 격리 재현과 Windows 미검증 범위 기록.

## 2026-12-14 공개 미리보기의 소스 범위

[공개 Windows 0.1.8 기술 미리보기](https://github.com/iisacc-Justmoong/Society/releases/tag/windows-v0.1.8-preview-20261213)는 `hotfix11`을 권장하며 데몬 변경의 소스로 `5f75914`를 명시한다. 이 커밋에는 계정 컨테이너 등록을 담당하는 `App/Daemon/AccountDriveRegistration.cpp`와 등록된 컨테이너의 원격 조회를 담당하는 `App/Society/Network/RemoteContainerAccess.cpp`가 없다. 두 파일은 후속 `7b15cad`에 있으며 현재 작업 트리에는 추가 미커밋 변경도 있다.

이는 릴리스가 밝힌 소스와 현재 저장소를 비교한 결과이다. 사용자의 노트북에 설치된 버전을 확인한 결과가 아니며 로그인 충돌의 원인도 입증하지 않는다. 아래 MSI 정적 검사와 구별한다. 현재 소스의 Windows 빌드·배포와 두 실제 기기 검증은 별도로 필요하다. 현재 Helper 소스의 [LAN 멀티캐스트 발견 경로](../../../SDK/iiSocietyHelper/docs/Sync/NearbySync.md)는 Bonjour와 별도로 동작한다. Windows 자체의 [DNS-SD 탐색 API](https://learn.microsoft.com/en-us/windows/win32/api/windns/nf-windns-dnsservicebrowse)를 이용한 대체 구현이나 실제 기기 호환성은 확인하지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 10:31 KST · 공개 미리보기와 현재 컨테이너 네트워크 소스의 범위 비교

## 작성·변경 기록

- 변경: Codex | 2026-12-14T10:31:20+09:00 | 공개 Windows 미리보기의 소스 기준과 현재 구현, 미확인 설치본을 구분.

## 2026-12-14 공개 MSI의 정적 의존성

공개 `Society-0.1.8-windows-x64-hotfix11.msi`의 SHA-256이 릴리스의
`74e23cdc822a4cab5ac594f7729dd6c4dbdfaaa23ec55357047cfebef7635c67`과 일치함을 확인하고 실행 없이 파일 409개를 추출했다. 앱과 데몬의 각 `bin`에 같은 `dnssd.dll`이 있으며 이 DLL은 `DNSServiceGetAddrInfo`를 내보낸다. 두 디렉터리의 기존 `iiSocietyHelper.dll`은 이 함수를 가져오지 않는다. 추출 파일에는 `mDNSResponder.exe`가 없고 MSI의 `ServiceInstall`·`ServiceControl` 테이블도 없다. 다른 소프트웨어가 이미 설치한 서비스의 존재는 이 검사로 알 수 없다.

데몬은 `iiLocalLLM.dll`을 통해 [Microsoft OpenMP 재배포 DLL](https://learn.microsoft.com/en-us/cpp/parallel/openmp/reference/openmp-library-reference?view=msvc-170)인 `VCOMP140.DLL`을 일반 가져오기로 필요로 하지만 이 MSI에는 해당 DLL이 없다. 개발 기기의 Windows 시스템 경로에는 파일이 있어도 다른 기기에 없을 수 있다. iiSDKBuilder는 시스템 경로에서 해석된 이 런타임을 실제로 링크한 패키지에 포함하도록 수정했으며, 격리된 PE 패키징 시험과 기존 빌더 패키징 회귀가 macOS에서 통과했다. 이 수정은 빌더의 패키징을 사용하는 새 빌드에 적용된다. 현재 Society의 `resources/iiSDKBuilder/windows-x64.json`은 `IISDKBUILDER_PACKAGE=OFF`이며 이 MSI도 별도로 조립되었으므로, 해당 빌드 설정이나 기존 MSI에 이 수정이 자동 반영되지는 않는다. 기존 MSI는 변경하거나 배포하지 않았다.

정적 검사에서 Society 실행 파일에서 도달하는 번들 PE 72개와 번들 내부 DLL 연결 389개에 대해 가져온 심벌의 존재를 확인했다. 운영체제 제공 DLL과 실행 중 동적으로 선택되는 구성 요소는 이 결과에 포함되지 않는다. 이 검사는 MSI를 실행하거나 노트북의 설치 상태를 확인한 것이 아니므로 로그인 충돌의 원인을 입증하지 않는다. 실제 Windows 데몬 시작, 두 기기 전송과 Windows 호스트 수신은 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 10:48 KST · 공개 MSI의 DNS-SD와 OpenMP 의존성 및 빌더 수정 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T10:48:00+09:00 | 공개 MSI 정적 검사와 Windows OpenMP 런타임 패키징 검증을 기록.
- 변경: Codex | 2026-12-14T10:54:00+09:00 | Society의 현재 Windows 빌드 구성에서는 빌더 패키징이 꺼져 있음을 명시.

## 2026-12-14 Storage 네이티브 데몬 시작 경로

Windows Storage의 네이티브 연결은 일반 `ModelBackendClient`와 별도로 데몬
시작을 요청할 수 있다. 기존 네이티브 시작기는 앱과 같은 디렉터리의
`SocietyDaemon.exe`만 찾아, 일반 시작기가 인식하던 iiSDKBuilder의 분리된
제품 배치를 그 경로에서는 찾지 못했다. 이미 다른 시작기가 데몬을 실행한
경우와 달리, 네이티브 경로에만 시작을 의존하면 서비스가 없을 수 있다.

네이티브 시작기도 기존 공통 실행 파일 선택기를 사용한다. 같은 디렉터리의
`SocietyDaemon.exe`, `Daemon.exe` 순서와 정확한 `Society.exe/bin`에 대한
형제 `Daemon.exe/bin/Daemon.exe` 선택, 다른 제품 경로 거부를 공유한다.
선택한 데몬의 디렉터리에서 `--sync`로 시작하고 로컬 연결의 재시도·상대
사용자 검증은 기존 연결기가 계속 담당한다. 데몬 시작 요청의 성공은 서비스
준비나 사용자 계정 인증을 보장하지 않는다.

Windows 네이티브 파이프 시험에는 분리 배치의 실제 시험 프로세스 시작과
무관한 제품 경로 거부를 추가했다. 이 시험의 임시 파일은 `resources/.state`
아래의 개별 디렉터리에 두고 정리한다. `Society.BackendServiceExecutable`은
macOS에서 분리 배치와 한글 경로를 포함해 통과했다. 수정된 Windows 시작기,
공통 선택기, Windows 테스트 소스는 MinGW Windows x86-64 컴파일러와 macOS
Qt 헤더로 COFF 객체를 생성했다. macOS 전체 빌드, iiSDKBuilder 앱 빌드와
관련 CTest 8건은 통과했다. 이 중 두 건은 시험 환경 준비·정리이다.

Windows용 Qt·MSVC 링크 및 Windows에서의 `Society.WindowsNativeBackendPipe`
실행은 수행하지 않았다. 노트북의 로그인 종료가 이 경로 때문에 발생했는지도
확인하지 않았다. 기존 Windows 설치본과 공개 MSI는 변경하지 않았으며 두 실제
기기의 전송과 Windows 호스트 수신은 여전히 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 13:02 KST · Storage 네이티브 시작기의 분리 배포 경로와 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T13:02:15+09:00 | Windows Storage 시작 경로를 공통 선택기와 맞추고 실기기 미검증 범위를 기록.

## 2026-12-14 Windows 대상 교차 빌드와 파이프 수명

이전 Windows 준비 과정에서 보존된 Qt 6.8.3 Windows x64 대상 아카이브의
SHA-256은 `c26bf42dbc7264279e8cd02aae6da2119e21647dc5d25fdbf18436b87889a060`이고
보존된 LLVM-MinGW 17 대상 런타임 아카이브는
`7a344dafa6942de2c1f4643b3eb5c5ce5317fbab671a887e4d39f326b331798f`이다.
기존 검증 기록과 해시를 대조했다. 실제 Windows Qt 헤더와 이 런타임 헤더,
macOS에서 생성된 다른 SDK 헤더를 조합해 발견·파일 수신 관련 소스 5개의
Windows x64 COFF 객체를 만들었다. 이 구성은 Windows 10 API 매크로와
실험적 `stop_token` 매크로를 필요로 했으며 완전한 Windows 제품 빌드가 아니다.

보존된 런타임에는 컨테이너가 사용하는 `std::jthread`가 없어 별도의
[LLVM-MinGW 20261117 배포본](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261117)을
릴리스 SHA-256 `98d340bbb8d46b09ad6886ffba88bd9d5415e131c316de48e6bd7647377446aa`와
대조했다. 이 LLVM 23 도구체인으로 Windows Qt Core·Network와 `std::jthread`를
함께 사용하는 시험 PE 파일을 컴파일·링크했다. 기존 Windows Qt Core·Network·
Gui·Sql이 새 `libc++` 및 `libunwind`에서 가져오는 133개 심벌은 정적으로
모두 확인되었다. 심벌 존재는 ABI나 실행 호환성을 보장하지 않는다.

동일 도구체인과 Windows 대상 의존성만 사용하여 iiSDKCore, iiJson, iiFileProvider의
Qt 없는 네이티브 구성, Core I/O, iiSocietyContainer의 네이티브 파일 트리·관리
구성과 iiSocietyHelper의 네이티브 감시·로컬 클라이언트를 빌드했다. Core I/O는
빌더의 애플리케이션 모드로 라이브러리 대상을 빌드한 뒤 `build/` 아래에 별도로
스테이징했다. [Helper Windows 빌드 보고서](../../../SDK/iiSocietyHelper/build/iiSDKBuilder/windows-native-llvm23-v2-20261214/report.json)와
[네이티브 DLL 가져오기 검사](../../../SDK/iiSocietyHelper/build/windows-llvm-23-20261214/native-import-audit.json)를
남겼다. 후자는 15개 PE의 내부 DLL 연결 46개와 가져온 심벌 1,318개를 검사했으며
누락은 없었다. Windows 운영체제 DLL, 동적 로딩과 실제 실행은 검사하지 않았다.

Windows 로컬 파이프는 `atomic<shared_ptr>`을 제공하지 않는 표준 라이브러리에서
빌드가 실패했다. C++23 원자적 공유 포인터 연산으로 연결의 수명 계약을 유지하도록
수정했고, macOS 전체 빌드와 새 수명 회귀 및 기존 로컬 클라이언트 회귀가 통과했다.
Windows 대상 테스트 실행 파일도 만들었지만 실행하지 않았다. 자세한 계약은
[Helper 클라이언트 문서](../../../SDK/iiSocietyHelper/docs/Client.md)를 따른다.

별도로 Qt를 포함한 iiFileProvider Windows 교차 빌드는 MinGW에 없는 WRL 구현
헤더에서 실패했다. Microsoft Windows SDK의 WRL을 시험용으로 제공해도 해당
MinGW 환경의 Windows API 선언·컴파일러와 맞지 않았다. 이 시험에서 Qt 어댑터,
Helper 전체 코어와 Windows Society 제품은 완성되지 않았고 새 설치본을 만들거나
배포하지 않았다. 노트북의 로그인 종료 원인·해결, 두 실제 기기 전송과 Windows
호스트 수신은 여전히 확인되지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 14:23 KST · Windows 대상 교차 빌드와 파이프 수명 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T14:23:43+09:00 | Windows Qt·LLVM 도구체인, 네이티브 빌드와 가져오기 검사의 범위 및 미해결 실행 검증을 기록.

## 2026-12-14 MinGW Qt 의존성 재검증

위에서 WRL 헤더 누락으로 실패한 Windows Qt 파일 제공 모듈은 MinGW 전용
COM 관찰자를 추가한 뒤 LLVM-MinGW 23과 실제 Windows Qt 6.8.3으로 전체
라이브러리 빌드·스테이징이 통과했다. 기존 MSVC의 WRL 구현은 유지한다.
COM 인터페이스·참조 수명·항목별 결과를 검사하는 Windows 시험 실행 파일도
생성했지만 실행하지 않았다. 테스트와 Mac 회귀의 범위는
[파일 입출력 기록](../../../SDK/iiFileProvider/docs/OWNED_FILE_IO.md)을 따른다.
Windows 산출물 6개의 내부 DLL 연결 18개와 가져온 심벌 843개를 정적으로
검사해 누락이 없었다. 운영체제 DLL, 동적 로딩과 실행은 포함하지 않는다.

별도로 Qt의 Windows x64 LLVM-MinGW용 Connectivity 6.8.3 아카이브를 공식
게시 SHA-256 `f419e1cf817177a0467bb44194f41635b1ee4efac7ecdaa732b2b9b68a52b99f`와
대조하고 격리된 대상 Qt에 추가했다. Qt Bluetooth 객체를 사용하는 Windows PE
시험 프로그램은 컴파일·링크되었다. Qt Bluetooth와 시험 프로그램이 해당 Qt 및
C++ 런타임 DLL에서 가져오는 심벌은 정적으로 확인했지만 Windows에서 실행하거나
Bluetooth 발견·페어링을 수행하지 않았다.

이는 전체 Society Windows 제품의 빌드나 기존 설치본 교체가 아니다. 사용자가
보고한 Windows 로그인 종료의 원인과 해결, 두 물리 기기 사이의 전송 및 Windows
호스트 수신은 확인되지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 14:41 KST · MinGW Qt 파일 제공 빌드와 Bluetooth 대상 라이브러리 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T14:41:05+09:00 | Qt 파일 제공 모듈의 Windows 교차 빌드와 Bluetooth 링크, 미실행 범위를 기록.

## 2026-12-14 웹서버·컨테이너·계정 의존성 교차 빌드

같은 LLVM-MinGW 23 도구체인에서 iiNetwork와 iiWebServer를 빌드·스테이징했다.
웹서버는 전송과 저장 프로세스 기능을 켠 구성이다. [웹서버 빌드 보고서](../../../SDK/iiWebServer/build/iiSDKBuilder/windows-web-llvm23-20261214/report.json)와
[정적 DLL 가져오기 검사](../../../SDK/iiWebServer/build/iiSDKBuilder/windows-web-llvm23-20261214/import-audit.json)를
남겼다. 후자는 도달 가능한 DLL 14개 사이의 연결 37개와 이름 있는 가져오기
심벌 2,179개를 확인했고 누락은 없었다. 운영체제 DLL과 동적 로딩은 검사하지 않았다.

이 빌드는 공식 Windows curl 배포본과 기존 검증 자료에서 추출한 OpenSSL 4.1.1을
사용하는 실험 구성이다. curl 자체에 정적으로 포함된 LibreSSL과 OpenSSL은 각각의
라이브러리 경계에서 사용한다. Windows에서 TLS 동작, 인증서 검증, 패키징과
런타임 호환성은 아직 확인하지 않았으며 배포 구성을 결정한 것이 아니다.

iiJob과 iiSocietyContainer의 Qt·공유·파일 트리·GUI 구성도 Windows 대상으로
빌드·스테이징했다. Dokan SDK 입력을 링크했지만 Windows 드라이버를 설치하거나
실제 드라이브를 마운트하지 않았다. [컨테이너 빌드 보고서](../../../SDK/iiSocietyContainer/build/iiSDKBuilder/windows-qt-llvm23-20261214/report.json)를 따른다.

iiAccountManager의 Qt 구성도 Windows 대상으로 빌드했다. 네이티브 구성의 첫
컴파일에서는 Windows 헤더의 `boolean` 타입과 wire 해독 함수가 충돌했다. 함수를
명시적으로 지정한 뒤 [Windows 네이티브 빌드](../../../SDK/iiAccountManager/build/iiSDKBuilder/windows-native-llvm23-v3-20261214/report.json)와
호스트 측 구성·내보내기 검사 5개, macOS 네이티브 자동 시험 23개가 통과했다.
Windows 파이프 시험 실행 파일은 생성했으나 실행하지 않았다. 이 소스 빌드 오류와
사용자가 보고한 설치 앱의 로그인 종료 사이의 인과관계는 확인되지 않았다.

Helper 전체 코어의 선행 모듈을 준비하는 과정에서 iiPaintEngine Windows 대상
컴파일은 통과했으나, 해당 저장소의 설치 규칙이 요구하는 `AGENT.md`가 없어
스테이징은 실패했다. 이 단계는 아직 완료되지 않은 여러 선행 작업 중 하나이다.
Windows Society 제품 전체의 빌드·설치·실제 실행과, 두 물리 기기 전송 및 Windows
호스트 수신은 여전히 검증하지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 15:03 KST · 웹서버와 컨테이너 및 계정 교차 빌드 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T15:03:02+09:00 | Windows 선행 모듈 교차 빌드, 정적 검사, 계정 상태 해독과 미검증 범위 기록.

## 2026-12-14 Windows Helper 네트워크 코어 교차 빌드

위에서 실패했던 iiPaintEngine의 필수 `AGENT.md`를 기존 `AGENTS.md`와 색인의
동일한 계약을 바탕으로 복원했다. 이후 [Windows 대상 빌드와 스테이징](../../../SDK/iiPaintEngine/build/iiSDKBuilder/windows-paint-llvm23-v2-20261214/report.json)이
통과했다. 현재 iiSharedCanvas 0.54.0도 Qt 및 Quick을 켜서 [Windows 대상으로
빌드·스테이징](../../../SDK/iiSharedCanvas/build/iiSDKBuilder/windows-canvas-qt-llvm23-v2-20261214/report.json)했다.
이 두 결과는 Windows에서 실행하지 않은 교차 빌드이다.

SharedCanvas의 ZIP 입력에는 공식 [MSYS2 UCRT libzip](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libzip)과
관련 압축 라이브러리의 게시 SHA-256을 대조한 격리 사본을 사용했다. 실험 입력의
경로·해시는 별도 manifest에 기록했고 SDK 스테이징의 공개 리소스에는 넣지 않았다.

iiSocietyHelper는 Bluetooth와 DNS-SD를 켜고, 현재 Canvas 0.54.0을 명시한
네트워크 코어 구성으로 [Windows 빌드·스테이징](../../../SDK/iiSocietyHelper/build/iiSDKBuilder/windows-helper-core-llvm23-v2-20261214/report.json)했다.
DNS-SD 헤더는 Apple의 고정된 공개 소스와 Git blob 해시를 대조했고, 연결용 DLL과
Microsoft C 런타임은 위에서 해시를 검증한 공개 Society 미리보기에서 실행 없이
추출해 사용했다. 이 구성은 생성 호스트를 제외한 실험이며 Windows의 Bonjour 서비스
존재나 LAN 발견을 확인한 것이 아니다.

[PE 정적 의존성 검사](../../../SDK/iiSocietyHelper/build/iiSDKBuilder/windows-helper-core-llvm23-v2-20261214/static-dependency-audit-v3.json)는
선택한 실행 파일과 도달 가능한 DLL 42개의 내부 연결 144개 및 이름 있는 가져오기
심벌 8,229개를 검사하여 누락을 발견하지 않았다. Windows 시스템 DLL, Winsock의
순번 가져오기 17개, 동적 플러그인, C++ ABI와 실제 프로세스 로딩·통신은 검사하지
않았다. 검사용 DLL 조합은 배포본이 아니다.

현재 Society의 CMake는 Canvas 0.35.39 계열을 요구한다. 새 Canvas 패키지의 실제
버전 판정에서 0.35.39는 호환되지 않고 0.54.0은 호환되었다. Helper의 실험 빌드는
이 버전을 명시하여 통과했지만 Society 전체 제품과의 소스·ABI 호환성을 증명하지
않는다. 생성 호스트를 포함한 전체 Windows Society 빌드·설치와 실제 로그인,
두 물리 기기 전송 및 Windows 호스트 수신은 미검증이다. 모델을 로드하거나 추론하지
않았다.

---
수정: Codex (GPT-6) · 2026-12-14 15:31 KST · Windows Helper 네트워크 코어와 Canvas 버전 경계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T15:31:00+09:00 | 선행 모듈 복원, Helper 교차 빌드와 PE 정적 검사 및 실제 기기 검증 한계를 기록.

## 2026-12-14 Windows 선행 모듈 추가 검증과 사진 DLL 수정

[생성 모듈의 Windows 교차 빌드](../../../SDK/iiLocalDiffusion/build/iiSDKBuilder/windows-generation-llvm23-v2-20261214/report.json)와
[생성 호스트를 포함한 Helper 빌드](../../../SDK/iiSocietyHelper/build/iiSDKBuilder/windows-helper-core-llvm23-v3-20261214/report.json)가
통과했다. Helper는 Bluetooth와 DNS-SD를 켰고 Canvas 0.54.0을 실험적으로 명시했다.
생성 모듈은 MLX를 켰지만 Windows 기본 설정인 네이티브 확산 추론은 꺼져 있고
GPU 백엔드도 없다. 모델 로드와 추론은 수행하지 않았다.

교차 컴파일러가 거부한 MLX 타입 특수화 순서는 원본 저장소가 아닌 이 작업의
격리된 외부 소스 입력에서만 조정했다. 원본과 수정본은 macOS의 합성 타입 변환
시험을 각각 통과했고, Windows 시험 파일은 14개 변환 심벌에 링크되었으나 실행하지
않았다. 입력의 해시와 수정 내역은 격리 리소스 manifest에 기록했다.
[타입 검증 결과](../../../SDK/iiLocalDiffusion/build/iiSDKBuilder/windows-generation-llvm23-v2-20261214/dtype-verification/result.json)는
생성 기능의 실행이나 정확도 검증을 의미하지 않는다.

[Helper PE 정적 검사](../../../SDK/iiSocietyHelper/build/iiSDKBuilder/windows-helper-core-llvm23-v3-20261214/static-dependency-audit-v5.json)는
도달한 이미지 48개, 내부 연결 165개, 이름 있는 가져오기 9,051개와 내부 순번
가져오기 24개에서 누락을 발견하지 않았다. Windows Winsock의 외부 순번 가져오기
17개와 시스템 DLL, 동적 플러그인, ABI, Bonjour 서비스, TLS 및 실제 통신은
검증하지 않았다.

사진 DLL에서 서비스 브리지와 외부 소비자가 호출하는 공개 함수 다섯 개를 Windows
공유 라이브러리에서 내보내도록 수정했다. 프레젠테이션만 독립 설치할 때 모듈
진입 헤더가 빠지던 문제도 보완했다. [Windows 사진 모듈 빌드](../../../SDK/iiPhotoLibrary/build/iiSDKBuilder/windows-photo-llvm23-v3-20261214/report.json)와
[독립 소비 프로그램 링크](../../../SDK/iiPhotoLibrary/build/iiSDKBuilder/windows-photo-consumer-llvm23-20261214/report.json)가
통과했으며, 소비 프로그램은 Windows에서 실행하지 않았다. macOS 전체 회귀 시험
31개는 일치하는 웹서버·네트워크와 파일 제공 라이브러리를 지정한 뒤 통과했다.
초기 시험은 오래된 웹서버와 다른 세대의 네트워크 라이브러리가 섞여 로컬 TLS
교환 도중 종료되었으며, 이 Mac 시험의 원인을 사용자가 보고한 Windows 로그인 종료의
원인으로 판단하지 않는다.

추가로 iiProjectManager, 파일 제공 연결부, iiGUI 및 LVUI의 Windows 대상
컴파일·링크를 마쳤다. 이는 개별 모듈 결과이며 앱 설치나 실행이 아니다. 현재
Society가 요구하는 Canvas 0.35 계열과 이번 Canvas 0.54 산출물의 버전 불일치,
그 밖의 선행 패키지가 남아 전체 Society Windows 제품은 빌드하지 못했다.

Mac의 기존 호스트는 이 작업 시점에 로그인·컨테이너 준비 상태로 유지되고
DNS-SD 발견 항목을 공개했다. 상대 기기는 발견되지 않아 TLS 파일 서버는 대기
상태였고 Bluetooth 권한 플러그인 경고가 있었다. 실제 두 기기 간 전송, Windows
호스트 수신, 사용자가 보고한 Windows 로그인 종료의 원인과 수정은 검증하지 못했다.

---
수정: Codex (GPT-6) · 2026-12-14 16:03 KST · 생성 호스트와 추가 모듈 교차 빌드 및 사진 DLL 회귀 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T16:03:39+09:00 | Windows 선행 모듈과 정적 연결 검사, 사진 DLL 수정 및 물리 기기 미검증 상태 기록.


## 2026-12-14 Windows Society 전체 교차 빌드

Windows 대상 `SocietyContainerDaemon.exe`가 있어도 macOS의 `find_program`이
확장자 없는 이름만 찾던 문제를 수정했다. 제품의 달력 코드는 SQLite C API를 직접
사용하므로 앱 대상에 `SQLite3::SQLite3` 의존성도 명시했다. iiLocalLLM의 평면
`Rpc.h`가 Windows 시스템 `rpc.h`를 가리던 문제는 이름 공간 헤더와 독립 소비자
시험으로 수정했다. 기존 비 Windows 경로는 유지하고 기존 Windows 설치 prefix의
오래된 파일은 자동 삭제하지 않는다.

Society와 Helper가 같은 Canvas 패키지를 고르도록 Git 커밋
`965ccc327c36425656e68187f1df6827cc30dd25`의 0.35.43 소스를 격리해 빌드했다.
이 사본은 현재 작업 중인 Canvas 0.54 소스가 아니며 실행 리소스도 비어 있다.
Windows 대상 Calendar, Resource, Decision, AudioGen, VoiceOver, LocalLLM,
MultimodalAgent 및 계정·사진 Qt 프레젠테이션 브리지를 별도로 빌드했다.
실험 구성의 Decision MLX/OpenCL과 모델 GPU 백엔드는 꺼져 있다. LocalLLM의 llama
지원은 켰으며 고정 소스의 표준 헤더와 수학 상수 선언 순서는 격리 사본에서만
보완했다. 모델 파일을 로드하거나 추론하지 않았다.

GNU 링커는 앱의 일부 미해결 심벌을 진단하는 데 장시간 걸려 그 시험을 중단했다.
같은 대상에 LLVM 링커를 지정한 [iiSDKBuilder 보고서](../build/iiSDKBuilder/windows-society-llvm23-20261214/report.json)는
Society, Daemon, Uninstaller 세 PE 실행 파일의 컴파일과 링크 성공을 기록한다.
`SOCIETY_COMPILE_ONLY=ON`과 패키징 비활성 설정이며 Windows 실행·설치·배포는
수행하지 않았다. 이 결과는 GNU 링커나 다른 Windows 도구체인의 성공을 뜻하지 않는다.

[정적 가져오기 검사](../build/iiSDKBuilder/windows-society-llvm23-20261214/static-product-msys.json)는
선택한 76개 이미지의 내부 연결 340개, 이름 심벌 21,499개와 내부 순번 24개에서
누락을 찾지 못했다. Windows 시스템 순번 17개, 동적 플러그인, Vulkan 로더,
실제 로딩·TLS·C++ ABI는 검증하지 않았다. 동일 이름의 Core 및 Observation DLL은
서로 다른 두 후보가 존재하므로 선택 결과만으로 ABI 일치를 판단할 수 없다.

실험의 ICU 78.3은 [MSYS2 패키지](https://packages.msys2.org/packages/mingw-w64-clang-x86_64-icu)와
해시를 대조했으나 알려진 [CVE-2026-137326](https://nvd.nist.gov/vuln/detail/CVE-2026-137326)의
영향 범위에 있어 배포 입력으로 사용하지 않는다. [상류 수정 제안](https://github.com/unicode-org/icu/pull/4297)의
통합 여부와 안전한 교체본은 별도 확인이 필요하다. 초기 LLVM-MinGW C++ 런타임은 ICU가
요구하는 `_Unwind_Resume`을 내보내지 않았다. MSYS2 런타임을 고른 정적 조합에서는
이 이름의 누락이 없어졌지만 실제 ABI 호환성은 증명되지 않았다.

[SQLite 심벌 검사](../build/iiSDKBuilder/windows-society-llvm23-20261214/sqlite-duplication-audit.json)에서는
파일 제공 Native DLL과 달력 DLL 각각에 SQLite 코드가 들어 있었다. 앱과 달력은
파일 제공자가 연 SQLite 연결 포인터를 사용하므로 서로 다른 정적 SQLite 복사본
사이의 안전성도 해결·검증해야 한다. 이 사실과 ICU 문제를 사용자가 보고한 설치
앱의 로그인 종료 원인으로 단정하지 않는다. 사용자는 현재 Windows 오류 기록을
확인할 수 없다고 알려 주었다. Windows 앱 로그인·실행, 두 물리 기기의 전송과
Windows 호스트 수신은 아직 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 17:30 KST · Windows 전체 교차 빌드와 실제 실행의 검증 경계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T17:30:00+09:00 | Windows 전체 교차 빌드와 실제 실행의 검증 경계 기록.

## 2026-12-14 공유 SQLite를 이용한 Windows 격리 빌드

기존 시험 그래프 76개 PE 이미지의 세 SQLite 진입점과 가져오기 표를 함께
검사했다. 10개 이미지에서 같은 이름의 DLL 가져오기 없이 SQLite 진입점이
정의되어 있었다. Windows 가져오기 라이브러리의 호출용 진입점도 정의된
심벌로 나타날 수 있으므로 심벌 이름만으로 독립 구현을 세지 않고 가져오기
정보와 대조했다.

파일 제공 모듈에 고정된 SQLite 3.49.1 소스와 기존 기능 매크로를 사용하여
격리된 `sqlite3.dll`을 빌드했다. 이 DLL을 참조하는 실행 파일과 별도 모듈의
시험용 소비자, 파일 제공·작업·프로젝트·달력·컨테이너 모듈, Society 및
데몬을 iiSDKBuilder로 Windows 대상 교차 컴파일·링크했다. 입력과 결과는 각
프로젝트의 `resources/t/windows-shared-sqlite-20261214/` 및 `build/` 아래에
있으며 기존 설치 prefix는 바꾸지 않았다. [Society 빌드 보고서](../build/iiSDKBuilder/windows-society-shared-sqlite-20261214/report.json)는
Society, Daemon, Uninstaller가 생성되었고 실행과 패키징은 요청되지 않았음을
기록한다.

[SQLite 정적 검사](../build/iiSDKBuilder/windows-society-shared-sqlite-20261214/sqlite-static-check.json)에서
시험용 실행 파일과 모듈은 연결을 서로 넘기는 데 필요한 함수를 같은 DLL에서
가져온다. 새 시험 그래프의 77개 이미지 가운데 이전 10개 이미지 모두 같은
`sqlite3.dll`을 직접 가져오며, 그 DLL 외의 이미지에서 가져오지 않은 세 검사
진입점은 발견되지 않았다. 새로 빌드한 SDK DLL 8개는 이전 공개 심벌 이름을
모두 유지했다. 이는 선택한 정적 그래프와 심벌 이름에 대한 결과이며 실제
연결 전달, 메모리 수명 또는 ABI 호환성의 실행 검증은 아니다.

[전체 PE 가져오기 검사](../build/iiSDKBuilder/windows-society-shared-sqlite-20261214/static-product-msys.json)는
선택한 내부 연결 350개와 이름 심벌 21,682개 및 내부 순번 24개에서 누락을
찾지 못했다. 서로 내용이 다른 같은 이름의 Core, Core Observation, 파일 제공
Native DLL 후보가 있으며 이 검사는 선택 순서만 적용한다. Windows 시스템 순번
17개, 동적 플러그인, 실제 DLL 검색 순서 및 런타임 ABI는 검사하지 않았다.
달력 시험 의존성에는 위에서 기록한 ICU 취약 버전이 여전히 포함된다. 이
구성은 배포용이 아니며 사용자가 보고한 Windows 로그인 종료의 원인이나 수정
여부를 입증하지 않는다. 실제 Windows 실행과 두 물리 기기 전송 및 Windows
호스트 수신은 계속 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 17:49 KST · 공유 SQLite Windows 격리 빌드와 정적 검사 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T17:49:02+09:00 | 공유 SQLite 실험과 Windows 실행·배포 미검증 범위 기록.

## 2026-12-14 Windows Bonjour 선택 의존성

기존 Windows Helper는 `dnssd.dll`을 일반 가져오기로 요구했다. 따라서 해당
DLL을 프로세스가 불러오지 못하면 Helper 내부의 별도 LAN 멀티캐스트 발견까지
도달할 수 없었다. iiSocietyHelper는 Windows에서 Bonjour DLL과 필요한 함수를
선택적으로 불러오도록 변경했다. DLL 또는 함수가 없을 때는 기존 인증된
멀티캐스트 경로를 계속 사용할 수 있으며, 계정 증명이나 TLS 검사는 생략하지
않는다. DLL 검색 범위, 수명과 재시도는 [Helper 문서](../../../SDK/iiSocietyHelper/docs/Sync/NearbySync.md)를 따른다.

기존 Helper의 PE 가져오기 검사는 실패했고, 변경 후 Helper 및 Windows 대상
시험 실행 파일의 빌드와 Helper의 같은 PE 검사는 통과했다. 이 Helper와 앞의
공유 SQLite 실험을 사용한 [Society Windows 교차 빌드](../build/iiSDKBuilder/windows-optional-dnssd-20261214/report.json)는
Society, Daemon, Uninstaller의 x64 컴파일과 링크를 완료했다. 실행과 패키징은
요청하지 않았다.

[제품 PE 정적 검사](../build/iiSDKBuilder/windows-optional-dnssd-20261214/static-product-msys.json)는
선택한 75개 이미지, 내부 연결 348개와 이름 심벌 21,666개, 내부 순번 24개에서
누락을 찾지 못했고 Bonjour DLL의 일반 가져오기도 발견하지 못했다. 동일 이름의
서로 다른 Core, Core Observation, 파일 제공 Native DLL 후보는 계속 존재한다.
운영체제 DLL, 동적으로 로딩되는 라이브러리와 실제 ABI는 이 검사 범위 밖이다.
이 시험 구성은 앞에서 기록한 ICU 취약 버전과 다른 시험 의존성 문제도 그대로
가지므로 배포하지 않았다.

macOS의 합성 발견 시험 8건과 계정 세션·원격 업로드·소켓 전송은 통과했다.
동기화 컨트롤러의 외부 파일 이력 사례 한 건은 변경 전후 Helper에서 모두 시간
초과되었고 미해결로 남았다. 이 변경과 사용자가 보고한 로그인 종료의 인과관계는
알 수 없다. 실제 Windows 실행, 두 물리 기기의 전송과 Windows 호스트 수신은
계속 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 18:20 KST · 선택적 Bonjour 의존성을 포함한 Windows 교차 빌드와 회귀 결과 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T18:20:40+09:00 | Windows 선택적 Bonjour 로딩과 전체 제품의 정적 검사 및 미해결 회귀를 기록.

## 2026-12-14 ICU 시험 의존성의 상류 상태 확인

18:54 KST에 [MSYS2의 clang64 ICU 패키지](https://packages.msys2.org/packages/mingw-w64-clang-x86_64-icu)를
다시 확인했다. 패키지 페이지는 78.3-4에 CVE-2026-137326을 표시하며, Git에
표시된 79.1-1도 [취약점 기록](https://www.vulncheck.com/advisories/icu4c-through-79.1-use-after-free-and-double-free-via-ucnv-safeclone)에 제시된 영향 범위 안에 있다. ICU의
[수정 제안 4297](https://github.com/unicode-org/icu/pull/4297)은 확인 시점에
열려 있어 통합된 수정으로 취급할 수 없다. 버전 번호만 바꾸거나 검토 중인
패치를 검증 없이 배포 입력에 적용하지 않았다. 안전한 Windows 교체본과
실제 런타임 검증은 계속 필요하다.


## 2026-12-16 Windows 시작 작업의 동기화 경계

`App/Daemon/platform/windows/StartupTask.appxmanifest.fragment.xml`은
MSIX 매니페스트에 나중에 병합하도록 남긴 시작 작업 조각이다. 최초 정적
대조에서는 실행 파일 `SocietyDaemon.exe`에 동기화 인자가 없었다. 데몬의
공통 옵션 계산은 `--sync`와 `--license-broker`를 확인하지만 Windows는
`--license-broker`를 앞에서 거부하고 종료한다. Windows에서 동기화를
선택하는 인자는 `--sync`이다.

후속 수정은 같은 작업 ID와 활성 설정을 유지하면서 시작 확장의
`uap10:Parameters`에 `--sync`만 지정한다. 별도의 계정 정보나 중계 주소는
필요하지 않다. [Microsoft 확장 스키마](https://learn.microsoft.com/en-us/uwp/schemas/appxpackage/uapmanifestschema/element-uap5-extension)는
패키지 ID가 있는 데스크톱 확장에 이 인자를 제공하며, [uap10 버전 안내](https://learn.microsoft.com/en-us/uwp/schemas/appxpackage/uapmanifestschema/element-f-application)는
Windows 10 2004, 빌드 19041부터의 네임스페이스 지원을 설명한다. 이 조각을
실제 패키지에 병합할 때 대상 버전과 네임스페이스를 검증해야 한다. 더 오래된
Windows에 대해서는 인자가 무시된 상태로 배포하지 않고 별도 호환 시작 경로를
준비해야 한다. [시작 작업 설명](https://learn.microsoft.com/en-us/uwp/api/windows.applicationmodel.startuptask)에
따르면 사용자는 시작 항목을 비활성화할 수 있고 최초 활성화 조건도 적용된다.

두 XML 계약 시험과 CTest의 준비·정리를 포함한 세 항목은 통과했다. 첫
시험에서는 XML 주석의 잘못된 하이픈 표기 때문에 파싱이 실패했으며 조각을
수정한 뒤 재검사했다. macOS 제품 빌드와 Windows x64 교차 빌드도 각각
성공했다. Windows 빌드 디렉터리의 `SocietyDaemon.exe`는 `Daemon.exe`와
해시가 같고 두 파일은 x64 PE이다. Windows 실행 파일의 콘솔 하위 시스템이
실제 로그인 시 어떤 화면을 보이는지는 확인하지 않았다. [빌드와 시험 증거](../build/windows-startup-contract-evidence-20261216.json),
[초기 실패](../build/windows-startup-contract-initial-failure-20261216.log),
[최종 CTest](../build/windows-startup-contract-ctest-20261216.log)를 보존한다.

이 조각은 아직 실제 MSIX에 병합되지 않았다. 빌드된 파일이 최종 패키지에서
해당 상대 경로에 놓이는지, 전체 매니페스트의 Windows 스키마·최소 버전,
스토어 패키징, 시작 작업 등록·실행과 실제 기기의 동기화는 미검증이다.
GUI는 연결할 백엔드가 없을 때 `--sync`로 데몬을 시작하지만, 이미 연결 가능한
백엔드가 있을 때 새 데몬을 시작한다고 보장할 수 없다.

---
수정: Codex (GPT-6) · 2026-12-14 18:54 KST · Windows ICU 시험 의존성의 상류 상태 확인

수정: Codex (GPT-6) · 2026-12-16 22:58 KST · Windows 시작 조각의 동기화 인자와 미검증 범위 기록

수정: Codex (GPT-6) · 2026-12-16 23:01 KST · Windows 라이선스 브로커 조기 종료 분기 정정

수정: Codex (GPT-6) · 2026-12-16 23:29 KST · Windows 시작 작업에 동기화 인자와 회귀 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T18:54:44+09:00 | ICU 취약 버전과 검토 중인 상류 수정의 확인 시점을 기록.
- 변경: Codex | 2026-12-16T22:58:42+09:00 | Windows 시작 조각의 동기화 인자와 미검증 범위 기록.
- 변경: Codex | 2026-12-16T23:01:07+09:00 | Windows에서 라이선스 브로커 인자가 동기화 옵션 계산보다 먼저 거부됨을 정정.
- 변경: Codex | 2026-12-16T23:29:20+09:00 | Windows 시작 작업에 동기화 인자와 회귀 검증 기록.

## 2026-12-17 ICU 상류 수정과 Windows 입력 재확인

앞선 12월 14일 기록 시점에는 열려 있던 ICU 수정 제안이
[2026-12-16 상류 main에 병합](https://github.com/unicode-org/icu/pull/4297)되었다.
2026-12-17 확인한 [MSYS2 clang64 ICU 패키지](https://packages.msys2.org/packages/mingw-w64-clang-x86_64-icu)는
79.1-1이며 빌드 시각은 병합 전인 12월 13일이고 해당 취약점이 표시되어 있다.
이 사실만으로 해당 배포 파일에 수정이 포함되었다고 판단하지 않는다. 기존 ICU
78.3 시험 입력이나 운영 구성은 교체하지 않았으며, 검증된 Windows 대체 입력과
실행 검증은 남아 있다.

기존 Windows Society 세 실행 파일과 선택한 Qt 플러그인의 가시 PE 가져오기
조사에서는 다른 내용의 동일 이름 SDK DLL 8개와 해석되지 않은 외부 이름들이
나타났다. curl·ICU·Vulkan 이름은 이번에 선택한 검색 경로에서 발견되지 않았으며,
모호한 분기 이후를 탐색하지 않았으므로 전체 의존성의 부재를 뜻하지 않는다.
빌더는 명시한 Windows 플러그인 경로와 런타임 DLL을 해시·아키텍처로 검증할 수
있지만, Society 전체 제품의 최종 입력 선택과 Windows 실행을 완료했다는 뜻은
아니다. [정적 조사](../build/windows-society-closure-audit-20261217.json)와
[빌더 시험](../../../SDK/iiSDKBuilder/build/windows-runtime-final-ctest-20261217.log)을 보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 04:55 KST · ICU 상류 병합 상태와 Windows 의존성 조사 범위를 갱신한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T04:55:12+09:00 | ICU 상류 상태와 Windows 제품 입력의 정적 조사 결과를 기록한다.
