# Society 에이전트 진입점

현재 프로젝트의 작업 지침은 [AGENTS.md](AGENTS.md)와 [Workspace 지침](../../AGENTS.md)을 따른다. 작업 전 [문서 색인](docs/agent-index.json)에서 관련 Markdown 원문과 에이전트 JSON을 확인한다.

하위 문서는 Markdown을 원본으로 유지하고 에이전트 JSON과 색인을 함께 갱신한다. Workspace의 진입 문서 투영은 Workspace 루트에서 `python3 -B Docs/SyncAgentDocuments.py Product/Society`로 동기화하고 같은 명령에 `--check`를 추가해 확인한다. 이 도구는 기존 색인에 등록된 진입 문서만 갱신한다.
