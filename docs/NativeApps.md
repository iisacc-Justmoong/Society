# Apps 네이티브 화면과 설치

현재 데스크톱 진입점은 [Society 0.1.0 Apps 메인 윈도우 계약](AppsMainWindow.md)을 따른다. 아래 설명은 이전 1.0 탐색 셸과 그 안의 Apps 구현에 관한 기록이며, 현재 창에 Web apps·Extension·Elements 또는 이전 셸이 표시된다는 뜻이 아니다.

Society 내 앱 설치와 업데이트의 확정 요구사항은 [Society 직접 관리 계약](AppsMainWindow.md#society가-직접-관리하는-앱-설치와-업데이트)이다. 아래의 시스템 패키지 엔진 사용은 기존 구현 이력이며 이 요구사항을 충족한 것으로 보지 않는다.

데스크톱 상단 Apps는 Figma의 [All apps·Dreamscapes 선택](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=169-2431), [My apps](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1134-471), [All apps·Congregation 선택](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1132-18076), [Web apps](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1134-538), [Extension](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1134-404), [Elements](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1257-1204)를 기준으로 LVUI와 iiGUI에서 구성한다. 호스트는 입력과 그리기 명령을 전달하고 `NativeAppsViewModel`이 선택, 검색, 컬렉션, 상세와 진행 표시를 관리한다. 사이드바·카탈로그·상세를 분리하고 작은 화면에서는 컬렉션 탐색과 본문을 스크롤할 수 있다. `LegacyNavigationBridge`는 Apps가 표시되는 동안 데이터 공급자인 기존 Environment 객체를 유지하되 화면과 입력을 숨기고, Apps를 벗어나면 복원한다. 비동기 로더가 늦게 표시되는 경우에도 두 화면이 겹치지 않도록 한다.

All apps는 기존 `EnvironmentAppsModel`이 관찰한 이 기기의 다른 앱과 게시된 배포 동작을 표시한다. 디자인용 예시 제품은 설치나 배포 동작이 확인되지 않으면 표시하지 않는다. My apps는 계정 전체의 소유권이 아니라 이 기기에서 관찰한 설치 항목이다. Web apps는 기존 환경의 계정 및 사용자 HTTPS 바로가기를 읽어 연다. 카드를 선택하면 공급자가 제공한 상세가 열리고 Close로 목록으로 돌아간다. 선택한 항목이 검색 결과에서 사라지면 상세를 닫는다. 새 바로가기 추가 화면은 아직 이 네이티브 뷰에 연결되지 않았다. Extension과 Elements에는 각각의 빈 상태와 연결된 공급자가 없다는 사실을 표시한다. 업데이트 확인, 자동 업데이트, 기기 전환, 제거와 저장소 접근 설정은 아직 연결되지 않았다.

앱 및 웹 앱 이미지는 Figma에서 추출한 원본을 `resources/apps/`에 보관해 번들에 포함한다. 공급자의 앱 ID 또는 `iconKey`가 이 번들에 포함된 이름과 일치할 때만 이미지를 사용하고, 일치하지 않으면 LVUI 기본 아이콘을 표시한다. 이 키는 파일 경로나 URL을 열 수 있는 권한을 제공하지 않는다. 카드에는 모서리가 둥근 이미지와 하나의 선택 강조를 사용한다.

Apple Silicon macOS에서 미설치 Congregation 또는 Dreamscapes의 Install은 패키지 정보를 `resources/distribution/macos-arm64.json`의 검증된 항목에서 받는다. iiNetwork로 허용된 HTTPS 주소에서 크기가 제한된 파일을 받고, 저장된 파일을 다시 읽어 정확한 크기와 SHA-256을 검사한다. iiUpdateManager의 설치기 검증에 제품·버전·서명 및 시스템 정책 확인을 맡긴 다음, 자동 설치 정책과 기존 앱 유무를 확인하고 Society가 시스템 패키지 작업을 직접 관리한다. macOS 관리자 인증은 필요하지만 별도의 설치기 마법사는 열지 않는다. 해당 조건을 통과하지 못하면 다음 단계를 실행하지 않는다. 설치된 동일 버전 SDK가 최신 공개 패키지 식별자보다 오래되었을 수 있으므로 빌드는 Workspace의 현재 `SDK/iiUpdateManager/Native` 소스를 사용한다.

시스템 패키지 작업이 성공하고 알려진 번들의 실행 파일이 관찰된 경우에만 설치 성공이다. 설치 판별은 현재 `/Applications`와 사용자의 `Applications`에서 알려진 번들 경로를 관찰하는 범위이다. 임시 패키지는 작업이 종료된 뒤 정리한다. 이미 설치된 앱은 Open을 유지하며 이전 환경 화면의 별도 설치 파일 항목은 기존 브라우저 다운로드 경로를 사용한다. 실행 중 앱의 업데이트·롤백에는 아직 독립 설치 조정자가 없고 이 첫 설치 경로는 이를 대신하지 않는다.

현재 Apps 메인 창의 Windows Store 경로는 공동 게시 조건을 만족한 제품에 상세 페이지를 열고 Windows의 패키지 관찰로 설치 여부를 확인한다. 두 Store 항목은 현재 미게시이며 Windows에서 Society가 제품 디렉터리를 직접 설치·증분 업데이트하는 제공자는 아직 없다. 자세한 현재 상태는 [Apps 메인 윈도우 계약](AppsMainWindow.md#2026-12-14-windows-store-연결과-직접-관리-경계)을 따른다. 카탈로그 또는 Store 링크는 라이선스 소유를 증명하지 않는다.

`Society.NativeAppsViewModel`, `Society.NativeAppsView`, `Society.NativeAppsSurface`, `Society.InstallRelease`, `Society.InstallArtifact`, `Society.InstallWorkflow`, `Society.InstallPackageIdentity`는 화면 상태와 레이아웃, 기존 셸·공급자 연결, 배포 정보, 저장본 검증, 단계별 실패 차단과 SDK의 공개 패키지 식별자 규칙을 자동 검사한다. `Society.ManagedPackageInstall`, `Society.ManagedPackageScript`, `Society.ManagedPackagePolicy`는 가짜 실행기와 로컬 파일로 앱 관리 설치의 인자·무결성·구성 제한을 검사한다. 2026-12-06의 패키지와 설치 검증 범위는 [Apps 메인 윈도우 계약](AppsMainWindow.md)을 따른다. 새 앱 관리 경로에서 실제 관리자 인증과 설치를 수행한 검증은 아직 없다. 2026-11-29 macOS Apple Silicon에서 iiSDKBuilder 앱 트리 빌드와 관련 회귀 검사 27개가 통과했다. 별도의 전체 테스트 대상 빌드는 기존 `SocietyModelCatalogTests`의 `MergeModelCatalog.cpp`에서 iiSocietyContainer 통합 헤더가 `ModelStore` 선언을 제공하지 않아 중단되었다.

---
수정: Codex (OpenAI Codex) · 2026-12-09 21:21 KST · 설치기 기반 구현 이력과 확정 앱 관리 계약 구분

## 작성·변경 기록

- 변경: Codex | 2026-12-09T21:21:00+09:00 | 이전 설치기 기반 구현을 확정 계약의 완료로 해석하지 않도록 명시

---
수정: Codex (GPT-6) · 2026-12-14 13:25 KST · 현재 Windows Store 연결과 직접 관리 미완료 상태 정정

## 작성·변경 기록

- 변경: Codex | 2026-12-14T13:25:04+09:00 | 이전 Windows 경로 설명을 현재 메인 창과 분리된 직접 관리 경계에 맞춤.
