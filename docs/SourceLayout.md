# Society 소스 배치

제품의 `App/`에는 여섯 디렉터리와 각 진입점이 보존되어 있다. 배포 대상은
`Society`, `Daemon`, `Uninstaller` 세 앱이다. `Shared`와 `platform`은 공용
코드와 플랫폼 자원이며, `SocietyCommunity`의 자리 표시자와 함께 설치 대상에서
제외한다. iiSDKBuilder의 통합 앱 트리에서 세 앱 외의 독립 CMake 앱이
발견되면 빌드를 중단한다. Uninstaller는 아직 실제 파일을 제거하지 않는 자리 표시자이다.

기존 운영체제별 앱 리소스와 Android Java 소스는 `App/platform/`, 기존 공통
지원 코드는 `App/Shared/`에 계속 있다. 프로젝트 헤더 검색 기준은 `App/`이므로
Society 기능은 `Society/...`, 데몬은 `Daemon/...` 경로로 포함한다.

실제 QML 파일이 `App/Society/`에 있더라도 Qt 리소스 별칭은 기존의
`qrc:/qt/qml/Society/App/`을 유지한다. 이 경로는 실행 중인 앱과 번들 리소스
검증의 계약이므로 소스 경로 이동과 함께 변경하지 않는다. Android 패키징은
`App/platform/android/src/`의 Society Java 소스와 iiPhotoLibrary SDK 브리지를
생성 패키지에 복사한다.

`Society.SourceLayout`은 프로젝트 헤더와 상대 QML import가 실제 파일을 가리키는지,
생성된 QML 리소스 별칭이 기존 주소와 일치하는지, 플랫폼 패키징이 참조하는
소스가 존재하는지 검사한다.
`Society.PhotoLibraryPackaging`은 Android Java 소스의 패키징을 검증한다.
SDK의 `tests/test_account_manager_name.py`와 `tests/test_module_names.py`도 Society의
현재 소비자 경로를 확인한다. macOS에서는 `Society.MacRuntimeLaunch`로 번들된 앱의
QML 실행을 검증할 수 있다. 앱 실행 검증은 요청된 경우에만 수행한다.
macOS 빌드는 기본적으로 앱을 실행하지 않으며, 빌드 직후 실행 검증이 명시적으로
필요한 경우에만 `-DSOCIETY_VERIFY_RUNTIME_ON_BUILD=ON`으로 설정한다.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure -R 'Society\.(SourceLayout|PhotoLibraryPackaging)'
```

## 2026-12-09 QML 창 퇴역 이후 시험 정리

`App/Society/Main.qml`은 2026-12-06 네이티브 Apps 창이 Society 호스트가 되면서 삭제되었다. `Society.SourceLayout`은 특정 진입 파일 대신 `qt_add_qml_module(Society …)`에 선언된 QML이 모두 기존 `App/…` 자원 경로로 제공되는지와 `App/SocietyView.qml`, `App/Dashboard/Dashboard.qml`의 존재를 확인한다.

`SocietyDriveTests`는 지워진 파일 대신 `SOCIETY_QML_DIRECTORY`(`App/Society`)를 받아 남아 있는 QML 구성 요소를 그 디렉터리 기준으로 연다. QML 응용 창 전체를 띄우는 34개 사례는 `Main.qml`이 없을 때 `init()`에서 QSKIP으로 건너뛴다. 모든 선택 사례가 건너뛰어지는 CTest(`Society.ModelCardObject`, `Society.ModelsTree`, `Society.StorageModelNavigation`, `Society.ToolbarSegmentAppearance`, `Society.SpaceNavigation`, `Society.TasksNavigation`, `Society.CalendarWorkspace`, `Society.MobileOfflineShell`, `Society.PhotosNavigation`)는 `SKIP_REGULAR_EXPRESSION`으로 통과가 아닌 건너뜀으로 표시한다. 이 사례들은 네이티브 창 시험으로 옮길 때까지 검증 범위에 포함되지 않는다. 2026-12-09에 `Society.Drive`의 남은 실패 4건을 정리했다. 새 드라이브의 `Models/`에는 iiSocietyContainer 모델 문서가 정한 빈 유형 폴더 23개가 있으므로 생성 시험은 그 23개가 심벌릭 링크가 아닌 빈 디렉터리인지 확인한다(`createContainerAt`, `openContainerUrl`). 환경 카탈로그 시험은 고정 제품 9개와, 설치된 제품에 새 배포본이 있을 때만 붙는 `<id>.installer` 행을 구분해 검사한다. 대시보드 생성 재조회 실패는 코드 회귀여서 `Dashboard.qml`을 고쳤다.

---
수정: Society 관리자 (Grok Bot) · 2026-12-09 20:50 KST · QML 창 퇴역 이후 자원 경로 시험과 Drive 시험 정리 기록

## 작성·변경 기록

- 변경: Grok Bot (Society 관리자) | 2026-12-09T20:50:00+09:00 | SourceLayout 검사 기준 변경, SOCIETY_QML_DIRECTORY 전환과 퇴역 창 사례의 건너뜀 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-09T21:10:00+09:00 | Society.Drive 실패 4건의 원인과 시험·코드 수정 기록
