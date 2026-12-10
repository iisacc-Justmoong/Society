<a id="society-preferences"></a>

# Society 환경 설정

데스크톱 환경설정은 좌측 카테고리와 우측 상세 내용으로 구성한다. macOS 글로벌 메뉴 바의 앱 메뉴
Preferences… 및 ⌘+,로 열며, 같은 창을 재사용한다. Escape·⌘W·창 닫기로 숨긴다.
File·Edit·Window·Help는 확장을 위한 빈 메뉴 구조이다. 환경설정과 종료만 연결한다.
계정 드라이브·연결 관련 기존 설정은 모바일 Preferences 시트에 유지한다. Environment는 별도의 [기기·앱 관리 페이지](Environment.md)이다.

데스크톱 상단의 **Preferences…** 또는 **⌘+,**(macOS), **Ctrl+,**(Windows/Linux)로 독립 LVRS 설정 창을 연다. 좁은 창에서는 설정 아이콘을 표시하며 Devices의 **Preferences…**도 같은 창을 연다. 창은 최초 요청 때 생성하고 이후에는 기존 창을 활성화한다. Escape, OS 창 닫기로 숨기며 메인 창을 닫으면 함께 닫는다.

<a id="society-drive"></a>

## Society 드라이브

좌측 Society drive 카테고리의 우측에서 현재 위치를 확인하고, 기존 드라이브 루트 폴더를 직접 입력하거나 Choose folder…로 선택한 뒤 Apply로 적용한다. 선택 취소는 현재 드라이브를 변경하지 않는다. 저장은 기존 `DriveController::openContainer`와 SDK `SharedStorage::setDefaultContainer`를 사용한다. 잘못된 폴더는 기존 연결과 저장 위치를 유지하며 오류를 표시한다. 새 드라이브 생성, 파일 이동·삭제, 계정에 등록된 호스트 위치 변경은 수행하지 않는다. 일반 Society 루트의 9개 폴더를 직접 사용한다. 레거시 이미지 선택은 이전·복구 호환 경로이다. 공유 위치는 Dreamscapes의 기본 연결에도 사용되며, 이미 실행 중인 다른 앱을 강제로 전환하지 않는다.

Society의 기존 시작 정책은 유지한다. 로그인된 계정에 등록된 호스트 디스크가 있으면 재시작 시 해당 계정 디스크를 우선 복원하며, 기본 드라이브 복원은 저장된 Society 폴더와 컨테이너 UUID를 검증한다. 이 화면은 계정에 등록된 호스트 디스크를 교체하는 기능이 아니다.

모바일 Preferences는 `PreferencesContent`를 LVRS 시트로 사용하여 계정의 컨테이너 드라이브 위치, 이동한 폴더 연결, 연결 상태와 **Devices…**를 제공한다. 호스트·클라이언트 역할 선택 항목은 표시하지 않는다.

기기 역할은 플랫폼으로 고정된다.

- 플랫폼: macOS, Windows, Linux 데스크톱 및 NAS의 SocietyDaemon; 역할: 호스트
- 플랫폼: iOS, Android; 역할: 클라이언트

`NetworkDriveController.mode`는 읽기 전용 상수이며 런타임 변경 API가 없다. 서버 연결·연결 해제·로그아웃·컨테이너 변경도 이 값을 바꾸지 않는다. Devices는 현재 기기의 역할을 설명하고 서버 연결 버튼 하나만 제공한다. 데스크톱은 유효한 컨테이너와 인증된 연결이 준비되면 호스팅하며, 모바일에서는 호스팅 옵션을 전달해도 파일 서버를 열지 않는다.

서버 설정에는 주소만 저장한다. 이전 버전이 저장한 `host` 값은 복원 시 제거하고 주소와 로그인 세션은 유지한다. 기기 역할과 컨테이너의 기본 호스트는 서로 다른 개념이다. 기존 미러의 기본 호스트 연결·자동 선출·데이터 보존 정책은 유지하며, 다른 기본 호스트에 연결된 데스크톱도 기기 역할은 Host이다.

`Society.NetworkDrive`는 데스크톱 기본 호스팅, 읽기 전용 역할, 연결 해제 시 다운로드 보존을 검사한다. `Society.ClientOnlyNetwork`는 모바일로 별도 컴파일하여 역할 고정, 레거시 호스트 설정 무시, 호스팅 옵션 차단과 LVRS 화면의 선택 항목 제거를 검사한다. `Society.Account`는 데스크톱의 레거시 클라이언트 설정 복원을, `Society.Pairing`은 여러 기기의 페어링을 검사한다. 한 프로세스 안의 여러 기기 통합 검사는 생성 시 역할이 고정된 `MobileNetworkDevice` fixture를 사용한다. 제품의 기본 생성자는 항상 빌드 플랫폼을 따른다.

`Society.Drive`의 `preferencesDriveLocationAndWindowLifecycle`는 카테고리/상세 영역, 위치 적용·공유 저장, 잘못된 경로에서 기존 연결 보존, 창 재사용, 크기 변경, 키보드 닫기·재열기, Devices 왕복을 검사한다. 이 창은 로그인이나 네트워크 연결 없이 열 수 있다.

```sh
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure -R 'Society\.(NetworkDrive|ClientOnlyNetwork|Account|Pairing|Drive|Daemon)$'
cmake --build build --target Society_qmllint
```

실제 모바일 기기 실행과 외부 서버 배포 검증은 데스크톱의 정책·통합 검사와 별도이다. 연결 및 공개 범위의 상세 계약은 [NetworkDrive.md](NetworkDrive.md)를 따른다.

## Society 업데이트 확인

Society 자체 업데이트는 [Society가 직접 관리하는 증분 업데이트 계약](AppsMainWindow.md#society가-직접-관리하는-앱-설치와-업데이트)을 따른다. 현재 `SocietyUpdateController`는 앱 트리 변경분을 별도 위치에 준비하지만 실제 적용은 비활성화되어 있으므로 자체 업데이트는 미완료이다. 아래의 패키지 다운로드와 검사는 과거 구현·검증 기록이며 현재 확정된 업데이트 방식이 아니다.

2026-11-30 당시 macOS 데스크톱 환경설정의 LVUI **Software update** 영역에서 **Check for updates**를
누르면 현재 Society 버전과 플랫폼을 로그인된 기기 세션으로 `accountUpdates` 채널에
전달한다. 중복 요청은 시작하지 않으며 로그인 필요, 미게시 및 통신 실패를 구분한다.
새 버전이 있으면 **Download update**로 패키지를 명시적으로 요청할 수 있다. 크기와
SHA-256, 제품·버전, Apple 설치 패키지의 서명과 시스템 정책을 검증한 파일의 위치를
보여 준다. 취소·실패·검증되지 않은 패키지는 준비 성공으로 표시하지 않는다.

다운로드는 설치 완료가 아니다. 현재 Society와 Daemon 등 세 앱의 종료와 재실행 차단,
영속적 복구 및 롤백을 보장하는 독립 설치 코디네이터가 없으므로 자동 설치는 제공하지
않는다. 당시 서버 소스 카탈로그에는 Society 릴리스가 없었으며, 이 기능만으로 패키지가
게시되거나 서버가 배포되지는 않았다. Windows, Linux 및 모바일 통합도 당시 제공하지
않는다. 상태 디자인은 Figma의 [확인 전](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1335-87),
[업데이트 발견](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1335-94),
[진행 중](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1335-104)에 기록한다.

`Society.Update`, `Society.UpdateFeed`, `Society.NativePreferencesUpdateView`와
`Society.PreferencesUpdates`는 가짜 피드와 루프백 계정 서비스에서 확인 요청, 세션,
중복 방지, 취소, LVUI 표시와 환경설정 연결을 검사했다. 실제 서비스·설치기·앱을
실행한 검증은 아니다.

---
수정: Codex (OpenAI Codex) · 2026-12-09 21:21 KST · 자체 증분 업데이트 원칙과 기존 패키지 경로의 이력 구분

## 작성·변경 기록

- 변경: Codex | 2026-12-09T21:21:00+09:00 | 자체 업데이트의 앱 트리 준비와 실제 적용 미완료 상태 명시
