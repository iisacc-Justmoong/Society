# Society 에이전트 진입점

현재 프로젝트의 작업 지침은 [AGENTS.md](AGENTS.md)와 [Workspace 지침](../../AGENTS.md)을 따른다. 작업 전 [문서 색인](docs/agent-index.json)에서 관련 Markdown 원문과 에이전트 JSON을 확인한다.

하위 문서는 Markdown을 원본으로 유지하고 에이전트 JSON과 색인을 함께 갱신한다. Workspace의 진입 문서 투영은 Workspace 루트에서 `python3 -B Docs/SyncAgentDocuments.py Product/Society`로 동기화하고 같은 명령에 `--check`를 추가해 확인한다. 이 도구는 기존 색인에 등록된 진입 문서만 갱신한다.

## 제품 앱 관리의 확정 원칙

Society는 Adobe Creative Cloud 데스크톱 앱이 다른 Adobe 앱을 관리하듯 iisacc 제품의 검색, 설치, 실행, 업데이트, 제거와 상태 확인을 앱 안에서 관리한다. 관리 대상 앱의 업데이트는 설치된 앱의 변경분을 적용하는 증분 업데이트이며, 설치 패키지 재설치로 대체하거나 폴백하지 않는다. Society의 관리 경로에서 별도의 설치기 화면을 열거나 `.pkg`·`.msi` 등의 설치 패키지를 시스템 설치기 명령에 넘겨 실행하는 방식은 금지한다. Society 자체 업데이트에도 같은 증분 원칙을 적용한다. 독립 배포용 설치 파일과 Society를 통한 앱 관리는 구별한다. 상세 계약과 현재 구현의 미충족 사항은 [Apps 메인 윈도우 계약](docs/AppsMainWindow.md#society가-직접-관리하는-앱-설치와-업데이트)을 따른다.

Society를 포함한 각 제품의 버전·증분·교체 단위는 해당 제품의 배포 디렉터리 전체이다. Society의 macOS 배포 단위에는 Society, Daemon, Uninstaller 앱과 나머지 배포 구성요소가 모두 포함된다. 잠금·복구 기록은 교체 대상 바깥에 두고 모든 실행 구성요소를 통제한 뒤 전체 디렉터리를 원자적으로 교환한다. 공유 부모의 다른 제품과 사용자 데이터는 보존하며 기존 단일 앱 업데이트 결과를 전체 디렉터리 갱신으로 간주하지 않는다. 상세 요구사항과 구현 상태는 [Apps 창 계약](docs/AppsMainWindow.md#제품-배포-디렉터리-전체-교체-계약)을 따른다.

---
수정: Codex (OpenAI Codex) · 2026-12-09 21:21 KST · Society의 직접 관리 및 증분 업데이트 원칙 확정

수정: Codex (OpenAI Codex) · 2026-12-11 12:19 KST · 전체 제품 배포 디렉터리의 증분 교체 원칙을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-09T21:21:00+09:00 | Society가 제품 앱을 직접 관리하고 설치기 호출과 패키지 재설치 폴백을 금지하는 원칙 기록
- 변경: Codex | 2026-12-11T12:19:14+09:00 | 전체 제품 배포 디렉터리의 증분 교체 원칙을 기록한다.
