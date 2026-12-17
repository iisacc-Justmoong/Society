# Society 자체 서버와 NAS 호스팅

Society는 로컬 네트워크를 포함하는 계정 기반 기기 동기화 시스템이다. 같은 계정의 Society 앱과 SocietyDaemon이 컨테이너를 교환한다. NAS, 데스크톱, 별도 서버는 동일한 호스트 역할을 수행할 수 있다. Dreamscapes 등 소비 앱은 각 기기의 동기화된 로컬 컨테이너를 사용한다.

- 배치: 같은 LAN의 기기; 연결 방법: Bonjour/NSD 자동 페어링과 직접 TLS; 컨테이너 제공자: Society 데스크톱
- 배치: NAS에 자체 호스팅; 연결 방법: NAS의 WebSocket 서버에 같은 계정으로 접속; 컨테이너 제공자: NAS의 SocietyDaemon
- 배치: 인터넷의 자체 웹서버; 연결 방법: TLS reverse proxy와 WebSocket 중계; 컨테이너 제공자: 데스크톱 또는 별도 SocietyDaemon
- 배치: 로컬·원격 혼합; 연결 방법: 인증된 서버 목록의 로컬 TLS 주소를 우선 시도하고 원격 중계로 전환; 컨테이너 제공자: 동일한 기본 호스트

NAS의 SMB/NFS 폴더만 지정하는 것이 이 프로토콜의 서버를 만드는 것은 아니다. 지원 OS와 CPU용 SocietyDaemon 및 SDK 런타임을 NAS에 배치하여 컨테이너 소유 프로세스를 실행한다. 동일 컨테이너를 여러 호스트 프로세스가 공유 마운트해 동시에 소유하지 않는다. 일반 웹사이트도 Society WebSocket 프로토콜 구현 없이는 연결 대상이 아니다.

## 앱에서 연결

1. 호스트와 다른 기기에서 같은 iisacc 계정으로 로그인한다. 계정에 등록된 기본 호스트가 선택한 `.societycontainer`의 원본과 확정 권한을 갖는다.
2. LAN에서는 같은 계정의 기기를 자동 발견한다. 계정 서비스가 관리형 중계 주소를 제공하면 인터넷 경로도 자동으로 연결하므로 접근자가 주소나 별도 코드를 입력할 필요가 없다.
3. 다른 데스크톱의 기존 파일은 최초 동기화에서 보존·병합하고 충돌은 사본으로 남긴다. 이후 변경과 삭제는 주 호스트를 통해 다른 기기에 전달한다.
4. 호스트가 오프라인이면 기기의 로컬 파일을 유지하고 다시 연결한 뒤 동기화한다. 자동 연결은 기존 일시 중지와 재개 제어를 따른다.

클라이언트 전용 기기도 계정 확인 후 관리형 중계를 자동 탐색한다. 이전에 저장된 페어링 증명에 중계 주소가 없더라도 계정 응답을 다시 확인하며, OS가 백그라운드 실행을 중지하면 전경 복귀 시 탐색을 재개한다. 최초 호스트 등록에는 실제 동기화를 소유한 컨테이너와 선택된 경로가 일치해야 한다. 현재 선택이 없으면 소유자가 사용 중인 기억된 경로를 확인하며, 빈 경로를 기본 컨테이너 열기 요청으로 취급하지 않는다.

위 자동 탐색은 Society 제품의 네트워크 컨트롤러 경로이다. 다른 앱이
독립적으로 사용하는 iiSocietyHelper `Client`의 후속 소스도 계정이 안내한
기기 바인딩 중계를 자동으로 선택하며, LAN을 우선하고 경로 전환 시 결과가
불확실한 쓰기를 재전송하지 않는다. 같은 기기의 여러 비호스트 세션은 갱신된
중계 서버가 필요하다. 두 경로의 구현과 시험은 구분하며 자세한 범위는
[독립 Client의 관리형 중계 범위](../../../SDK/iiSocietyHelper/docs/Client.md#독립-client의-관리형-중계-범위)를 따른다.

이 독립 Client와 중계의 동시 세션 수정은 운영 중계와 설치된 앱에 아직 적용되지
않았다. 아래에 기록된 이전 개발 번들과 실기기 시험은 이 후속 수정 전의 별도
산출물에 대한 기록이다. SDK의 macOS 회귀 및 iOS·Windows 교차 빌드 결과는
[라이브러리와 시험 증거](../../../SDK/iiSocietyHelper/build/managed-direct-clients-final-evidence-20261216.json)에
기록한다.

후속 SDK를 지정한 별도의 macOS Society·Daemon·Uninstaller 0.1.8 개발
빌드는 성공했다. Society와 Daemon에 포함된 Helper·웹서버·FileTree의 코드
영역은 선택한 SDK와 각각 일치하고 세 앱의 ad-hoc 서명 검사도 통과했다.
기존 제품 시험 실행 파일이 이 SDK를 실제로 불러온 격리 회귀에서는 합성 계정의
세 데스크톱 동기화와 클라이언트 관리형 중계 접근이 통과했다. 시험 저장소는
정리되었다. 이는 새 앱 번들의 실행이나 공증·설치·배포, 실제 기기 검증이
아니다. [제품 빌드 대조](../build/managed-direct-clients-product-macos-evidence-20261216.json)와
[격리 회귀 증거](../build/managed-direct-clients-product-regression-evidence-20261216.json)를 보존한다.

그 뒤 독립 Helper는 빌린 계정 객체가 먼저 소멸할 때 호스트 파일 요청과 연결을
정리하고 복제 파일을 보존하도록 수정되었다. macOS 자동 회귀와 iOS·Windows
교차 빌드가 통과했고, 기존 제품 시험 실행 파일도 새 Helper를 로드하여 합성
계정 동기화와 중계 접근을 통과했다. 위 0.1.8 개발 번들에 포함된 Helper의 코드
영역은 이 새 Helper와 다르므로 해당 번들에 이 후속 수정이 들어 있다고 보지
않는다. 설치본·운영 서비스·실기기에 적용한 결과도 아니다.
[후속 SDK 검증](../../../SDK/iiSocietyHelper/build/account-lifetime-final-evidence-20261216.json)과
[제품 회귀](../build/account-lifetime-product-regression-evidence-20261216.json)를 보존한다.

이후 최신 Helper와 웹서버를 지정한 별도의 macOS Society·Daemon·Uninstaller
0.1.8 개발 빌드가 성공했다. Society와 Daemon에 포함된 Helper·웹서버·FileTree의
코드 영역과 SDK UUID가 선택한 라이브러리와 일치하고 세 번들의 ad-hoc 서명 검사도
통과했다. 새 번들은 실행·설치·공증·배포하지 않았다. [빌드와 코드 대조](../build/account-lifetime-product-macos-evidence-20261216.json)를 보존한다.

추가 정적 확인에서 정적 iiNetwork 구성에만 적용하는 HTTP 바인딩 검사를 이번
공유 라이브러리 구성에 잘못 적용해 실패한 기록을 보존한다. 공유 구성에 맞춘
대조에서는 Society와 Daemon의 웹서버가 각각 네트워크 심볼 46개를 선택한
`libiiNetwork`에서 참조하고, 번들의 iiNetwork·iiJson 코드와 SDK UUID가 선택한
라이브러리와 일치했다. 주 앱의 별도 `ii::network::Http` 참조는
`libiiMultimodalAgent`에 묶여 있다. 추가 정적 대조에서 이 라이브러리와 번들의
`iiNetwork`는 각각 같은 이름의 `Http` 외부 코드 심볼 15개를 정의하며,
`libiiMultimodalAgent`의 직접 의존성 목록에는 iiNetwork가 없었다. 심볼 이름이
같아도 두 구현의 동등성이나 객체의 라이브러리 간 전달 여부는 증명되지 않는다.
이는 실행 중인 프로세스의 로더나 실제 통신 검증이 아니다.
[공유 구성 대조](../build/account-lifetime-product-macos-shared-network-evidence-20261216.json)와
[HTTP 정의 정적 대조](../build/account-lifetime-product-macos-http-provider-evidence-20261216.json)를 따른다.

원격 파일의 목록·정보·각 데이터 조각 요청은 전송과 호스트의 비동기 작업을 포함해 각각 최대 5분을 기다린다. 호스트 작업 자체의 120초 제한과 네트워크 왕복에 여유를 두기 위한 경계이며 전체 다운로드 시간의 제한은 아니다. 호스트가 `pending`을 응답하는 동안에는 같은 요청 토큰으로 재조회한다. 기한이 지나면 `host_request_timeout`을 반환한다. 요청의 완료·실패 또는 연결 초기화 시 타이머를 취소하며, 초기화 이전 전송에서 늦게 도착한 응답은 새 요청에 사용하지 않는다.

기존 수동 서버 설정의 주소는 암호화 그룹 저장소의 세션 바인딩에 포함된다. 역할은 저장하지 않으며 이전 버전의 호스트 선택값은 복원 시 제거한다. 같은 로그인 세션을 복원한 GUI와 데몬이 설정을 공유한다. 로그아웃·계정 교체 시 연결을 정리하고 설정도 제거한다. 주소만 바꾸는 기존 C++ `setRelayUrl()`는 자동으로 자격증명을 전송하지 않으며, 앱의 명시적 `configureServer()`가 저장과 연결을 수행한다.

## 계정이 안내하는 인터넷 중계

운영자는 iisacc 계정 서비스와 같은 HTTPS 도메인 또는 그 하위 도메인의 WSS 경로를 준비하고, 계정 백엔드의 `SOCIETY_RELAY_ENDPOINT`에 해당 주소를 설정한다. 사용자는 이 값을 입력하지 않는다. 관리형 중계는 계정 세션에 연결된 실제 기기를 확인하는 모드로 실행해야 한다.

온라인으로 검증한 계정의 중계 안내가 일시적으로 실패하면 기존 LAN 증명을 유지하면서 60초 뒤 재시도한다. 정상 응답은 15분마다 갱신하여 운영자가 주소를 추가·변경·해제한 내용을 반영한다. 동기화 실행이 중지되거나 로그아웃하면 주기적 확인을 중단한다.

데몬은 복원된 계정으로 관리형 중계를 사용하기 전에 서버에서 세션을 확인한다. 이 과정에서 데몬 자신이 암호화하여 저장한 세션 기록은 다시 읽기 위한 외부 변경으로 취급하지 않는다. 다른 프로세스의 세션 교체와 로그아웃은 계속 감지하여 기존 연결을 정리한다.

중계가 기기 세션의 계정 검증에 실패하면 해당 연결을 닫는다. 관리형 피어는 세션이 검증되기 전까지 접근하지 않으며, 1초에서 최대 30초까지 늘리는 간격으로 다시 연결한다. 일시적인 계정 서비스 장애와 무효·취소된 세션은 같은 오류로 전달되므로 세션이 계속 무효이면 실행 중에는 계속 재시도하고, 로그아웃이나 동기화 중지 시 멈춘다. 이는 위의 중계 주소 안내 갱신과 별도이다.

```sh
ii-server-relay --device-bound --address 127.0.0.1 --port 9443 \
  --session-url https://iisacc.com/Account/GraphQL
```

TLS reverse proxy는 안내된 경로의 WebSocket을 중계 리스너로 전달한다. proxy가 컨테이너에서 실행된다면 중계와 같은 네트워크 네임스페이스 또는 명시적으로 보호된 사설 경로가 필요하다. 중계는 파일을 저장하지 않지만 전송 내용을 볼 수 있으므로 종단 간 암호화가 아니다. 계정 서비스 저장소에는 이 경로를 선택할 수 있는 [Caddy 구성](../../../Service/iisacc.com/docs/RAILS_REDIS.md)이 준비되어 있다. 운영 계정 서비스에는 관리형 중계가 배치되어 있다. 서로 다른 인터넷망의 실기기 전송 결과와 경로 계측의 한계는 아래 검증 기록에 구분한다.

2026-12-17 사용자는 서로 다른 인터넷망의 동기화에 현재의 구간별 TLS 중계를
허용하기로 했다. 이 선택은 중계 운영자가 전송 내용을 볼 수 있다는 위의 범위를
포함한다. 사용자는 기존과 같이 iisacc 계정만 사용한다.

ARM64 Linux의 격리 환경에서는 중계와 의존 모듈을 빌드하고 네트워크 회귀 13개를 통과했다. 후보 이미지의 TLS 웹소켓 상태 검사와 신뢰하지 않는 인증서의 거부도 합성 인증서로 확인했다. 이 결과는 실제 계정 인증이나 운영 환경 배치를 검증한 것은 아니다.

## 서버 배치

`iiWebServer`의 `ii-server-relay`는 계정 검증과 호스트 목록·WebSocket 중계를 담당한다. SocietyDaemon은 컨테이너와 실제 동기화를 담당한다. 두 프로세스를 같은 호스트에서 실행하거나 분리할 수 있으며 전송은 iiNetwork와 기존 SDK를 사용한다. 아래 명령은 기존 수동 서버 설정을 위한 호환 예이다. 계정이 자동 안내하는 중계는 위의 기기 바인딩 모드가 필요하다.

```sh
ii-server-relay --address 127.0.0.1 --port 9443 \
  --session-url https://iisacc.com/Account/GraphQL
```

외부 웹서버의 `/society`를 이 loopback 포트에 연결한다. [nginx WebSocket 공식 설정](https://nginx.org/en/docs/http/websocket.html)에 따라 기존 TLS 가상 서버에 다음 location을 추가한다.

```nginx
location /society {
    proxy_pass http://127.0.0.1:9443;
    proxy_http_version 1.1;
    proxy_set_header Upgrade $http_upgrade;
    proxy_set_header Connection "upgrade";
    proxy_read_timeout 120s;
}
```

reverse proxy를 사용하지 않으면 `ii-server-relay --address 0.0.0.0 --certificate /path/fullchain.pem --key /path/privkey.pem`으로 직접 TLS를 제공한다. 외부 접속 가능한 DNS·TLS·방화벽 경로는 운영자가 제공한다. 사설 NAS가 인터넷에서 직접 도달하지 않으면 접근 가능한 자체 서버를 중계로 배치하고 NAS와 클라이언트가 그 서버로 외향 연결한다. LAN 검색은 라우터나 NAT를 넘지 않으며, 관리형 인터넷 중계 주소는 계정 서비스가 별도로 안내한다.

## NAS에서 화면 없이 실행

NAS의 로컬 파일시스템에 컨테이너를 준비한다. 다음은 설치 경로를 PATH에 추가한 환경의 예이다.

```sh
iiSocietyContainerDriveTool create /srv/society/Society.societycontainer
SocietyDaemon --sync --container /srv/society/Society.societycontainer \
  --directory /srv/society/Society.societycontainer/.society-runtime/helpers/v1 \
  --server wss://nas.example.com/society \
  --login-file /etc/society/login.json \
  --status-file /srv/society/Society.societycontainer/.society-runtime/status.json
```

`login.json`은 `email`, `password` 문자열을 가진 JSON이며 실행 계정만 읽고 쓸 수 있는 모드 `0600`으로 둔다. 프로그램은 심볼릭 링크·그룹/다른 사용자 권한·16 KiB 초과 파일을 거부한다. 비밀번호를 명령행 인자나 로그에 넣지 않는다. 이 명시적 headless 경로는 파일을 읽어 매 실행마다 로그인하고 인증 정보를 메모리에만 유지한다. OS 보안 저장소에 로그인된 데스크톱에서는 `--login-file`을 생략하여 기존 세션을 복원한다. 메일 코드가 요구되는 계정은 상태 파일의 `codeRequired`로 구분하며 로그인된 앱의 세션을 먼저 준비해야 한다.

데몬 시작 시와 계정 세션 준비 시 모두 지정된 파일 경로 자체의 심볼릭 링크 여부를
검사한다. `Society.DaemonHeadless`의 잘못된 설정 테스트는 Unix에서 링크된 로그인 파일을 거부한다.

데스크톱·NAS 데몬은 `--host` 유무와 관계없이 호스트 역할이다. 기존 배포 스크립트의 `--host`는 호환성을 위해 계속 허용한다. `--container`는 기존 `.societycontainer`를 요구하며 앱이 마지막으로 선택한 컨테이너를 쓸 때는 생략한다. 계정에 등록된 기본 호스트 기기와 컨테이너 UUID가 이 데몬의 기기·패키지와 일치해야 하며, 파일 기반 로그인 자체가 호스트 등록을 대신하지 않는다. `--directory`와 `--status-file`은 선택한 컨테이너의 `.society-runtime` 안에 둔다. 프로세스 감시는 운영체제의 기존 서비스 관리자를 사용한다. 예제의 전용 실행 계정, 설치 경로와 컨테이너 권한을 실제 배치에 맞춘다. 예제 systemd 단위 파일은 [deploy/self-hosted](../deploy/self-hosted/)에 있다.

호스트에서 `SOCIETY_HOST_CERTIFICATE`와 `SOCIETY_HOST_KEY`를 함께 지정하면 서버 경로에서도 직접 로컬 TLS 리스너를 제공한다. 클라이언트는 인증된 서버 목록의 인증서 지문과 대조하며 연결 실패 시 원격 중계를 사용한다. 이 설정이 없으면 원격 중계만 사용한다. [Qt WebSocket 문서](https://doc.qt.io/qt-6.8/qwebsocket.html)를 따른다.

## 인증과 동기화 경계

계정 이름을 입력하는 것만으로 권한을 얻지 않는다. 설정한 서버가 신뢰하는 계정 authority에 현재 세션을 검증하여 얻은 subject로 호스트 목록과 요청을 격리한다. 세션 쿠키는 설정한 신뢰 서버로 전달되므로 사용자가 운영하거나 신뢰하는 서버를 지정해야 한다. 서버 운영자는 전달되는 파일을 볼 수 있다. 이는 TLS 연결이며 종단 간 암호화 저장소는 아니다.

외부 연결에는 `wss://`만 허용하고 숫자형 loopback의 `ws://`만 개발·내부 proxy용으로 허용한다. URL 내 사용자 정보·쿼리·fragment·0번 포트는 거부하며 인증서 오류를 무시하지 않는다. 서버에서 인증된 account subject와 현재 계정이 다르면 동기화와 컨테이너 요청을 거부한다. 수동 서버용 scope는 계정 origin·subject에서 계산한다. 관리형 자동 중계의 주소는 현재 계정에 바인딩된 유효한 페어링 응답에서만 수락한다.

컨테이너 UUID, 최초 미러 전 원본 보존, 해시·매니페스트 우선 교환, 부분 전송 재개, 양방향 변경·삭제는 기존 iiSocietyHelper Sync 계약을 유지한다. 서버 호스트도 기본 호스트 ID를 기록하므로 LAN 방식으로 전환할 때 기존 호스트 선택을 유지한다. 이미 미러링한 클라이언트는 저장된 기본 호스트만 따른다. 최초 연결에 여러 독립 호스트가 있으면 임의로 미러하지 않고 하나의 기본 호스트가 남을 때까지 기다린다. 모바일은 모든 연결 방식에서 클라이언트이며 OS가 허용한 백그라운드 시간만 사용한다.

## 검증

이 절의 중간 빌드와 시험 기록은 작성 당시의 상태이다. 이후의 실제 iPad 연결과 다른 인터넷망 전송 결과는 아래의 2026-12-15 실기기 검증을 따른다.

`Society.Account`는 합성 계정 HTTP authority와 실제 WebSocket 중계로 LAN 탐색·LAN 증명 없이 700,000바이트 모델 복제, UUID 일치, 클라이언트 업로드, 호스트 수정, 삭제, 중계 재시작 후 재연결, 로그아웃 정리를 검사한다. 저장된 서버 설정 복원과 안전하지 않은 URL 거부도 확인한다. `Society.ClientOnlyNetwork`는 모바일 서버 입력과 호스트 제어 차단을, `Society.Daemon`은 headless 인자 검증을 포함한다. `Society.Account`는 별도 SocietyDaemon 프로세스의 파일 기반 로그인, `--host` 없는 자동 호스팅, 모델 복제와 상태 파일도 검사한다. 데몬 재시작 후 GUI 수신 검사는 개발 라이브러리 경로를 제거한 패키지 환경에서 수행하며, 외장 스토리지의 초기 Qt/QML 로딩을 포함하여 최대 30초 동안 실제 메시지 수신을 기다린다.

실제 NAS OS/CPU 패키지와 서로 다른 인터넷 회선의 물리 기기 전송은 별도 배포 검증이다. 로컬 중계 테스트 성공을 실제 기기 간 전송의 검증으로 간주하지 않는다.

2026-12-15 운영 계정 서비스에 관리형 중계 경로를 배치한 뒤 외부 HTTPS 상태 응답, 공인 TLS WebSocket 전환과 잘못된 계정 자격 증명 거부를 확인했다. 호스트의 복원된 실제 계정은 온라인 세션 검증과 자체 기록 감시 수정 후 운영 중계에 연결된 상태를 유지했다. 이 호스트는 작업 공간에서 빌드한 데몬으로, 설치된 앱의 갱신이나 재부팅 후 지속 실행을 의미하지 않는다. 당시에는 두 번째 실제 기기와의 연결·파일 교환을 확인하지 않았다. [호스트 검증 기록](../build/private-network-managed-relay-watcher-20261215/host-evidence.json)을 보존한다.

2026-12-16 08:22 KST에는 같은 작업 공간 데몬이 남긴 자격 증명 없는 상태 기록을
읽기 전용으로 확인했다. 기록은 관찰 시점에 갱신 중이었고 네트워크 소유,
로그인, 연결, 컨테이너 준비, 호스트 역할과 서버 설정이 활성이라고 보고했다.
이 자체 상태는 특정 중계 경로의 사용, 실제 파일 전송, 설치본 갱신 또는
재부팅 후 지속 실행을 증명하지 않는다. [호스트 상태 관찰](../build/host-runtime-readonly-observation-20261216.json)을 보존한다.

별도로 설치된 `/Applications/Society/Society.app` 0.1.0은 기존 작업자의 증분 적용·잠금 기능과 정확한 기준 증분이 확인되지 않아 [직접 증분 업데이트 규칙](UpdatePolicy.md)에 따라 교체하지 않았다. 같은 Mac에는 별도의 Society 관리 제품 디렉터리 0.1.10도 있다. 작업 공간 데몬의 연결 성공을 이 설치본의 갱신 완료로 간주하지 않는다.

연결된 iPad를 두 번째 기기로 준비하면서 기기용 SDK를 빌드하고 있다. 제품이 요구하는 iiSharedCanvas 0.35.39의 별도 시험 소스는 프로세스 실행 기능이 없는 iOS에서 외부 미디어 도구 호출을 `DependencyUnavailable`로 반환하도록 제한하여 컴파일했다. 이는 iOS 미디어 기능의 구현이나 Society 앱 설치·실제 기기 간 동기화의 검증을 뜻하지 않는다. 네이티브 LVUI iOS 빌드는 레거시 QML을 사용하지 않을 때 LVRS 대상을 참조하지 않는다. 이 구성에서는 QML 모듈을 추가하지 않으므로 Qt의 프로젝트 전체 QML 자동 탐색도 실행하지 않는다.

당시의 중간 빌드 기록이다. 최신 iOS 구성과 검증 범위는 아래의 iOS 클라이언트 항목을 따른다. iOS의 iiSDKBuilder 앱 트리는 Society만 선택하고 데스크톱의 Daemon·Uninstaller는 제외한다. 데스크톱은 기존 세 앱의 배포 계약을 유지한다. iOS에서 로컬 데몬의 프로세스 신원 검증은 지원하지 않는 플랫폼으로 안전하게 거부하며, 프로세스 실행 기능이 없을 때 기본 데몬 자동 실행은 작동하지 않는다. 실제 iPhoneOS SDK를 사용한 관련 소스의 컴파일 검사와 데스크톱 앱 선택 시험 9건이 통과했다. 전체 iOS 제품 빌드는 아직 완료되지 않았다. 별도 컴파일 검사에서 썸네일 작업자와 모델 선택기의 데스크톱 프로세스 의존성이 남아 있고, Qt 구성 로그에도 제외한 FFmpeg 플러그인의 누락된 대상 오류가 나타났다. iPad에는 이 시험 빌드를 설치하지 않았으며, 두 기기의 LAN·서로 다른 인터넷망 파일 교환도 검증하지 않았다. [iOS 빌드 로그](../build/ios-device-app-peer-guard-20261215.log), [썸네일 검사](../build/ios-thumbnail-compile-probe-20261215.log), [모델 선택기 검사](../build/ios-packaging-compile-probe-20261215.log)를 보존한다.

최신 코드의 macOS ARM64 iiSDKBuilder 제품 빌드는 Society·Daemon·Uninstaller 세 대상 모두 성공했고 Society 번들의 서명 검증도 통과했다. 최신 Helper를 명시한 격리 시험 빌드에서 로컬 상대 신원 및 시스템 드라이브 클라이언트 검사는 각각 준비·정리를 포함해 3건씩 통과했다. 기존 최상위 `build/`의 별도 대상 빌드는 오래된 Helper 경로를 참조해 실패했으므로 성공한 격리 빌드와 구분한다. [최신 제품 빌더 보고서](../build/iiSDKBuilder/managed-relay-ios-guard-20261215/report-before-performance-20261215.json), [신원 검사 로그](../build/society-managed-peer-test-20261215.log), [클라이언트 검사 로그](../build/society-drive-backend-test-20261215.log)를 참고한다.

`Society.DesktopPrivateNetwork`는 별도 LAN 경로가 없는 합성 클라이언트가 계정으로 관리되는 중계에서 등록된 호스트의 파일을 찾고 내려받는지 확인한다. `Society.ClientManagedRelayDiscovery`와 `Society.AccountRegistrationIsolation`은 각각 클라이언트의 중계 재탐색과 빈 호스트 선택의 저장소 접근 차단을 검사한다. 이들은 실제 공인 중계의 배치를 대신하지 않는다.

`Society.RemoteContainerAccess`는 메모리 전송으로 31초 넘게 처리 중인 호스트의 최종 목록, 같은 토큰의 재조회, 무응답 기한과 초기화 후 지연 응답을 검사한다. 수정 전에는 약 30초에 `host_request_timeout`으로 실패했고, 수정 후 데스크톱 중계·계정 격리·클라이언트 발견과 시험 준비·정리를 포함한 CTest 9건이 통과했다. 이는 긴 지연을 실제 인터넷에서 검증한 결과가 아니다. macOS ARM64 iiSDKBuilder의 Society·Daemon·Uninstaller 제품 빌드와 Society 및 관련 시험 대상의 별도 CMake 빌드는 성공했다. 전체 CMake 빌드는 기존 `tests/storage_main_view.cpp`와 `tests/native_thumbnail_binding.cpp`의 `ii::json::Value`와 `ii::core::Value` 사이 타입 불일치로 중단되었다. [제품 빌더 보고서](../build/iiSDKBuilder/remote-deadline-20261215/report.json), [관련 시험 로그](../build/society-remote-access-tests.log), [전체 빌드 실패 로그](../build/society-remote-access-build.log)를 구분해 보존한다.

2026-12-16 후속 확인에서는 현재 소스와 선택된 SDK를 사용하는 기존 `build/`의 전체 대상 증분 빌드가 성공했다. 위 실패에 등장한 두 Storage 시험도 준비·정리를 포함해 4건 모두 통과했다. 이는 클린 빌드나 설치된 앱의 갱신을 뜻하지 않는다. [현재 빌드 로그](../build/consistency-full-build-20261216.log)와 [Storage 시험 로그](../build/consistency-storage-regression-20261216.log)를 앞선 실패 기록과 구분한다. 별도의 Helper 저장소·동기화 회귀 두 건은 여전히 실패하며 세부 범위는 [동기화 검증 기록](Synchronization.md#계정-기반-데스크톱-복제의-검증-범위)에 남긴다.

헤드리스 통합 검사는 합성 계정 authority에 실제 데몬 기기의 호스트 ID와 테스트 패키지 UUID를 먼저 등록한다. 프로세스 시작 뒤 상태 파일의 `hosting`·`connected`가 준비될 때까지 최대 25초 동안 기다린 다음 별도 기기 ID의 메모리 세션 클라이언트를 연결한다. 호스트 등록 없는 세션은 제품의 인증 계약에 따라 연결을 거부하며 테스트에서 이를 우회하지 않는다.

`python3 -B tests/test_self_hosting.py`는 배포 예제의 Helper·진단 경로가 선택한 `.societycontainer/.society-runtime` 안에 있는지 검사하며, systemd가 별도의 앱 데이터 디렉터리를 만드는 설정을 거부한다. 이 정적 검사는 실제 Linux 서비스 설치·기동 검증과 구분한다.

### iOS 클라이언트와 실기기 확인 상태

iOS와 Android의 네이티브 앱은 별도 데몬 대신 계정 작업 스레드에서 클라이언트 네트워크를 소유한다. 앱이 유효한 선택 저장소를 열었을 때에만 같은 스레드의 계정과 연결한다. 이 클라이언트는 계정에 등록된 호스트와 관리형 중계를 발견하며 호스트 역할을 맡지 않는다. 빈 경로나 다른 스레드의 계정, 호스트 역할의 컨트롤러는 연결하지 않는다. iOS Society의 네이티브 Files 화면은 프로세스 안의 백엔드를 사용한다. Android 경로와 iOS 시스템 Files 확장은 이 결과만으로 완성된 것으로 간주하지 않는다.

iOS의 시스템 Files 제공자도 현재 [실제 로컬 파일을 열거하고 복사한다](../../../SDK/iiSocietyContainer/platform/apple/LocalDriveStore.swift). 반면 [복제기는 기본적으로 원격 파일의 메타데이터를 먼저 보관한다](../../../SDK/iiSocietyHelper/src/Sync/Synchronizer.cpp). 따라서 제공자를 등록하는 것만으로는 아직 내려받지 않은 원격 파일을 Files에서 열거하거나 열 수 없다. 원격 네임스페이스와 원본 요청을 파일 제공자에 연결하고 실제 기기에서 확인해야 한다.

iOS의 프로세스 내부 Files 백엔드는 기존 요청·응답과 선택 컨테이너 검증을 사용한다. 파일 시스템에 노출되지 않는 Unix socketpair의 양끝에서 운영체제가 제공하는 프로세스와 사용자 신원을 확인하며, 앱과 계정 작업자의 수명에 연결을 묶는다. 격리된 자동 검사는 구현 경계를 검증했지만 물리 기기의 원격 파일 교환을 증명하지 않는다. 계정 전환·로그아웃 시에는 기존 네트워크 소유자가 세션을 폐기한다.

iOS 실행 계약은 iiGUI가 UIKit 애플리케이션의 단일 진입점을 소유하고 Qt Core는 그 안에서 사용되는 것이다. Qt의 iOS 진입 래퍼와 iiGUI가 각각 `UIApplicationMain`을 호출하면 안 된다. 연결된 iPad의 Society 0.1.8은 계정 입력 전에 중복 진입으로 종료되었으며, 실제 기기의 크래시 기록과 빌드된 Mach-O의 진입 주소를 기준으로 이 경계를 검증한다.

서명한 iOS 앱은 공유 프레임워크의 의존 관계·식별자·서명뿐 아니라 앱 안에 중복된 Qt 런타임이 없는지도 검사한다. Qt를 쓰는 SDK 어댑터를 iOS에서 정적으로 묶은 독립 시험 앱은 iPad에서 계정 버튼과 로그인 화면까지 열렸다. 원래 설치된 Society 0.1.8은 UIKit 중복 진입으로 종료되어 당시 적용되던 직접 증분 업데이트 규칙에 따라 보존했다. 이후 사용자는 iOS·iPadOS 스토어 앱을 App Store로 갱신하도록 결정했다. 독립 시험 앱에서 발견한 App Group 경로 표기와 임시 잠금 접근 문제를 수정한 뒤, 다섯 번째 시험 앱의 실제 iPad 실행에서 저장소 준비와 공유 등록을 확인했다. 그 시점에는 계정 로그인과 실제 LAN·서로 다른 인터넷망 파일 전송을 검증하지 못했다. [원본 충돌 기록](../build/ios-ipad-society-crash-20261215.ips), [시험 앱 실행 기록](../build/ios-pairing-test-v5-runtime-20261215.log), [Qt 중복 검사](../tests/verify_ios_single_qt_runtime.py)를 구분한다.

iPad 시험 앱 로그에는 iiGUI 프레임워크와 앱 실행 파일의 `MVKBlockObserver` 중복 클래스 경고가 남는다. 시험 앱은 저장소 준비까지 실행되었지만 이 경고의 장기 실행 영향은 아직 확인하지 않았다.

macOS ARM64 격리 iiSDKBuilder 제품 빌드는 Society·Daemon·Uninstaller를 만들었고 Society의 서명 검증이 통과했다. `Society.DesktopPrivateNetwork`와 `Society.ClientManagedRelayDiscovery`는 시험 저장소와 합성 계정 authority에서 모바일 클라이언트 바인딩, 등록 호스트의 파일 접근, 데스크톱 간 복제, LAN 및 중계 발견을 검사했다. 준비와 정리를 포함한 CTest 4건이 통과했다. 이는 운영 호스트와 물리 iPad 사이의 전송 증거가 아니다. [회귀 기록](../build/mobile-replication-network-tests-20261215.log), [제품 빌드 보고서](../build/iiSDKBuilder/managed-relay-ios-guard-20261215/report-before-performance-20261215.json)를 참고한다.

추가로 격리된 패키지 앱 실행에서 Society와 별도 Helper가 시험 컨테이너를 통해 서로를 관찰했고 준비·정리를 포함한 3건이 통과했다. 시스템 LAN 탐색을 명시적으로 활성화한 검사에서는 같은 Mac의 독립 프로세스들이 실제 운영체제 탐색과 TLS를 사용했다. 데스크톱 호스트와 클라이언트의 송수신, 별도 SocietyDaemon과 클라이언트의 송수신, 잘못된 계정 증명의 기기 거부를 확인했고 각 전송 방향에 700,123바이트의 시험 데이터를 사용했다. 이 검사는 임시 계정과 저장소를 쓰며, 서로 다른 물리 기기 또는 인터넷망에서의 전송을 증명하지 않는다. [격리 앱 실행 기록](../build/isolated-packaged-app-test-20261215.log), [시스템 탐색 상세 기록](../build/society-system-discovery-detail-20261215.log)을 참고한다.


여섯 번째 격리 iPad 시험에서 사용자는 입력은 가능하지만 입력란의 글자가 타이핑에 맞춰 갱신되지 않는다고 보고했다. 기본 입력란의 텍스트 모델과 보존 그리기 캐시 사이의 갱신 누락을 수정하고 그리기 결과에 대한 자동 회귀 검사를 추가했다. 다섯 번째 시험 앱의 유휴 시간 성능 추적에서는 로컬 전달·presence·동기화 소유권이 저장소의 같은 경로를 반복 검증하는 작업이 관찰되어 중복 상위 경로와 중복 패키지 조회를 줄였다. 이 추적에는 실제 타이핑이 포함되지 않았으므로 입력 지연의 원인을 해당 추적만으로 확정하지 않는다. 수정의 iPad 체감과 실제 계정 로그인·기기 간 전송은 별도로 확인해야 한다.


일곱 번째 iPad 격리 시험 앱은 사용자가 로그인한 뒤 종료되었다. iPadOS 충돌 기록의 분류는 `CODESIGNING/Invalid Page`였지만 호출 경로와 레지스터를 대조한 결과, 하나의 실행 파일에 들어온 두 SQLite 구현의 전역 함수와 내부 할당 상태가 섞여 빈 함수 포인터를 호출했다. Qt 드라이버가 요구하는 열 메타데이터를 iiFileProvider의 동일한 번들 SQLite에서 제공하도록 수정했다. 이전 시험 앱에는 SQLite 할당자 구현이 두 개였고, 수정된 iOS 제품 실행 파일에는 하나만 있다. 새 빌드 후 검사는 이중 구현을 거부하고 SQLite 이식 소비자 검사는 실제 열 메타데이터 조회를 수행한다. 수정된 앱의 실제 계정 연결과 두 기기 전송은 별도 실기기 검증 대상이다.

위 SQLite 검사는 주 실행 파일에서 관찰할 수 있는 할당자 정의에 대한 것이며 앱에 포함된 모든 프레임워크를 합쳐 SQLite 구현이 하나라는 뜻은 아니다. 2026-12-16의 0.1.11 스토어 아카이브 정적 대조에서는 UUID가 같은 주 실행 파일의 dSYM에서 정의 하나가 보였고 네 프레임워크에도 각자의 비공개 정의가 보였다. 심볼이 제거된 실행 파일에서 정의가 보이지 않는 경우 기존 검사가 성공하던 문제를 수정했다. 이 관찰만으로 프레임워크 간 충돌이나 크래시가 발생한다고 단정할 수 없으며 [스토어 빌드 기록](SingleAppBuild.md)의 개인정보 선언·링크 검토가 남아 있다.


여덟 번째 격리 시험 앱은 앞선 시험과 별도의 App Group을 사용한다. 실제 iPad에서 같은 iisacc 계정으로 로그인한 후 앱이 유지되었고, Mac 호스트의 상태는 기기 한 대를 발견한 페어링 상태였다. 클라이언트의 mirror 준비 완료를 확인한 뒤 같은 Wi-Fi에서 iPad 시험 저장소에 넣은 파일이 Mac의 `Files/`에 도착했고, Mac에서 만든 파일을 iPad 앱의 원격 Files 화면에서 선택해 내려받았으며 두 방향 모두 SHA-256이 일치했다. 같은 서브넷의 호스트 TCP 수신 연결도 관찰했다. 이 연결의 존재만으로 각각의 파일 요청이 어떤 전송을 사용했는지 별도 계측한 것은 아니다. 그 시점에는 다른 인터넷 회선의 파일 전송을 확인 중이었다. 원래 설치된 Society는 대체하지 않았다.


같은 네트워크 전송 확인에 사용한 두 파일은 내용 해시를 다시 확인한 뒤 호스트에서 삭제했고, iPad 격리 저장소에서도 삭제가 반영되었음을 확인했다. 경로 검사 개선을 반영한 macOS 제품은 분리된 빌드에서 생성하고 데몬 서명을 검증했다. 실기기 연결을 유지하기 위해 실행 중인 호스트 데몬은 이 빌드로 교체하지 않았다.

## 2026-12-15 다른 인터넷망의 실기기 검증

이미 계정 응답에 관리형 중계 주소가 있으면 LAN 연결과 함께 즉시 중계 발견을 시작한다. 주소가 없을 때는 인증된 기본 호스트 광고가 없으면 1초, 광고가 있지만 연결이 완료되지 않았으면 10초 동안 LAN 연결을 기다린 다음 중계를 다시 찾는다. 같은 계정의 기본 호스트와 LAN 연결이 실제로 성립한 동안에는 주소가 없는 중계의 불필요한 조회를 중지하고, 연결이 끊기면 다시 시도한다. 정지·로그아웃·소멸 때 예약된 탐색도 중지한다.

사용자가 iPad의 격리 Test 8 앱을 종료한 동안 전송용 파일을 그 앱의 별도 저장소에 준비했다. USB를 분리하고 Mac과 다른 인터넷망에서 앱을 다시 연 뒤 파일이 Mac에 도착했으며, Mac의 별도 파일도 iPad에서 선택한 다음 USB를 다시 연결하여 읽은 내용의 SHA-256이 양방향 모두 일치했다. 사용자는 USB 재연결 후에도 iPad가 같은 별도 인터넷망에 있다고 확인했다. 이어진 256 KiB iPad→Mac 전송도 해시가 일치했다. 전송 전후 호스트 소켓 계측에서는 기존 LAN 소켓의 수신·송신 증가가 모두 0바이트이고 HTTPS 연결들의 수신 합계가 729,325바이트 증가했다. 이는 관리형 중계 사용과 일치하는 관찰이지만 HTTPS 합계만으로 개별 프레임의 경로를 식별한 것은 아니다. 시험 파일은 내용 해시를 확인한 뒤 Mac에서 지웠고 iPad의 시험 저장소에서도 모두 사라진 것을 확인했다.

중계 구간의 TLS는 각 연결 구간을 보호하며 종단 간 암호화가 아니다. 중계 운영자는 전송 내용에 접근할 수 있다. 원래 iPad 앱은 교체하지 않았고, 실기기 호스트는 여전히 작업 공간의 임시 데몬이므로 설치된 macOS 앱의 갱신이나 재부팅 후 지속 실행을 뜻하지 않는다.

제품의 첫 격리 회귀는 40건 중 6건이 실패하거나 시간 초과되었다. 중계 주소가 없는 증명 재사용 문제와 LAN 우선 탐색을 수정하고 기존 기대를 유지한 후 관련 회귀 42건이 모두 통과했다. 이 중 `Society.DesktopPrivateNetwork`의 `threeDesktopsSynchronizeThroughOneAccountHost`는 합성 계정과 모의 탐색을 사용해 한 호스트와 두 클라이언트가 각자의 파일을 서로 동기화하는지 확인한다. 이는 물리 기기 세 대의 검증은 아니다. 별도로 실제 운영체제 LAN 탐색을 켠 데스크톱·데몬 검사는 준비와 정리를 포함해 4건이 통과했다. 이는 등록된 전체 CTest를 전부 실행한 결과는 아니다. [첫 회귀](../build/sync-proof-reuse-regression-20261215.log), [최종 관련 회귀](../build/sync-lan-relay-priority-final-regression-20261215.log), [시스템 탐색 회귀](../build/system-discovery-lan-relay-final-20261215.log)를 구분한다.

2026-12-16 후속 소스에서는 원격 목록의 다음 페이지 요청이 거절되거나 실패하면
기존 항목과 재시도 커서를 유지하고 오류를 알린다. 다른 호스트나 경로의 항목은
이전 목록에 합치지 않는다. 이 수정은 iiSocietyHelper의 빌드와 선택 회귀로
확인했으며, 설치된 Society나 iPad 스토어 후보에 아직 반영하지 않았다. 관련 전체
회귀의 기존 실패와 시험용 라이브러리 경로는 [Helper 동기화 기록](../../../SDK/iiSocietyHelper/docs/Sync/README.md#2026-12-16-원격-목록-재시도)에 구분한다.

같은 날 최신 Helper를 별도 iiSDKBuilder 접두사에 빌드하고 그 경로를 지정한 macOS
Society·Daemon·Uninstaller 격리 제품 빌드가 성공했다. Society와 Daemon에 포함된
Helper의 `__TEXT,__text` 바이트는 선택한 Helper 산출물과 각각 직접 대조하여
일치했다. 현재 실행 중인 호스트 번들의 Helper 코드는 이 산출물과 다르다. 세
번들의 ad-hoc 서명 검증도 통과했지만, 이 빌드는 기존 후보와 같은 0.1.11 식별자를
사용한 개발 검증용으로 실행·설치·배포·공증하지 않았다. 버전 번호만으로 앞서
준비한 0.1.11 배포 이미지와 동일한 제품으로 취급하지 않는다. [빌더 보고서](../build/iiSDKBuilder/remote-browse-integration-sdkroot-20261216/report.json)와 [바이너리 대조](../build/remote-browse-product-integration-evidence-20261216.json)를 보존한다.

첫 격리 제품 빌드는 Xcode SDK의 C 헤더와 Command Line Tools SDK의 C++ 헤더가
혼합되어 컴파일에 실패했다. 재시도에서는 iiSDKCore와 Society 주 빌드에 Xcode SDK를
명시해 성공했다. 다만 세 네이티브 보조 도구의 하위 CMake 구성은 SDK 경로를 상속하지
않고 Command Line Tools SDK를 기본으로 사용했으므로, 이 결과를 모든 구성요소의
동일 SDK 빌드로 표시하지 않는다. [첫 실패 기록](../build/remote-browse-integration-builder-20261216.log)도 유지한다.

이후 소스는 보조 도구가 상위 Apple SDK·아키텍처·배포 대상을 전달받도록 수정했고,
Builder 출력별 플랫폼 표식도 분리했다. 현재 기본 `build/`의 세 도구 캐시와 별도
CMake fixture, 관련 자동 시험을 확인했다. 당시 위에서 성공한 격리 제품 빌드를 수정된
설정으로 다시 만들거나 실행하지 않았다. [빌드 플랫폼 계약](SingleAppBuild.md#apple-native-platform-isolation)에 검증 범위와 기존 출력 보존 규칙을 기록한다.

이후 수정된 설정과 최신 Helper를 선택한 새 macOS ARM64 iiSDKBuilder 제품 빌드가
성공했다. 세 보조 도구의 플랫폼 캐시와 컴파일러 헤더 경로는 모두 상위의 Xcode
SDK와 일치했다. Society와 Daemon의 Helper 코드 영역은 선택한 Helper와 바이트별로
같았고 세 앱의 ad-hoc 서명 검증도 통과했다. 이 0.1.11 개발 빌드는 실행·공증·설치·
배포하지 않았으며 운영 후보와 동일한 배포물이 아니다. [빌더 보고서](../build/iiSDKBuilder/society-sync-platform-20261216/report.json)와
[정적 대조](../build/society-sync-platform-integration-evidence-20261216.json)를 보존한다.

기존 0.1.11 공개 ZIP과 제품 이미지의 해시는 릴리스 기록과 일치한다. ZIP 안의
Society·Daemon Helper 코드 영역은 새로 선택한 Helper와 모두 달랐다. 이 비교만으로
개별 소스 변경의 유무를 증명할 수는 없으며, 기존 불변 후보를 최신 수정이 반영된
배포물로 취급하지 않는다. [배포물 대조](../build/release-candidate-helper-comparison-20261216.json)와
[카탈로그 배포 기록](../../../Service/iisacc.com/docs/PRODUCT_UPDATES.md)을 참고한다.

### 원격 목록 페이지의 출처와 재시도

원격 컨테이너의 다음 페이지는 최초 목록 요청의 호스트, 계정 범위, 컨테이너,
경로와 디렉터리 버전을 유지하고, 바로 앞 페이지에서 받은 커서만 사용한다.
다른 출처나 임의의 커서로 이어가려는 요청은 전송하지 않는다. 응답의 커서가
문자열이 아닌 경우 실패로 표시하며 마지막 유효 커서를 보존해 같은 목록을 다시
요청할 수 있다. 이전 응답과의 호환을 위해 커서 필드가 없으면 마지막 페이지로
취급한다. 연결을 초기화하면 이 페이지 상태도 지운다.

Society의 전체 증분 빌드와 원격 컨테이너 접근·다중 데스크톱 회귀는 통과했다.
후자는 합성 계정과 격리 저장소를 사용한다. 준비·정리를 포함한 CTest 4건이
통과했으며, 이전에 만든 격리 제품 빌드와 불변 0.1.11 배포 후보는 이 페이지
수정보다 앞선 산출물이다. 새 소스는 실행 중인 호스트나 설치 앱에 적용하지
않았다. [빌드 기록](../build/account-listing-binding-build-20261216.log)과
[회귀 기록](../build/account-listing-binding-regression-20261216.log)을 보존한다.

### 2026-12-16 macOS 0.1.12 로컬 후보

위 페이지 출처 수정과 선택한 최신 Helper를 포함하도록 별도 iiSDKBuilder
macOS ARM64 제품을 빌드했다. Society·Daemon·Uninstaller의 식별자와 버전,
직접 갱신 작업자 표시를 확인하고 세 앱을 Developer ID로 서명해 Apple 공증을
받았다. 서명 후 Society와 Daemon의 Helper 코드도 선택한 산출물과 바이트별로
같았다. 공개 ZIP을 별도 경로에 복원해 전체 제품 이미지와 서명·공증을 대조했다.

0.1.10 기준 `iibundle1` 증분은 59,638,535바이트이며 SHA-256은
`867138948fcc6d6e878bb7e608a9e9736ee2909d66d24c86515ff370228388ff`이다.
보존된 0.1.10 제품 사본에 증분을 적용한 결과는 SHA-256
`0e23e067db6c05abd3513a162dab769466d03640629e3ca4c7623fb0c36c0e03`인
공증된 대상 이미지와 일치했고 세 앱의 서명과 공증도 다시 확인했다. 빌더가 만든
설치 패키지는 실행하지 않았다. [빌더 보고서](../build/iiSDKBuilder/account-sync-release-012-20261216/report.json),
[후보 증거](../build/account-sync-release-evidence-012-20261216.json)와
[증분 복원 기록](../build/account-sync-prepare-delta-012-20261216.log)을 보존한다.

별도로 보존된 0.1.11 제품 이미지를 기준으로 한 0.1.12 직접 증분도 생성했다.
크기는 36,555,265바이트이고 SHA-256은
`f9e79f501b0995466f34826c6dd22c1e77161e309cbc685a808103be2816c321`이다.
해당 0.1.11 제품 사본에서 복원한 전체 이미지도 같은 0.1.12 대상과 일치했고
세 앱의 서명·공증 검증을 통과했다. 이전 0.1.11 이미지의 저장 객체는 기록된
버전·크기·해시로 읽을 수 있었다. 이 증분도 로컬 후보이며 설치본에 적용하지
않았다. [0.1.11 기준 증거](../build/account-sync-delta-011-to-012-evidence-20261216.json)를 보존한다.

이는 로컬 후보이며 버전 0.1.12의 다른 원격 배포 여부는 확인하지 않았다. 이번
작업에서 저장 객체를 올리거나 운영 카탈로그를 바꾸지 않았고 후보를 설치하거나
실행하지 않았다. 설치된 관리 제품의 세 앱이 0.1.10인 것은 확인했으나 실제
설치 디렉터리가 증분 기준과 바이트별로 같은지는 적용 직전 잠금 아래에서 따로
검증해야 한다. 실행 중인 호스트는 기존 작업 공간 데몬이다.

2026-12-16 07:52 KST에는 `/Users/ymy/Applications/iisacc/Society`를 읽기
전용으로 제품 이미지화해 보존된 0.1.10 기준과 대조했다. 크기와 SHA-256이
모두 일치했고 Society·Daemon·Uninstaller의 중첩 서명 검사가 통과했다. 세 앱의
식별자와 버전도 각각 확인했다. 이 관찰은 갱신 작업자의 잠금 없이 수행했으므로
실제 적용 직전의 기준 검증을 대신하지 않는다. 임시 이미지는 대조 후 정리했고
설치본을 종료·교체·실행하지 않았다. [설치 기준 관찰](../build/installed-baseline-observation-20261216.json)을 보존한다.
위 0.1.12 후보가 이후 동기화 수정까지 포함한다는 뜻도 아니다.

2026-12-16에 [공개 다운로드 페이지](https://iisacc.com/AllProducts/Society/Download)를
읽기 전용으로 확인했을 때 macOS 다운로드 링크의 버전은 0.1.10이었다. 이는
공개 페이지에서 확인한 링크만을 나타내며 관리형 업데이트 카탈로그 전체나
다른 경로의 릴리스 부재를 증명하지 않는다. [페이지 관찰](../build/public-download-readonly-observation-20261216.json)을 보존한다.

### 2026-12-16 목록 종류의 경계

Files 전용 목록과 전체 컨테이너 목록은 같은 호스트·경로여도 별도 목록이다.
둘 사이를 전환할 때는 이전 목록의 커서를 사용하지 않고 새 목록의 첫 페이지를
요청한다. 같은 목록의 다음 페이지는 유효한 커서로 이어 받는다. Helper는 다른
호스트·경로의 커서나 형식이 잘못된 성공 응답도 구분하며, 상세 계약은
[Helper 동기화 문서](../../../SDK/iiSocietyHelper/docs/Sync/README.md)를 따른다.

Society의 기존 `build/` 전체 CMake 증분 빌드와 원격 접근·사설 네트워크·시험
격리 검사는 준비·정리를 포함해 5건 통과했다. 별도의 두 데스크톱 합성 계정
시험은 새 iiSDKBuilder Helper 스테이징을 실제로 로드하고 Files와 컨테이너의
256개·128개 페이지 경계에서 양쪽 전환을 확인했다. 설치된 앱이나 물리 기기에서
이번 수정을 실행한 결과는 아니다. iiSDKBuilder의 `projectBuildDirectory` 앱 계획은
Society의 통합 `App/` 엔트리를 지원하지 않아 거부되었으므로 이번 Society 전체
빌드는 기존 `build/`의 CMake 빌드로 확인했다.
[제품 빌드](../build/cursor-context-product-build-20261216.log),
[자동 회귀](../build/cursor-context-product-regression-20261216.log),
[새 Helper 연결 시험](../build/cursor-context-product-new-helper-20261216.log),
[Builder 계획 결과](../build/cursor-context-product-builder-plan-20261216.log)를 보존한다.

후속 수정으로 iiSDKBuilder가 같은 루트 CMake 프로젝트의 `App/` 소스 엔트리를
기존 `build/`에서 선택된 타깃으로 빌드할 수 있게 되었다. Society·Daemon·
Uninstaller 세 타깃의 직접 빌드와 ARM64 산출물 검사가 통과했고 선택한 기존
캐시 설정은 보존했다. 첫 시도는 기존 컴파일러 캐시에 기본 검색 경로로 기록된
Sodium 헤더 경로가 Builder의 정리된 환경에서 빠져 실패했다. 재시도에는 캐시가
선택한 Sodium 패키지의 헤더 경로만 키트 환경으로 명시했다. 이 빌드는 제품
패키징·설치 프로그램·배포·앱 실행을 요청하지 않았다.
[첫 빌드 실패](../build/direct-integrated-society-builder-20261216.log),
[재시도 기록](../build/direct-integrated-society-explicit-20261216.log),
[Builder 보고서](../build/iiSDKBuilder/direct-integrated-society-explicit-20261216/report.json)를
구분해 보존한다.

후속 제품 회귀는 준비·정리를 포함해 5건 통과했다. 별도 조합 시험은 새 Helper
라이브러리의 실제 로드를 확인하고 두 데스크톱 목록 전환을 검사해 준비·정리를
포함해 3건 통과했다. 첫 직접 실행은 CTest가 정리한 시험 디렉터리를 준비하지
않아 임시 컨테이너 생성에 실패했으며 디렉터리를 격리 생성한 재실행에서 통과했다.
이 직접 제품 빌드의 캐시는 이전 Helper를 가리키므로 새 Helper가 제품 번들에
포함되었다는 증거는 아니다. [제품 회귀](../build/direct-integrated-society-final-regression-20261216.log),
[시험 준비 실패](../build/direct-integrated-society-fresh-helper-test-20261216.log),
[새 Helper 재시험](../build/direct-integrated-society-fresh-helper-test-retry-20261216.log)을
보존한다.

이후 같은 `build/`에서 `iiSocietyHelper_DIR`을 최신 Helper 스테이징으로
명시하여 Society·Daemon·Uninstaller 세 타깃을 다시 빌드했다. 컨테이너 데몬도
같은 스테이징에서 선택되었고, 나머지 확인한 캐시 설정은 유지됐다. 선택한
Helper와 Society·Daemon 번들의 Helper는 Mach-O `__TEXT,__text` 바이트가
일치하며, Society에 포함된 컨테이너 데몬도 선택한 실행 파일의 같은 영역과
일치한다. 세 번들의 `codesign --verify --strict`가 통과했다. 실행 중인
호스트 번들에 디스크상 보존된 Helper 코드 영역은 이 산출물과 다르다.
[Builder 보고서](../build/iiSDKBuilder/latest-helper-direct-20261216/report.json),
[캐시 선택 기록](../build/latest-helper-direct-cache-20261216.json)과
[코드·서명 대조](../build/latest-helper-integrated-evidence-20261216.json)를 보존한다.

세 개발 번들의 버전과 빌드는 모두 0.1.8이다. 이 빌드는 패키징·설치·배포·
실행이나 새 공증을 요청하지 않았으며 새 배포 후보가 아니다. 새 Helper를
사용하도록 다시 빌드한 시험 실행 파일로 원격 목록, LAN 대체, 계정 격리,
다중 데스크톱 복제, 클라이언트 중계 탐색 및 자원 격리를 검사한 CTest는
준비·정리를 포함해 8건 통과했다. 합성 계정으로 두 데스크톱의 기존 파일
병합과 세 데스크톱의 호스트 경유 파일 교환을 확인했다. 동적 로더 기록에서
데스크톱과 클라이언트 시험 실행 파일이 모두 선택한 새 Helper를 실제로
로드했으며 시험 디렉터리도 정리되었다. CTest는 성공했지만 최초 결과 후처리
스크립트가 상세 출력의 요약 문구를 다르게 예상해 비정상 종료했으므로, 원본
로그의 8개 결과와 로더 기록을 별도로 다시 대조했다. [시험 빌드](../build/latest-helper-test-build-20261216.log),
[CTest 원본](../build/latest-helper-account-sync-ctest-20261216.log)과
[결과 대조](../build/latest-helper-account-sync-evidence-20261216.json)를 보존한다.
이 시험은 실제 계정·기기 또는 실행 중인 호스트를 갱신한 결과가 아니다.

이후 인벤토리의 SQLite 연결 소유권을 수정한 iiSocietyContainer와 최신 Helper를
선택해 세 macOS 개발 번들을 다시 빌드했다. Society와 Daemon의 FileTree 및
Helper 코드 영역이 선택한 SDK 산출물과 일치하고 두 FileTree 모두 외부 SQLite
연결 생성 함수를 가져오지 않았다. 세 번들의 서명 검사가 통과했다. 이 번들도
버전·빌드가 0.1.8이며 패키징·설치·배포·실행이나 새 공증을 요청하지 않았다.
같은 두 SDK를 실제 로드한 시험에서 원격 목록, 다중 데스크톱 계정 복제,
클라이언트 중계 탐색 및 시험 격리는 준비·정리를 포함해 6건 통과했다. 합성
계정과 임시 컨테이너를 사용했으며 실제 기기나 실행 중인 호스트의 갱신은 아니다.
[제품 정적 대조](../build/inventory-sqlite-product-evidence-20261216.json)와
[동기화 회귀](../build/inventory-sqlite-product-ctest-evidence-20261216.json)를 보존한다.

위의 공증된 0.1.12 후보와 두 증분은 이 목록 종류 전환, Helper의 후속 수정 및
인벤토리 SQLite 연결 소유권 수정보다
먼저 만들어졌다. 이 수정이 포함된 후보로 취급하지 않으며, 반영하려면 새 제품
빌드와 서명·공증, 정확한 기준별 증분 및 배포 전 검증이 다시 필요하다.

보존된 0.1.12 후보의 Society와 Daemon에 포함된 Helper 및 FileTree 코드
영역을 현재 선택한 SDK와 각각 대조한 결과 네 영역 모두 해시가 달랐다.
후보의 Helper 해시는 기존 후보 증거와 일치했다. 서로 다른 코드 해시만으로
개별 소스 변경이나 실제 동작의 차이를 특정할 수는 없다. [후보 정적 대조](../build/candidate-012-current-sdk-comparison-20261216.json)를 보존한다.

같은 수정의 iOS 개발 번들도 수정된 컨테이너와 최신 Helper를 지정해 별도로
빌드했다. 선택한 FileTree 코드와 번들 코드가 일치하고 Helper의 원격 목록 심볼이
주 실행 파일에 존재한다. 이는 서명되지 않은 빌드의 정적 확인이며 이전 Test 8의
실기기 전송 결과를 최신 빌드의 실행 결과로 갱신하지 않는다. 기존 iPad 앱과 실행
중인 호스트는 교체하지 않았다. 개인정보 매니페스트와 스토어 배포 준비는
[iOS 빌드 기록](SingleAppBuild.md#2026-12-16-최신-sdk의-ios-개발-빌드)에 명시한다.

### 2026-12-16 직접 쓰기의 게시 결과와 개발 번들

단일 파일 쓰기가 게시된 뒤 메타데이터 등록에 실패한 경우에도 수신 경로를
반환하도록 Helper를 보완했다. Windows의 단일 쓰기는 분할 업로드와 같은 게시
핸들을 사용하므로 게시 뒤 임시 이름 정리 실패를 수신 실패로 오인하지 않는다.
해당 Windows 정리 실패의 실제 실행은 아직 검증하지 않았다. 구체적인 응답과
회귀 범위는 [Helper 동기화 기록](../../../SDK/iiSocietyHelper/docs/Sync/README.md#2026-12-16-직접-쓰기의-수신-상태와-windows-게시)을 따른다.

이 변경을 포함한 macOS 개발 번들은 Society·Daemon·Uninstaller가 모두 0.1.8이고
세 번들의 중첩 서명 검사가 통과했다. 서명은 임시 서명이다. Society와 Daemon의
Helper 코드 영역은 당시 선택한 SDK와 일치한다. 이후 Windows 전용 경로를 정리해
다시 빌드한 macOS Helper는 컴파일 객체 46개와 정규화한 링크 명령이 같았으나,
최종 코드 영역의 해시는 달랐다. 보이는 텍스트 심볼 3,910개의 주소가 모두
8바이트 이동했으며 이 관찰만으로 차이의 원인을 단정하거나 바이너리 전체가
같다고 취급하지 않는다. [제품 빌드](../build/iiSDKBuilder/write-receipt-product-macos-20261216/report.json),
[제품 정적 확인](../build/write-receipt-product-macos-evidence-20261216.json)과
[후속 객체 대조](../build/direct-publication-verification-20261216.json)를 보존한다.

그 뒤 최종 macOS Helper와 인벤토리 SQLite 수정이 포함된 Container를 명시해
Society·Daemon·Uninstaller 개발 번들을 iiSDKBuilder로 다시 빌드했다. Society와
Daemon 각각에 포함된 Helper와 FileTree의 `__TEXT,__text` 크기·해시가 선택한
SDK와 일치하며, 세 번들 모두 중첩 서명 검사를 통과했다. 번들의 버전·빌드는
0.1.8이고 서명은 임시 서명이다. 패키징·공증·설치·배포와 앱 실행은 이 빌드의
범위가 아니며, 이전 실기기 시험이나 최신 코드의 실행 검증을 뜻하지 않는다.
[빌드 입력](../resources/iiSDKBuilder/exact-final-helper-macos-20261216.json),
[Builder 보고서](../build/iiSDKBuilder/exact-final-helper-product-macos-20261216/report.json)와
[코드·서명 대조](../build/exact-final-helper-product-macos-evidence-20261216.json)를 보존한다.

기존 제품 시험 실행 파일이 위에서 선택한 당시 Helper와 Container FileTree를 실제로 로드한
상태에서 선택 자동 회귀 두 사례가 통과했다. 한 사례는 합성 계정의 세 데스크톱이
한 호스트를 경유해 파일을 교환하는지 확인했고, 다른 사례는 계정이 안내한 기기
바인딩 중계를 통해 클라이언트가 등록된 호스트 파일을 내려받는지 확인했다.
둘 다 같은 Mac의 모의 계정·임시 컨테이너·루프백 연결을 사용했으며 시험
디렉터리는 정리되었다. 이 결과는 방금 만든 앱 번들 자체의 실행, 운영 계정이나
물리 기기의 추가 시험이 아니다. [선택 회귀 증거](../build/exact-helper-product-focused-regression-20261216.json)와
[로더·시험 로그](../build/exact-helper-product-focused-regression-20261216.log)를 보존한다.

별도의 iOS 개발 번들은 선택한 사진 모듈·브리지와 Helper를 링크하고 수정된
FileTree 코드를 포함했다. 이후 Windows 전용 변경 뒤 다시 빌드한 iOS Helper는
정적 라이브러리의 48개 객체가 제품 링크에 쓰인 이전 라이브러리와 바이트 단위로
같지만 라이브러리 파일 전체 해시는 다르다. 위 개발 번들은 설치·실행하거나
배포하지 않았다. 이전 실기기 Test 8의 양방향 전송 결과는 이 후속 빌드의 실기기
검증이 아니다. 기존 0.1.12 공증 후보도 이 후속 변경보다 먼저 만들어졌다.

후속 격리 회귀에서는 합성 범위의 호스트 권한·토큰 검사가 통과했지만 루프백
TLS의 전체 복제는 초기 호스트 파일을 기다리다 시간 초과되었다. 진단 재실행은
느린 저장소 초기화로 준비 단계에서 시간 초과되어 최초 실패의 원인을 확정하지
못했다. 앞서 관찰된 다른 프로젝트의 시험 프로세스가 종료된 뒤 08:27 KST에
최종 Helper와 수정된 Container를 실제로 로드한 동일 양방향 시험은 한 번
통과했다. 이 성공은 앞선 시간 초과의 원인이나 간헐적 재발 가능성을 확정하지
않으며 실제 계정 서비스·물리 기기·인터넷 중계의 추가 검증도 아니다. 상세
시험과 이전 실기기 결과의 구분은 [Helper 동기화 기록](../../../SDK/iiSocietyHelper/docs/Sync/README.md#2026-12-16-루프백-전체-복제-재확인)을 따른다.


### 2026-12-16 계정 수명 수정 이후 iOS 개발 산출물

최신 Helper와 WebServer를 지정한 iOS 개발 번들은 컴파일 전용 빌드와 네 가지
정적 검사를 통과했다. 제품의 `NetworkDriveController`와 독립 Helper `Client`는
별개 경로이므로, 이 번들의 링크 입력이나 이전 Test 8의 실기기 결과만으로 독립
Client의 수명 수정이 제품에서 실행되었다고 판단하지 않는다. iOS 번들은 서명되지
않았고 스토어 업데이트·기기 설치·실행은 하지 않았다. 초기 패키징 정책 실패와
빌드 입력, 개인정보 매니페스트의 관찰 범위는
[iOS 빌드 기록](SingleAppBuild.md#2026-12-16-계정-수명-수정-이후-ios-개발-빌드)에 있다.


### 2026-12-16 제품 계정 탐색의 소유권과 종료

제품이 같은 계정을 공유하는 여러 네트워크 실행 단위의 중계 탐색을 독립적으로
관리하고, 계정 소멸과 동기적인 계정 교체에서 모바일 복제 잠금을 안전하게
처리하도록 수정했다. 합성 계정 회귀와 macOS·iOS·Windows 빌드의 구체적인
범위는 [동기화 기록](Synchronization.md#2026-12-16-공유-계정-탐색과-계정-수명)에 있다.

이 변경은 앞서 기록한 10:59 macOS 개발 번들과 이전 iOS 개발 번들보다 나중이다.
새 macOS 번들은 임시 서명된 개발 산출물이며 새 iOS 번들은 미서명이다. Windows
산출물도 패키징되지 않았다. 운영 중계, 실행 중인 호스트, 설치된 앱과 실기기에
이 변경을 적용하거나 재시험하지 않았다. 앞선 Test 8의 결과를 이 코드의
실기기 검증으로 취급하지 않는다.

### 2026-12-16 컨테이너 선택과 준비 상태의 순서

제품 네트워크 컨트롤러의 컨테이너 전환 중 같은 소유 스레드의 직접 알림이 다른
경로를 선택하면 그 요청을 직렬로 처리하고 마지막 요청을 따른다. 아직 적용되지
않은 전환 중 원래 경로를 다시 선택하면 전환을 취소한다. 이때 이전 복제 작업이
이미 닫혔다면 현재 선택을 기준으로 발견과 동기화를 다시 조정한다. 이미 취소된
개별 파일 요청이나 업로드를 되살리는 계약은 아니다. 새 경로를 알리기 전에 이전
미러와 준비 상태를 비워, 새 경로에 이전 컨테이너의 준비 결과가 보이지 않게 한다.

`bindClientReplication()`은 요청한 경로와 계정이 호출 반환 시 모두 일치할 때만
성공한다. 입력 조건의 거부는 컨트롤러를 바꾸지 않으며, 직접 알림을 처리하는
외부 관찰자가 경로나 계정을 바꾼 경우 그 선택을 보존하고 실패를 반환한다. 성공은
로그인이나 연결 완료를 뜻하지 않는다. 이 보조 결합은 Android 제품 경로에서
사용하고, iOS는 `BackendRuntime`이 별도의 클라이언트 컨트롤러를 소유한다.
Android 제품 빌드와 기기 실행은 이번에 확인하지 않았다.

수정 전에는 다섯 선택·계정 결합 사례가 실패했고, 모바일 복제를 닫은 뒤 원래
경로로 돌아오는 시험에서도 이전 경로를 덮어썼다. 첫 수정 뒤에는 새 경로와 이전
준비 상태가 한 알림에 함께 보이는 문제를 별도로 재현했다. 최종 코드에서는 여섯
선택 사례와 복제 재개·준비 상태 시험이 통과했다. 합성 계정의 계정 교체,
컨테이너 격리, 세 데스크톱 복제와 클라이언트 중계 탐색을 포함한 선택 회귀는
준비·정리를 포함해 CTest 10개 항목이 통과했다. 해당 시험은 임시 컨테이너와
루프백 연결을 사용하며 실제 계정 서비스나 물리 기기의 추가 실행이 아니다.
[소스·빌드·시험 증거](../build/container-readiness-evidence-20261216.json)를 보존한다.

최종 macOS 제품 빌드, iOS arm64 개발 빌드와 Windows x64 교차 빌드는 성공했다.
iOS 실행 파일에서 제품 네트워크 컨트롤러의 경로 선택 심볼이 관찰되었다. 이는
정적 증거이며 iOS 실행 파일에 독립 Android 결합 함수가 포함되었거나 기기에서
실행되었다는 뜻이 아니다. 새 수정은 운영 중계, 실행 중인 호스트 또는 설치된 앱에
적용하지 않았다. Windows 런타임 의존성과 물리 기기 실행도 확인하지 않았다.


### 2026-12-16 최신 웹서버를 불러온 제품 회귀

현재 iiWebServer 빌드의 라이브러리와 최신 iiSocietyHelper를 실제로 불러온
macOS 제품 시험에서 합성 계정과 루프백을 이용한 네 사례가 통과했다. 세
데스크톱 복제, 등록된 호스트만 찾는 클라이언트, 취소된 컨테이너 전환 뒤
모바일 복제 재개, 계정 검증기 장애 뒤 관리형 중계 복구를 각각 확인했다.
별도의 혼합 버전 웹서버 시험에서는 이전 호스트와 최신 클라이언트, 최신
호스트와 이전 클라이언트의 읽기와 동일 기기의 이전·최신 비호스트 세션을
검사했다. 이들은 실제 계정 서비스나 물리 기기의 실행이 아니다.


별도의 현재 웹서버 빌드에 등록된 독립 프로세스 회귀는 합성 계정 확인자를
통해 같은 계정의 등록 기기가 호스트 파일을 읽고, 다른 계정 또는 검증된 기기와
다른 기기 ID의 클라이언트는 읽지 못하는지 검사했다. 실패 응답은 호스트 부재와
시간 초과를 함께 나타내므로 이 결과만으로 개별 거부 원인을 확정하지 않는다.
중계와 피어는 모두 로컬 시험 프로세스이며 운영 계정 서비스나 실제 기기의
검증이 아니다.
선택 회귀 11개와 각 실행 경로는 [중계 시험 기록](../../../SDK/iiWebServer/build/mixed-version-regression-20261216.log)에
남긴다.

이전 웹서버 빌드와 현재 빌드의 객체 파일 18개는 해시가 같았으나 링크된
라이브러리의 코드 섹션 해시는 달랐다. 이 대조만으로 동작이 같거나 다르다고
판단하지 않는다. 제품 회귀의 동적 로더는 현재 라이브러리 경로를 기록했다.
[제품 회귀와 라이브러리 대조](../build/current-webserver-compatibility-evidence-20261216.json),
[혼합 버전 시험](../../../SDK/iiWebServer/build/mixed-version-final-test-20261216.log)을
보존한다. 현재 운영 중계, 실행 중인 호스트와 설치된 앱에는 이후 수정을
적용하지 않았으며, 이전 Test 8의 실기기 결과를 최신 코드의 실기기 검증으로
취급하지 않는다.


### 2026-12-16 실행 중인 호스트의 상태 관찰

19:32 KST에 임시 호스트 프로세스와 그 프로세스가 갱신한 상태 파일을 읽었다.
상태 파일은 로그인, 호스트 역할, 컨테이너 준비와 연결을 활성으로 보고했고
추가 코드 요구와 전송 진행은 비활성으로 보고했다. 이 값은 해당 시각의 자체
상태 보고이며 실제 파일 교환, 특정 중계 경로, 최신 소스의 배포나 재부팅 뒤
지속 실행을 증명하지 않는다. 호스트를 재시작하거나 기기를 조작하지 않았다.
[상태 관찰 증거](../build/host-status-observation-20261216-1931.json)를 보존한다.


## 2026-12-16 연결 선택과 종료 순서의 정합성

연결 시작과 종료 중 직접 알림이 발생하면 선택한 계정, 계정 세션과 기기,
컨테이너 경로와 식별자, 호스트, 중계 주소 및 실행 상태를 다시 확인한다.
새 계정이나 컨테이너, 새 연결 또는 명시적 연결 해제가 이전 요청을 대체한
경우 이전 작업은 새 전송을 중단하거나 이전 설정을 다시 적용하지 않는다.
LAN 시작 전에는 계정 페어링 증명의 유효성도 다시 확인한다. 관리형 중계와
자동 LAN은 서로 다른 연결 순서를 가지므로 두 경로의 시작이 서로를 취소하지
않고 함께 유지될 수 있다.

같은 소스의 macOS 제품 빌드와 iOS arm64·Windows 교차 빌드가 성공했다.
Windows 제품은 컴파일 전용 구성이고 iOS 제품은 서명·설치·실행하지 않았다.
macOS 시험에서 선택한 최신 iiWebServer의 실제 로드를 확인했고 Society와
Daemon 시험 번들 안의 웹서버 코드 섹션도 선택한 라이브러리와 일치했다.
[코드 대조](../build/transport-selection-webserver-code-evidence-20261216.json)를
보존한다.

계정·컨테이너 교체, 같은 선택에서 새 연결, 연결 해제, 관리형 중계와 LAN의
동시 시작을 포함한 집중 Qt 시험은 초기화와 정리를 포함해 16건 모두 통과했다.
선택된 제품 회귀 7건과 시험 준비·정리 2건도 통과했으며, 합성 계정의 세
데스크톱 동기화와 LAN·중계 공존을 포함한다. 첫 집중 시험에서는 계정 탐색을
차단하는 기본 시험 설정 때문에 새 로컬 호스트 사례의 인증 전제가 충족되지
않았다. 해당 시험에서 모의 탐색을 명시적으로 활성화하고 판정 조건은 유지한
뒤 통과했다. [첫 실패](../build/transport-selection-focused-test-initial-failure-20261216.log),
[최종 집중 회귀](../build/transport-selection-focused-test-final-20261216.log),
[기존 제품 회귀](../build/transport-selection-product-regression-20261216.log)를
각각 보존한다. 시험에 사용한 임시 저장소는 정리했다.

이번 변경은 실행 중인 호스트, 운영 중계, 설치된 제품이나 App Store에 적용하지
않았다. 앞서 기록한 실제 LAN·서로 다른 인터넷망의 iPad Test 8 파일 해시
검사는 이번 최종 소스보다 이전 버전에 관한 결과이다. 운영 중계의 최신 동시
세션 수정 반영 여부, 제품 갱신 후 실제 기기 검증, iOS 스토어 개인정보 선언과
제출은 별도 확인이 남아 있다.


## 2026-12-16 계정 중계의 기기 인증 정책 보강

관리형 중계 연결을 시작하는 동기식 알림 중 기기 바인딩 정책이 변경되면 이전
시작이 바뀐 정책으로 계속되지 않도록 iiWebServer를 보강했다. 같은 정책의
재설정은 정상 시작을 막지 않으며, 기기 인증 응답이 없는 계정 전용 중계를
관리형 피어가 거부하는 동작은 유지한다. 기존 모듈의 실패와 수정 모듈의
통과를 같은 격리 시험으로 대조했다.

새 모듈을 지정한 macOS Society·Daemon·Uninstaller 빌드와 iOS arm64 및
Windows 제품 교차 빌드가 성공했다. Windows는 컴파일 전용 구성이고 세 빌드의
실행·배포·패키지 생성은 요청하지 않았다. macOS 집중 Qt 시험은 초기화와
정리를 포함해 16건, 추가 제품 CTest는 시험 준비·정리를 포함해 9건이 모두
통과했다. 합성 계정의 세 데스크톱 복제, LAN·중계 동시 유지와 클라이언트
중계 탐색이 포함된다. 집중 시험에서 새 웹서버 라이브러리의 실제 로드를
확인했고 Society와 Daemon 번들의 코드 섹션도 선택한 모듈과 일치했다.
[제품 회귀](../build/binding-policy-product-regression-20261216.log),
[모듈 코드 대조](../build/binding-policy-product-webserver-code-evidence-20261216.json)를
보존한다.

이 검사는 실제 계정이나 물리 기기에서 새 소스를 실행한 결과가 아니다.
실행 중인 호스트와 운영 중계를 교체하지 않았으며, iOS 스토어 갱신과 직접
관리 대상의 증분 적용도 별도로 남아 있다. 저장 이력에 관한 기존 두 회귀의
계약 차이는 이번 인증 정책 수정으로 해결하거나 재검증하지 않았다.


### 2026-12-16 저장 이력과 로컬 전송의 재확인

현재 선택한 Helper와 최신 웹서버를 불러온 격리 시험에서 생성 이미지의 기존
저널 기대는 4개 사례 중 1개가 실패했고, 새 외부 파일의 레거시 추적 준비를
기다리는 개별 사례도 실패했다. 해당 사례는 이후 RAW·세션 키도 요구한다.
새 파일의 레거시 이력을 만들지 않는 현재 계약과 시험의 차이는 미해결이며
시험의 판정 조건을 바꾸거나 사용자 데이터를 변경하지 않았다. 최초 재검사의
라이브러리 선택 오류와 잘못된 상대 실행 경로도 실제 시험 결과와 구분하여
[저장 재검사 증거](../../../SDK/iiSocietyHelper/build/binding-policy-storage-contract-recheck-evidence-20261216.json)에 보존한다.

별도 개별 시험에서는 같은 Helper와 웹서버로 임시 컨테이너 두 개를 연결하여
로컬 TLS를 통한 700,000바이트 파일 수신, 반대 방향 업로드와 양쪽 파일
수정을 확인했다. 합성 기기 권한을 사용했으므로 실제 계정 서비스나 최신
제품의 실기기 연결을 뜻하지 않는다. [로컬 전송 증거](../../../SDK/iiSocietyHelper/build/binding-policy-controller-file-transfer-evidence-20261216.json)를
보존한다. 최신 코드의 macOS 로컬 제품 증분 대조와 배포 한계는
[단일 앱 빌드 계약](SingleAppBuild.md)을 따른다.


### 2026-12-16 호스트 지속 실행의 확인 범위

22:54 KST에 현재 로그인 사용자의 `com.iisacc.society.daemon` launchd
서비스를 읽기 전용으로 조회했으나 해당 이름을 찾지 못했다. 이 관찰은
SMAppService의 등록·승인 상태 전체나 다른 로그인 세션을 판정하지 않는다.
별도 로컬 후보에는 `--sync`, 로그인 시 실행과 재시작 설정이 들어 있지만
이 설정이 이 Mac에 등록되었거나 재로그인 뒤 작동한다는 뜻은 아니다.
[설치 기준과 서비스 관찰](../build/binding-policy-installed-baseline-readonly-20261216.json),
[후보의 시작 설정 대조](../build/binding-policy-candidate-013-local-only-20261216/launch-agent-static-evidence-v2.json)를 보존한다.

22:57 KST에 기존 작업 공간의 임시 호스트는 자체 상태 파일에서 로그인,
연결, 컨테이너 준비와 호스트 역할을 활성으로 보고했다. 해당 시점의 자체
보고일 뿐 실제 전송, 중계 경로, 최신 제품 적용이나 재부팅 후 지속 실행을
증명하지 않는다. [호스트 상태 관찰](../build/binding-policy-host-readonly-observation-20261216.json)을 보존한다.

Windows 스토어 시작 작업은 아직 실제 매니페스트에 병합되지 않은 조각이다.
초기 정적 대조에서는 인자가 빠져 있었으나 후속 수정에서 `--sync`를 명시했다.
계정 정보나 서버 주소를 추가하지 않으며 기존 작업 ID는 유지한다. 이 조각은
Windows 10 2004 이상에서 제공되는 속성을 사용하므로 더 오래된 Windows의
시작 경로는 별도 검증이 필요하다. 실제 MSIX, 시작 작업 등록·실행과 기기
동기화는 아직 검증하지 않았다. [Windows 시작 경계](WindowsValidation.md)를 따른다.

## 2026-12-17 저장소 SQLite 연결 정합성

동기화 전달 저장소와 객체 저장소에 사용하는 내장 SQLite를 상류의 WAL
재설정 결함 수정 이후 버전으로 갱신했다. Apple 공유 구성에서는 SQLite를
여러 프레임워크에 중복 정적 연결하지 않고 하나의 런타임을 사용한다. 기존
SQLite 3.49.1과 후속 정적 중복 구성은 객체 교체의 오류 복구 검사에서 모두
실패했으며, 공통 런타임으로 구성한 뒤 같은 검사가 통과했다. 이는 비교한
빌드의 결과이며 실패의 모든 내부 원인이나 실제 데이터 손상을 증명하지 않는다.

새 iOS 개발 번들과 연관 모듈의 정적 대조, macOS 합성 저장소 회귀 및
남은 제약은 [단일 앱 빌드 기록](SingleAppBuild.md#2026-12-17-sqlite-공유-런타임과-ios-빌드)과
[통합 증거](../build/sqlite-wal-shared-consistency-evidence-20261217.json)를 따른다.
기존 실기기 시험과 설치본에는 이 후속 수정이 포함되었다고 간주하지 않는다.

### 2026-12-17 다운로드와 저장소 검증 범위

원격 파일 응답이 잘못된 형식이거나 조각 크기를 넘으면 기존 목적지 파일을
교체하지 않도록 검증을 보강했다. 정상 빈 파일과 큰 파일 조각, 기존 파일
보존은 합성 응답을 사용하는 격리 자동 시험으로 확인했다. 이 후속 수정은
앞서 LAN과 다른 인터넷망에서 시험한 iPad Test 8에 포함된 것으로 간주하지
않는다. [다운로드 계약과 시험](../../../SDK/iiSocietyHelper/docs/Sync/README.md)을 따른다.

새 macOS 제품 번들과 Windows 제품 교차 빌드는 성공했으나, macOS 번들의
Qt SQLite 드라이버에는 WAL 결함 수정 이전의 SQLite 3.49.1 식별자가 남아 있다.
별도로 준비한 새 드라이버는 제품에 연결하지 않았으며 기능 호환성과 전체
런타임을 검증해야 한다. iOS 개발 빌드의 정적 확인도 실기기 시험이나 App Store
갱신을 뜻하지 않는다. [플랫폼 빌드와 SQLite 대조](SingleAppBuild.md)를 따른다.
기존 호스트, 운영 중계, 사용자 컨테이너와 기기는 이번 확인에서 바꾸지 않았다.


---
수정: Codex (GPT-6) · 2026-12-15 01:37 KST · 계정만으로 연결하는 관리형 중계와 배치 조건을 기록
수정: Codex (GPT-6) · 2026-12-15 02:20 KST · 계정 중계 안내의 재시도와 주소 갱신을 기록
수정: Codex (GPT-6) · 2026-12-15 03:37 KST · 클라이언트 자동 중계와 호스트 등록 조건을 기록
수정: Codex (GPT-6) · 2026-12-15 10:03 KST · ARM64 Linux 중계 후보의 격리 검증 범위를 기록
수정: Codex (GPT-6) · 2026-12-15 04:19 KST · 관리형 중계의 계정 검증 실패 후 재연결 조건을 기록
수정: Codex (GPT-6) · 2026-12-15 04:59 KST · 선택형 Caddy 경로와 남은 중계 배치 조건을 기록
수정: Codex (GPT-6) · 2026-12-15 10:50 KST · 원격 파일 요청 기한과 빌드·자동 시험 범위를 기록
수정: Codex (GPT-6) · 2026-12-15 12:25 KST · 데몬 세션 기록 감시와 운영 중계 검증 범위 기록

수정: Codex (GPT-6) · 2026-12-15 12:49 KST · 실제 호스트의 운영 중계 연결과 설치본의 검증 한계 기록

수정: Codex (GPT-6) · 2026-12-15 13:18 KST · iPad 시험 빌드의 미디어 제약과 미검증 범위를 기록

수정: Codex (GPT-6) · 2026-12-15 13:29 KST · iOS 네이티브 빌드의 레거시 의존성 조건 기록

수정: Codex (GPT-6) · 2026-12-15 13:34 KST · 네이티브 iOS 빌드의 불필요한 QML 전체 탐색 제거를 기록

수정: Codex (GPT-6) · 2026-12-15 14:26 KST · 플랫폼별 앱 트리와 데몬 경계, 최신 회귀 및 iPad 빌드 한계를 기록
수정: Codex (GPT-6) · 2026-12-15 15:26 KST · 모바일 계정 복제 연결, iPad 설치와 잠금, 네트워크 회귀 결과를 기록
수정: Codex (GPT-6) · 2026-12-15 15:41 KST · 격리 앱 실행과 독립 프로세스의 실제 시스템 LAN 탐색 결과를 기록
수정: Codex (GPT-6) · 2026-12-15 15:43 KST · iOS Files 제공자의 원격 전용 파일 처리 한계를 기록

수정: Codex (GPT-6) · 2026-12-15 17:58 KST · iOS 실행·단일 Qt 런타임·실기기 검증 범위 갱신

수정: Codex (GPT-6) · 2026-12-15 18:33 KST · iPad 격리 저장소 초기화의 실기기 결과 갱신

수정: Codex (GPT-6) · 2026-12-15 18:37 KST · iPad 시험 앱의 남은 런타임 경고 기록

수정: Codex (GPT-6) · 2026-12-15 19:00 KST · iPad 입력 그리기 수정과 성능 추적의 검증 경계 기록

수정: Codex (GPT-6) · 2026-12-15 19:29 KST · 로그인 후 SQLite 충돌 원인과 iOS 빌드 검증 기록

수정: Codex (GPT-6) · 2026-12-15 19:42 KST · iPad 로그인과 같은 네트워크 양방향 파일 검증 기록

수정: Codex (GPT-6) · 2026-12-15 19:50 KST · 검증 파일 정리와 Mac 빌드의 적용 상태 기록

수정: Codex (GPT-6) · 2026-12-15 23:10 KST · 다른 인터넷망의 양방향 검증과 중계 계측 및 회귀 범위를 기록
수정: Codex (GPT-6) · 2026-12-15 23:30 KST · 과거 시험 기록의 시점과 최신 실기기·스토어 정책을 구분
수정: Codex (GPT-6) · 2026-12-15 23:34 KST · 세 데스크톱 동기화 회귀의 증거 범위를 명시

## 작성·변경 기록

- 변경: Codex | 2026-12-15T01:37:37+09:00 | 계정만으로 연결하는 관리형 중계와 배치 조건을 기록.
- 변경: Codex | 2026-12-15T02:20:44+09:00 | 중계 주소 재탐색과 일시 중지·로그아웃 조건을 기록.
- 변경: Codex | 2026-12-15T03:37:06+09:00 | 클라이언트 중계 발견과 호스트 등록 조건 및 검증 범위를 기록.
- 변경: Codex | 2026-12-15T10:03:55+09:00 | Linux ARM64 중계 후보의 빌드와 격리 TLS 검증을 기록.
- 변경: Codex | 2026-12-15T04:19:37+09:00 | 계정 검증 실패의 재시도 및 중지 조건을 기록.
- 변경: Codex | 2026-12-15T04:59:30+09:00 | 서비스의 선택형 TLS 경로와 미배치 범위를 기록.
- 변경: Codex | 2026-12-15T10:50:22+09:00 | 긴 호스트 작업의 요청 기한, 회귀 시험과 빌드 결과를 기록.
- 변경: Codex | 2026-12-15T12:25:35+09:00 | 데몬 자체 세션 기록과 외부 변경을 구분하고 운영 경로의 검증 범위를 기록한다.
- 변경: Codex | 2026-12-15T12:49:03+09:00 | 실제 계정 호스트 연결, 운영 TLS 및 설치본·기기 간 검증 범위를 갱신한다.
- 변경: Codex | 2026-12-15T13:18:52+09:00 | iPad SDK 시험 빌드에서 프로세스 기반 미디어 기능의 제한과 미검증 범위를 기록한다.
- 변경: Codex | 2026-12-15T13:29:48+09:00 | 레거시 QML 비활성 시 iOS 빌드가 LVRS를 참조하지 않도록 수정한다.
- 변경: Codex | 2026-12-15T13:34:23+09:00 | 레거시 QML이 없는 네이티브 빌드의 전체 탐색 방지 계약을 기록한다.
- 변경: Codex | 2026-12-15T14:26:46+09:00 | iOS 앱 트리와 데몬 경계를 분리하고 실제 제품 빌드 및 회귀 결과를 기록한다.
- 변경: Codex | 2026-12-15T15:26:08+09:00 | 모바일 클라이언트 연결, iPad 설치·실행 제한과 격리 회귀 결과를 기록한다.
- 변경: Codex | 2026-12-15T15:41:54+09:00 | 격리 앱의 Helper 관찰과 같은 Mac의 프로세스 간 LAN 인증·양방향 전송을 기록한다.
- 변경: Codex | 2026-12-15T15:43:23+09:00 | iOS Files 제공자와 메타데이터 우선 복제 사이의 미연결 경계를 기록한다.
- 변경: Codex | 2026-12-15T17:58:16+09:00 | iOS 프로세스 내부 백엔드와 격리 실기기 검증 범위를 갱신한다.
- 변경: Codex | 2026-12-15T18:33:32+09:00 | iPad 시험 앱의 공유 저장소 준비와 아직 확인하지 않은 동기화 범위를 구분한다.
- 변경: Codex | 2026-12-15T18:37:18+09:00 | iPad 실행 중 관찰된 MoltenVK 중복 클래스 경고를 기록한다.
- 변경: Codex | 2026-12-15T19:00:00+09:00 | iPad 입력 표시 보고, 회귀 검사 및 유휴 추적의 한계를 기록한다.
- 변경: Codex | 2026-12-15T19:29:12+09:00 | iPad 로그인 후 충돌을 두 SQLite 구현의 혼합으로 진단하고 단일 구현 빌드와 미검증 실기기 범위를 기록한다.
- 변경: Codex | 2026-12-15T19:42:47+09:00 | 격리 iPad의 로그인, mirror 준비 및 양방향 파일 해시 검증과 WAN 미검증을 구분한다.
- 변경: Codex | 2026-12-15T19:50:00+09:00 | 양방향 시험 파일 삭제 전파와 별도 Mac 빌드 및 실행 중 호스트의 구분을 기록한다.
- 변경: Codex | 2026-12-15T23:10:00+09:00 | LAN 우선 및 중계 재탐색, 다른 인터넷망의 해시·소켓 검증과 시험 파일 정리를 기록한다.
- 변경: Codex | 2026-12-15T23:30:00+09:00 | 초기 검증 기록의 시점과 별도 설치본, iOS 스토어 정책을 명확히 한다.
- 변경: Codex | 2026-12-15T23:34:02+09:00 | 세 데스크톱의 합성 계정 동기화 회귀와 물리 기기 검증을 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 00:24 KST · 현재 전체 대상 증분 빌드와 Storage 시험 결과를 과거 실패와 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T00:24:50+09:00 | 기존 전체 빌드 실패 이후의 현재 빌드·시험 결과와 남은 Helper 회귀를 기록한다.
수정: Codex (GPT-6) · 2026-12-16 01:17 KST · iOS SQLite 검사와 스토어 아카이브의 관찰 범위를 구분한다.
- 변경: Codex | 2026-12-16T01:17:00+09:00 | 주 실행 파일과 프레임워크별 SQLite 심볼의 정적 대조 범위를 명시한다.
수정: Codex (GPT-6) · 2026-12-16 01:30 KST · 원격 목록 재시도 수정과 미배포 상태를 연결한다.
- 변경: Codex | 2026-12-16T01:30:26+09:00 | Helper의 목록 재시도 변경과 설치본에 반영되지 않은 범위를 기록한다.
수정: Codex (GPT-6) · 2026-12-16 01:57 KST · 최신 Helper의 격리 제품 빌드와 바이너리 대조 범위를 기록한다.
- 변경: Codex | 2026-12-16T01:57:37+09:00 | 제품·데몬 Helper 바이트 일치와 임시 서명 및 SDK 경계의 한계를 기록한다.
수정: Codex (GPT-6) · 2026-12-16 02:11 KST · 후속 빌드 플랫폼 수정과 기존 제품 후보의 범위를 구분한다.
- 변경: Codex | 2026-12-16T02:11:11+09:00 | Apple 보조 도구 설정 전달과 미재빌드 제품의 경계를 연결한다.

---
수정: Codex (GPT-6) · 2026-12-16 02:31 KST · 동일 SDK의 격리 제품 빌드와 기존 배포물 대조를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T02:31:10+09:00 | 최신 Helper 제품 빌드의 정적 검증과 이전 불변 후보의 차이를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 02:50 KST · 원격 목록 페이지의 출처 고정과 회귀 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T02:50:41+09:00 | 계정·호스트·컨테이너와 커서의 결합 및 미배포 상태를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 03:24 KST · 최신 소스의 공증된 로컬 후보와 직접 증분 복원 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T03:24:01+09:00 | 0.1.12 후보의 서명·공증·증분 복원과 운영 미적용 상태를 명시한다.

---
수정: Codex (GPT-6) · 2026-12-16 03:36 KST · 이전 0.1.11 기준 직접 증분의 별도 복원 검증을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T03:36:48+09:00 | 0.1.11에서 0.1.12로의 증분과 미설치 범위를 추가한다.

---
수정: Codex (GPT-6) · 2026-12-16 04:31 KST · Files와 컨테이너 목록 전환, 새 Helper 연결 시험과 이전 후보의 시점 차이를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T04:31:25+09:00 | Files와 컨테이너 목록 전환, 새 Helper 연결 시험과 이전 후보의 시점 차이를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 04:54 KST · 기존 build 직접 빌드와 새 Helper 조합 회귀의 검증 경계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T04:54:04+09:00 | 세 제품 타깃 빌드, 검색 경로 재시도와 격리 시험 및 이전 Helper 캐시를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 05:13 KST · 새 Helper가 포함된 개발 번들과 계정 동기화 회귀를 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T05:13:18+09:00 | 제품·데몬 코드 대조, 0.1.8 개발 빌드의 범위와 로더 추적을 포함한 회귀 결과를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 05:51 KST · 인벤토리 SQLite 수정의 제품 결합과 회귀 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T05:51:02+09:00 | 수정된 FileTree·Helper의 번들 대조와 합성 계정 동기화 회귀를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 06:18 KST · iOS 개발 빌드와 이전 실기기 시험의 시점 차이 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T06:18:00+09:00 | 새 iOS 번들의 정적 증거와 설치·실행하지 않은 범위를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 07:46 KST · 직접 쓰기 수신 결과와 개발 제품의 정적 대조 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T07:46:14+09:00 | 직접 쓰기 수신 결과와 개발 제품의 정적 대조 기록.

---
수정: Codex (GPT-6) · 2026-12-16 07:53 KST · 설치된 0.1.10 기준의 읽기 전용 대조 결과 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T07:53:19+09:00 | 설치 제품 이미지와 보존 기준의 일치 및 갱신 잠금 미적용 범위를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 08:01 KST · 격리된 호스트 권한 검사와 루프백 복제 시간 초과의 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:01:18+09:00 | 격리된 호스트 권한 검사와 루프백 복제 시간 초과의 범위 기록.

---
수정: Codex (GPT-6) · 2026-12-16 08:12 KST · 기존 0.1.12 후보와 현재 SDK의 코드 영역 대조 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:12:51+09:00 | 후보 두 앱의 Helper·FileTree 코드 해시와 정적 대조의 한계를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 08:19 KST · 공개 macOS 다운로드 링크의 읽기 전용 관찰 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:19:44+09:00 | 공개 페이지 버전과 관리형 카탈로그 확인 범위를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 08:23 KST · 실행 중인 작업 공간 호스트의 상태 관찰과 한계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:23:11+09:00 | 자격 증명 없는 호스트 상태의 읽기 전용 관찰을 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 08:28 KST · 다른 시험 종료 뒤 격리 양방향 복제 재검증과 이전 시간 초과의 한계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:28:07+09:00 | 다른 시험 종료 뒤 격리 양방향 복제 재검증과 이전 시간 초과의 한계 기록.

---
수정: Codex (GPT-6) · 2026-12-16 08:37 KST · 독립 Helper Client와 Society 제품의 관리형 중계 지원 범위 구분

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:37:09+09:00 | 독립 Helper Client와 Society 제품의 관리형 중계 지원 범위 구분.

---
수정: Codex (GPT-6) · 2026-12-16 08:57 KST · 최종 Helper와 Container에 결합한 macOS 개발 번들의 정적 대조 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:57:21+09:00 | 최종 Helper와 Container에 결합한 macOS 개발 번들의 정적 대조 기록.

---
수정: Codex (GPT-6) · 2026-12-16 08:59 KST · 최종 Helper를 로드한 세 기기와 관리형 중계 격리 회귀 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T08:59:26+09:00 | 최종 Helper를 로드한 세 기기와 관리형 중계 격리 회귀 기록.

---
수정: Codex (GPT-6) · 2026-12-16 09:55 KST · 독립 Client의 계정 기반 중계와 기존 실기기 산출물의 시점 차이 갱신

## 작성·변경 기록

- 변경: Codex | 2026-12-16T09:55:49+09:00 | 독립 Client의 계정 기반 중계와 기존 실기기 산출물의 시점 차이 갱신.

---
수정: Codex (GPT-6) · 2026-12-16 10:04 KST · 새 SDK를 포함한 macOS 개발 빌드와 격리 제품 회귀의 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T10:04:12+09:00 | 새 SDK를 포함한 macOS 개발 빌드와 격리 제품 회귀의 검증 범위 기록.

---
수정: Codex (GPT-6) · 2026-12-16 10:27 KST · 계정 수명 후속 수정과 기존 제품 번들의 시점 차이 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T10:27:59+09:00 | 계정 수명 후속 수정과 기존 제품 번들의 시점 차이 기록.

---
수정: Codex (GPT-6) · 2026-12-16 10:59 KST · 최신 Helper를 포함한 macOS 개발 번들과 공유 네트워크 바인딩 대조 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T10:59:30+09:00 | 최신 Helper를 포함한 macOS 개발 번들과 공유 네트워크 바인딩 대조 기록.

---
수정: Codex (GPT-6) · 2026-12-16 11:16 KST · 최신 iOS 개발 빌드와 정적 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T11:16:27+09:00 | iOS 컴파일 전용 결과, 제품 경로와 스토어 미완료 범위를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-16 11:19 KST · macOS HTTP 심볼 정의 정적 대조 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-16T11:19:33+09:00 | 네트워크 라이브러리의 중복 심볼과 미확인 범위를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-16 12:27 KST · 공유 계정 탐색과 플랫폼 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-16 18:12 KST · 컨테이너 선택과 준비 상태의 순서 및 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-16 19:19 KST · 최신 웹서버 로드와 혼합 버전 회귀의 검증 범위 기록
수정: Codex (GPT-6) · 2026-12-16 19:32 KST · 실행 중인 임시 호스트의 상태 관찰과 한계 기록
수정: Codex (GPT-6) · 2026-12-16 19:39 KST · 계정·기기 격리 회귀의 범위 기록

수정: Codex (GPT-6) · 2026-12-16 21:26 KST · 연결 선택·종료 순서와 격리 회귀 및 미배포 범위 기록

수정: Codex (GPT-6) · 2026-12-16 22:14 KST · 계정 중계 인증 정책 보강과 제품 회귀 범위 기록

수정: Codex (GPT-6) · 2026-12-16 22:44 KST · 저장 이력 재검사와 격리 파일 전송 결과 구분

수정: Codex (GPT-6) · 2026-12-16 22:58 KST · 호스트 상태·로그인 서비스 관찰과 Windows 시작 경계 기록

수정: Codex (GPT-6) · 2026-12-16 23:29 KST · Windows 시작 조각의 동기화 인자 수정과 배포 한계 반영

수정: Codex (GPT-6) · 2026-12-17 00:57 KST · SQLite 공유 연결과 기존 시험의 시점 차이를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-16T12:27:09+09:00 | 계정 수명과 각 플랫폼의 빌드·회귀 및 미배포 범위를 기록한다.
- 변경: Codex | 2026-12-16T18:12:03+09:00 | 컨테이너 전환 재진입, 복제 재개, 준비 상태와 플랫폼별 검증 범위를 기록한다.
- 변경: Codex | 2026-12-16T19:19:52+09:00 | 최신 웹서버와 Helper의 격리 회귀, 혼합 버전 대조 및 운영 미적용 범위를 기록한다.
- 변경: Codex | 2026-12-16T19:32:56+09:00 | 읽기 전용 호스트 상태 관찰과 파일 전송·운영 반영을 구분한다.
- 변경: Codex | 2026-12-16T19:39:19+09:00 | 독립 중계 시험의 합성 계정·기기 검증과 운영 환경의 차이를 기록한다.
- 변경: Codex | 2026-12-16T21:26:37+09:00 | 연결 선택·종료 순서와 격리 회귀 및 미배포 범위 기록.
- 변경: Codex | 2026-12-16T22:14:16+09:00 | 계정 중계 인증 정책 보강과 제품 회귀 범위 기록.
- 변경: Codex | 2026-12-16T22:44:39+09:00 | 저장 이력 재검사와 격리 파일 전송 결과 구분.
- 변경: Codex | 2026-12-16T22:58:42+09:00 | 호스트 상태·로그인 서비스 관찰과 Windows 시작 경계 기록.
- 변경: Codex | 2026-12-16T23:29:20+09:00 | Windows 시작 조각의 동기화 인자 수정과 배포 한계 반영.
- 변경: Codex | 2026-12-17T00:57:28+09:00 | WAL 수정과 공유 런타임 검증 및 배포 한계를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-17 02:54 KST · 다운로드 응답 검증과 기기·드라이버 미검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T02:54:16+09:00 | 다운로드 응답 검증과 기기·드라이버 미검증 범위를 기록한다.

## 2026-12-17 공유 SQLite 후속 검증과 동기화 범위

동기화 저널의 Qt SQLite 드라이버와 파일 제공 SDK가 다른 SQLite를 선택하지 않도록
macOS 제품 번들에 명시적 선택과 정적 연결 검사를 추가했다. 선택한 드라이버로
메모리 내 질의를 수행하고 동기화 Namespace·Replica·Synchronizer의 오프라인
회귀 3건, 파일 전송 관련 선택 회귀 6건과 저장소 오프라인 CTest를 통과했다.
이 시험은 격리된 시험 저장소를 사용하며 실제 계정이나 사용자 컨테이너를 변경하지
않는다. [동기화 시험](../../../SDK/iiSocietyHelper/build/qt-features-macos-sync-offline-20261217.log),
[전송 시험](../../../SDK/iiSocietyHelper/build/qt-features-macos-helper-ctest-20261217.log),
[저장소 시험](../../../SDK/iiSocietyHelper/build/qt-features-macos-application-storage-offline-20261217.log)을 보존한다.

새 macOS 제품 3개와 iOS 미서명 제품은 별도 빌드 및 정적 검사까지 확인했다.
이 변경은 현재 실행 중인 호스트나 이전 iPad Test 8에 적용하지 않았다. 앞서 기록한
같은 LAN과 서로 다른 인터넷망의 양방향 파일 해시 일치는 당시 시험 앱과 호스트의
결과이며, 이 최신 빌드의 기기 간 실행을 뜻하지 않는다. iOS·iPadOS 스토어 앱의
갱신은 App Store가 담당한다. 자세한 빌드 결과와 Windows의 미완료 항목은
[공유 SQLite 빌드 기록](SingleAppBuild.md#2026-12-17-공유-sqlite-드라이버의-기능과-제품-연결)을 따른다.

파일 내용의 전송과 컨테이너 내부의 모든 정보 복제는 같은 범위가 아니다.
공개 섹션의 파일 옆 `.iisacc.json`은 복제 색인 대상이다. 해당 시험은 합성
인접 문서의 색인 여부를 확인하며, 수신 기기에서 문서와 로컬 색인·파일 식별자를
다시 연결하여 분류 정보를 사용할 수 있음을 증명하지 않는다. `FileCatalog`의
비공개 분류 문서는 `.society-runtime/classifications` 아래에 있고 기존 복제
프로토콜은 이 경로를 전송하지 않는다. 원격 직접 조회는 호스트의 파일 정보를
요청할 수 있다. 기존 `application_storage`와
외부 파일 인덱싱 회귀에는 새 파일의 RAW·세션 이력 기대와 현 저장소 계약의 차이도
남아 있으며, 앞의 오프라인 성공이 그 실패를 해결한 것은 아니다. 기존 사용자 이력의
소유권을 추정해 이전하거나 덮어쓰지 않는다. [저장소 계약과 회귀 기록](../../../SDK/iiSocietyHelper/docs/ManagedFiles.md)과
[분류 복제 제한](../../../SDK/iiSocietyContainer/docs/ManagedFiles.md)을 따른다.

---
수정: Codex (GPT-6) · 2026-12-17 04:18 KST · 공유 SQLite 시험과 파일·분류 정보의 검증 범위를 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T04:18:00+09:00 | 최신 빌드와 이전 실기기 결과, 분류 복제 및 저장 이력의 미완료 범위를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-17 05:02 KST · 인접 분류 문서와 비공개 분류 문서의 복제 및 시험 범위를 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T05:02:00+09:00 | 수신 기기의 분류 색인과 파일 식별자 연결이 아직 검증되지 않았음을 명시한다.

## 2026-12-17 호스트 변경 목록과 초기 연결 검증

호스트가 보낸 변경 목록은 수신한 호스트 저널의 같은 구간과 전체 대조한 뒤에
적용한다. 잘못된 페이지, 누락된 항목, 연결 설명과 다른 이력 식별자는 수신
커서를 전진시키기 전에 거부한다. 필수 스냅샷 기능이나 연결 설명의 이력 형식이
잘못된 경우에는 독립 컨테이너를 호스트에 연결하기 전부터 거부한다. 초기
미러는 이미 받은 저널에 더 새로운 항목이 있으면 그 구간까지 받아들인 뒤 준비
완료를 알린다. 복구 영역과 저널 보존의 상세 범위는
[호스트 변경 목록 계약](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#호스트-변경-목록의-완전성-계약)을 따른다.

합성 저장소를 사용한 선택 동기화 CTest 8개가 통과했으며, 그 안의 전체
Synchronizer 시험은 47개 사례를 포함한다. macOS 제품 빌드의 Society와
Daemon에 들어 있는 Helper 코드 영역은 이 수정이 포함된 빌드와 일치했다.
iOS 제품 빌드에서도 수정 코드의 표식과 가시적인 단일 SQLite 런타임을 정적으로
확인했다. Windows에서는 수정된 Helper 교차 빌드를 확인했으며, 제품 패키지와
실제 Windows 실행은 이 확인에 포함되지 않는다.
[회귀 기록](../../../SDK/iiSocietyHelper/build/host-changes-final-regression-ctest-20261217.log),
[macOS 대조](../build/host-changes-product-macos-final-static-20261217.log),
[iOS 대조](../build/host-changes-product-ios-final-static-20261217.log)와
[iOS SQLite 대조](../build/host-changes-product-ios-final-sqlite-20261217.log)를 보존한다.

이번 제품 산출물은 설치·실행·배포하지 않았다. 위에 기록된 실제 LAN과 서로
다른 인터넷망의 파일 해시 일치는 이전 호스트와 iPad Test 8의 결과이다.
수신 기기의 분류 색인과 파일 식별자 연결 및 비공개 분류 정보의 복제도 여전히
확인되지 않았다. iOS·iPadOS 스토어 앱의 갱신은 App Store가 담당한다.

---
수정: Codex (GPT-6) · 2026-12-17 06:26 KST · 변경 목록 검증과 제품 산출물의 정적 확인 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T06:26:34+09:00 | 초기 연결·저널 검증과 플랫폼별 미배포 결과를 기록한다.

## 2026-12-17 직접 호스트 응답의 후속 정합성 검사

최신 Helper 소스에는 직접 읽기 응답이 요청한 파일·위치·버전과 맞는지 검사하고,
컨테이너 별칭 목록의 페이지 순서와 이어 읽기 커서를 확인하는 처리가 추가되었다.
잘못된 응답을 성공한 읽기나 완성된 별칭 목록으로 전달하지 않기 위한 것이다.
합성 계정과 격리 저장소를 이용한 LAN·중계 선택 시험 및 macOS·iOS·Windows
Helper 빌드의 범위는 [Helper Client 기록](../../../SDK/iiSocietyHelper/docs/Client.md)을
따른다. 이러한 확인은 파일 내용의 종단 간 무결성을 증명하지 않으며, 중계
운영자는 앞에서 설명한 대로 전송 내용에 접근할 수 있다.

최종 관련 회귀 12개 중 11개가 통과했고, 나머지 `Sync.HostDrive`에는 기본
Models 폴더에 대한 기존 시험 가정과 관련하여 앞서 기록한 두 사례의 실패가
다시 나타났다. 해당 시험 전체가 통과한 것은 아니다.

이 후속 변경은 위에서 확인한 제품 후보에 다시 포함하거나 설치·배포하지 않았다.
따라서 앞선 실제 기기 결과나 제품 빌드가 이 변경의 동작을 확인한 것은 아니다.
수신 기기의 분류 정보와 로컬 파일 식별자 연결, 비공개 분류 정보 복제, 앞서
기록한 저장 이력 회귀 및 Windows 실기기 실행도 완료되지 않았다. iOS·iPadOS
스토어 앱의 갱신은 App Store가 담당한다.

인접 분류 문서의 `nativeIdentity`와 해시가 관찰한 `contentVersion`은 작성
기기의 파일 상태에 연결되며, 수신 기기의 경로 색인도 별도로 관리된다. 따라서
분류 문서의 바이트가 전송되었다는 사실만으로 수신 파일의 소유권이나 로컬
색인이 복구되었다고 판단하지 않는다. 경로가 같다는 이유로 다른 파일에 분류를
자동 이전하지 않는다. 완전한 기기 간 분류 동기화를 위해서는 기기별 식별 연결,
충돌·중단 복구 및 구버전과의 호환 계약을 정하고 검증해야 한다. 기존의 비공개
분류 저장소도 이와 별도로 다뤄야 한다.

---
수정: Codex (GPT-6) · 2026-12-17 07:11 KST · 직접 호스트 응답과 분류 동기화의 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T07:11:41+09:00 | Helper의 후속 정합성 검사와 분류·제품·기기 미검증 범위를 구분한다.

## 2026-12-17 직접 폴더 목록의 후속 검증

최신 Helper는 호스트의 개별 폴더 목록이 요청한 폴더와 버전, 직계 자식의
순서 및 이어 읽기 커서에 맞는지 확인한다. 합성 계정의 LAN·중계 목록 회귀는
통과했다. 관련 전체 세션에는 목록 검증 전에 초기 복제 준비를 기다리다 실패한
사례가 남아 있다. 별도의 선택 다운로드와 동기화 전체 회귀에도 완료 신호를
기다리다 실패한 사례가 있다. 세 플랫폼 Helper 빌드와 실패·재실행의 상세 범위는
[Client 정합성 기록](../../../SDK/iiSocietyHelper/docs/Client.md#2026-12-17-직접-폴더-목록-응답-검증)을 따른다.

이 후속 수정은 Society 제품 후보에 다시 포함하거나 설치·배포하지 않았다.
위에서 기록한 분류 정보의 기기별 소유권 연결, 비공개 분류 복제, 저장 이력과
실제 Windows 실행도 미완료이다. iOS·iPadOS 스토어 앱은 App Store가 갱신한다.

---
수정: Codex (GPT-6) · 2026-12-17 08:12 KST · 직접 폴더 목록 검증과 미배포 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T08:12:23+09:00 | 목록 응답의 격리 시험과 제품 미배포 범위를 기록한다.

## 2026-12-17 기존 컨테이너의 복구 이동 보존

Helper의 같은 볼륨 복구 이동은 대상 이름이 검사 후 만들어지는 경우에도
그 파일과 이동할 기존 파일을 모두 보존하도록 수정했다. 격리 저장소에서
수정 전 실패와 수정 후 통과, 기존 경로 제한과 Files 복구의 선택 회귀를
확인했다. 독립 컨테이너를 호스트에 연결하는 도중의 복구 계획과 자세한 시험
범위는 [복구 이동 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#recovery-move-20261217)을 따른다.

초기 복제가 시간 초과된 한 격리 사례에서는 기존 매니페스트의 보존에 쓰는
파일 시스템 호출이 지연되는 표본을 관찰했다. 다른 실패나 실제 기기의 원인도
같다고 확정한 것은 아니다. 이 후속 수정은 Society 제품에 다시 포함하거나
설치·배포하지 않았으며, 위의 실기기 결과는 이 수정의 검증이 아니다.

---
수정: Codex (GPT-6) · 2026-12-17 08:52 KST · 복구 이동의 충돌 보존과 격리 추적 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T08:52:00+09:00 | 기존 파일의 복구 안전성과 제품 미배포 범위를 구분한다.

## 2026-12-17 복구 재개 회귀의 미완료

변경된 Helper 라이브러리를 사용한 중단 복구 선택 시험은 마지막 동기화 완료를
기다리다 시간 초과되었다. 충돌 시 두 파일을 보존한 독립 시험의 통과가 중단
후 복구 전 과정의 성공을 뜻하지 않는다. 오류 위치와 표준 전체 빌드의 확인
범위는 [Helper 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#recovery-resume-timeout-20261217)을 따른다.

---
수정: Codex (GPT-6) · 2026-12-17 09:08 KST · 중단 복구 회귀의 미완료를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T09:08:00+09:00 | 충돌 보존 시험과 복구 재개 시간 초과를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-17 10:51 KST · 복구 기록의 고정 연결점을 사용한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T10:51:16+09:00 | Helper 복구 기록의 연결을 고정 식별자로 교체한다.

## 2026-12-17 복구 변경의 빌드와 회귀 범위

복구 이동을 수정한 Helper의 macOS 전체 빌드는 한 차례 시간 초과된 뒤
재시도에서 성공했다. 반면 전체 파일 경계 CTest는 기존 60초 제한에서
시간 초과되었고, 앞서 기록한 중단 복구 선택 시험도 실패 상태이다.
iOS와 Windows는 Helper 라이브러리 대상의 교차 빌드만 성공했으며, iOS에는
번들 식별자와 Swift 언어 모드 경고가 남아 있다. 상세 결과와 보존된 산출물은
[Helper 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#recovery-verification-20261217)을 따른다.

이번 변경은 Society 제품에 다시 포함하거나 설치·배포하지 않았다. iOS·iPadOS
스토어 앱의 갱신은 App Store가 담당하며, 새 변경에 대한 실제 기기 검증은
완료되지 않았다. 기기별 분류 소유권 연결과 비공개 분류 복제도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-17 11:21 KST · 전체 빌드 재시도와 회귀 실패를 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T11:21:47+09:00 | 플랫폼별 라이브러리 빌드와 미배포·미검증 범위를 기록한다.

## 2026-12-17 복구 재개 재확인과 분류 계약

중단된 초기 복구를 이어가는 Helper의 macOS 격리 선택 시험은 재실행에서
통과하여 기존 파일 보존과 호스트 폴더 구성의 사후 조건을 확인했다. 앞선
시간 초과는 지우지 않았다. 전체 파일 경계 CTest는 기존 제한에서 다시 시간
초과되었으며, 실행 중 파일 동기화 호출을 기다리는 표본이 관찰되었다.
해당 열거 사례는 별도 실행에서 300개 항목의 검사를 통과했지만 준비와
정리를 포함해 65.410초가 걸렸다. 이 선택 실행에는 전체 CTest의 60초
제한이 적용되지 않는다.
각 결과와 적용 범위는 [Helper 재확인 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#recovery-recheck-20261217)을
따른다. 제품 설치나 실제 기기에 대한 후속 검증은 수행하지 않았다.

이 기록을 작성했을 당시 기기별 네이티브 식별자가 다른 분류 문서의 Society 자동
연결과 비공개 기존 분류의 처리는 구현되지 않은 상태였다. 이후의 읽기 전용 연결
부분 구현은 아래 후속 기록에 설명하며, 비공개 기존 분류의 복제는 미완료이다.
호스트의 확정 판본과 수신 기기의 파일 소유권,
충돌 보존 및 선택 다운로드를 함께 다루는 [후속 구현 계약](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#classification-binding-plan-20261217)을
기록했다. 이 계약은 구현 또는 기능 완성을 뜻하지 않는다.

현재 소스에서 기존 관리 이력으로 이미 인정된 항목이 아닌 자동 탐색 대상의
원본 옆에 분류 문서가 있지만 수신 기기의 로컬 분류 색인에 그 문서가 등록되지
않은 경우, `FileDiscovery`는 소유권 확인 실패를 기록하고 해당 파일을 그 자동
탐색 결과에 넣지 않는다. 이 경로는 해당 파일을 삭제하지 않는다. 이는 소스
분석으로 확인한 조건이며, 실제 기기에서 분류
문서가 포함된 파일을 복제하는 전 과정의 재현 결과는 아니다. 따라서 원본
바이트가 도착한 것만으로 분류 사용과 자동 탐색까지 성공했다고 간주하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-17 11:44 KST · 복구 재실행 결과와 미구현 분류 연결 계약을 반영한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T11:44:02+09:00 | 복구 재개 선택 시험의 통과와 전체 회귀·분류 동기화의 미완료를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-17 11:47 KST · 열거 선택 실행과 전체 CTest의 제한을 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T11:47:16+09:00 | 격리된 열거 사례의 통과와 전체 시험 시간 초과를 함께 기록한다.

---
수정: Codex (GPT-6) · 2026-12-17 11:51 KST · 수신 분류 문서가 자동 탐색에 미칠 수 있는 영향을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T11:51:41+09:00 | 미등록 분류 문서가 있는 수신 파일의 자동 탐색 실패 조건을 소스 분석 범위로 명시한다.

---
수정: Codex (GPT-6) · 2026-12-17 11:54 KST · 자동 탐색 실패의 기존 관리 이력 예외를 명확히 한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T11:54:13+09:00 | 기존 관리 이력으로 이미 인정된 항목과 신규 탐색 대상을 구분한다.

다음은 2026-12-17 13:05~14:32 당시의 기록이며 후속 분류 편집 상태는
문서 끝의 최신 격리 검증을 따른다.

호스트의 확정된 원본·분류 판본을 확인하는 응답과 수신 기기의 읽기 전용 로컬
연결이 소스 단계의 동기화 경로에 추가되었다. 수정된 공급자와 결합한 macOS
격리 시험에서는 선택한 원본과 분류를 함께 수신했다. 수신 기기의 분류 편집과
전파, 볼륨 간 복제의 분류 연결은 아직 완료되지 않았고 이 변경은 제품이나
운영 서비스에 적용되지 않았다. 따라서 앞서 확인한 파일 바이트 전송을 전체
분류 동기화의 완료로 간주하지 않는다. 세부 범위는
[Helper 확인 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#classification-binding-host-partial-20261217)을 따른다.

후속 macOS 격리 회귀에서는 전송 중단 뒤 다른 프로세스의 미리보기 생성과
재개, 같은 바이트를 가진 다른 파일로 교체한 경우의 연결 거부, 이전 전송 기록의
보존을 확인했다. 파일 원본의 상태가 미리보기 때문에 바뀐 경우 분류를 다시
사용하기 전에 파일 전체 해시를 재확인하므로 대용량 파일에서 시간이 걸릴 수
있다. 수신 기기의 분류 편집·전파 시험은 여전히 실패하며, 이 결과는 기존
Test 8이나 설치된 앱에 새로운 변경이 적용되었다는 뜻이 아니다.

---
수정: Codex (GPT-6) · 2026-12-17 13:05 KST · 분류 연결의 소스 단계 진행과 제품 미적용 범위를 명확히 한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T13:05:01+09:00 | 호스트 응답과 로컬 읽기 전용 연결의 부분 구현을 종단 간 기능과 구분한다.

---
수정: Codex (GPT-6) · 2026-12-17 13:43 KST · 읽기 전용 선택 수신의 격리 결과와 미완료 범위를 갱신한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T13:43:01+09:00 | 분류 선택 수신 시험과 편집·볼륨 간 연결의 차이를 명시한다.

---
수정: Codex (GPT-6) · 2026-12-17 14:21 KST · 과거 미구현 기록과 현재의 부분 구현을 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T14:21:55+09:00 | 읽기 전용 분류 연결의 후속 상태와 이전 기록의 시점을 명확히 한다.

---
수정: Codex (GPT-6) · 2026-12-17 14:32 KST · 재개와 파일 교체 회귀의 검증 범위를 추가한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T14:32:08+09:00 | 분류 재검증의 지연 가능성과 편집 미완료 및 제품 미적용을 기록한다.

---
수정: Codex (GPT-6) · 2026-12-17 14:35 KST · 사용자의 현행 TLS 중계 허용 결정을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T14:35:23+09:00 | 계정만 사용하는 기존 중계의 허용 범위와 중계 운영자의 가시성을 명시한다.

### 호스트 분류 편집의 현재 상태

다음은 2026-12-17 17:54 당시의 기록이며 이후의 연결과 시험은 문서 끝의
최신 격리 검증을 따른다.

후속 SDK 소스에는 호스트 분류의 이전 문서와 제안을 보존하는 조건부 게시
경계가 추가되었다. 동기화 인덱서는 이 편집이 진행 중일 때 분류 문서를
확정된 결과로 공개하지 않으며, 원본 판본을 확인하지 않는 일반 업로드는
기존 분류 문서를 덮어쓰지 못한다. 사용자가 추가 인증 수단을 입력하는
방식은 추가하지 않았다.

복제 기기의 편집을 호스트에 제출하고 원본·분류의 두 판본을 함께 확정하는
요청, 저널 및 중단 복구는 아직 연결되지 않았다. 편집하지 않은 다른 기기가
새 분류를 받을 때 기존 문서를 보존하고 바인딩을 진전시키는 경계도 남아
있다. 따라서 이 소스 변경을 분류 편집 동기화 완료로 간주하지 않는다.
새 보호 코드는 현재 설치 앱이나 운영 서비스에 적용하지 않았고, 앞서 기록한
Test 8의 실기기 파일 전송은 이 새 코드의 검증이 아니다. 시험 결과와 플랫폼
제한은 [동기화 상세 문서](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md)를 따른다.

---
수정: Codex (GPT-6) · 2026-12-17 17:54 KST · 호스트 분류 편집의 부분 구현과 제품 미적용을 구분한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T17:54:14+09:00 | 로컬 보호 경계, 남은 수신 복구와 실기기 검증 범위를 기록한다.

### 2026-12-17 분류 편집 동기화의 최신 격리 검증

최신 iiFileProvider와 iiSocietyHelper macOS 격리 빌드에는 같은 iisacc 계정의
인가된 기기에서 분류 제안을 호스트에 제출하고, 호스트의 원본·문서 기준과
저널을 확인한 뒤 다른 수신 기기의 연결을 진전시키는 경로가 포함된다. 호스트와
수신기의 중단 복구와 동시 편집의 후보 보존을 시험했다. 새 인증 수단은
추가하지 않았다. 인터넷 경로의 기존 TLS 중계는 사용자가 허용한 구간별 암호화이며
중계 운영자가 내용을 볼 수 있다.

분류 전용 격리 시험의 19개 사례가 통과했고 동기화 회귀는 첫 실행의 45개와
단독 재실행한 선택 다운로드 1개를 합쳐 확인했다. 최초 실패는 그대로 보존한다.
공급자 회귀도 여러 실행에 나누어 87개가 통과했으며 기존 600초 제한을 초과한
Workspace 전체 감사는 미완료이다. 세부 시험·인증·충돌 및 플랫폼 제한은
[동기화 상세 문서](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md)와
[공급자 문서](../../../SDK/iiFileProvider/docs/DIRECTORY_METADATA_PATHS.md)를 따른다.

이 결과는 최신 코드를 설치된 Society나 운영 중계에 적용했다는 뜻이 아니다.
제품의 실제 편집 화면이 대기 제안을 생성하는 경로도 아직 검증하지 않았다.
최신 분류 편집은 Windows에서 안전하게 거부되며, 최신 추가분의 Windows
전체 빌드와 실기기 검증은 미완료이다. 앞서 Test 8에서 확인한 실기기 파일
전송은 이 새 분류 편집 코드의 검증이 아니다. iOS·iPadOS 배포 앱의 갱신은
App Store가 담당한다.

후속 iOS arm64 공급자·웹서버·Helper SDK 빌드와 제품 입력의 공유 SQLite
사전 검사는 성공했다. 제품 앱 번들의 빌드와 연결 검사는 이 SDK 결과와
별개이며, 이전 후보의 개인정보 매니페스트 및 스토어 제출 여부를 새 후보의
완료로 추정하지 않는다. [Helper 빌드](../../../SDK/iiSocietyHelper/build/iiSDKBuilder/classification-recovery-ios-20261217/report.json)와
[제품 입력 검사](../build/classification-recovery-product-ios-preflight-20261217.log)를
보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 19:22 KST · 분류 제안 동기화의 격리 결과와 제품 적용 범위를 갱신한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T19:22:26+09:00 | 최신 계정 경계, 회귀 분할 결과와 제품·플랫폼 미검증을 기록한다.

---
수정: Codex (GPT-6) · 2026-12-17 19:46 KST · iOS SDK 빌드와 제품 입력 사전 검사 결과를 추가한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T19:46:00+09:00 | iOS SDK 빌드와 스토어·기기 검증 범위를 구분한다.

### 운영 배포 보류

2026-12-17에 사용자가 운영 배포를 우선 보류하도록 지시했다. 이후 격리 빌드와
로컬 검증을 계속하되 운영 서비스·카탈로그·설치본에 변경을 적용하지 않는다.
보류 전 읽기 전용 AWS 검사에서는 스택에 지정된 아티팩트 버킷의 이전 릴리스
객체를 확인했으나 버전 설정과 Society 릴리스 버전 목록 조회는 `AccessDenied`였다.
이 버킷이 현재 운영 제품 카탈로그의 실제 버킷인지는 별도로 확인해야 한다.
대체 `iisacc-prod` 프로필의 인증은 만료된 상태였다. 범위를 제한한 읽기 정책은
제안으로만 준비했으며 적용하지 않았다. [읽기 전용 검사](../../../Service/iisacc.com/build/classification-deployment-readonly-preflight-20261217.json)와
[정책안](../../../Service/iisacc.com/build/classification-aws-readonly-policy-proposal-20261217.json)을 보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 20:17 KST · 사용자의 운영 배포 보류와 읽기 전용 검사 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T20:17:01+09:00 | 배포 보류, 버킷 접근 거부와 제안 정책의 미적용을 구분한다.

### 최신 격리 제품 빌드와 iOS 개인정보 확인 범위

최신 공급자와 Helper를 선택한 macOS arm64 및 iOS arm64 기기용 Society
제품의 격리 iiSDKBuilder 빌드가 성공했다. macOS의 Society·Daemon·Uninstaller
번들은 개발용 임시 서명이고, iOS 앱과 두 확장은 서명과 프로비저닝 파일이 없는
개발 산출물이다. 빌드에 지정한 0.1.10은 로컬 검증용이며 새 배포 버전으로
확정하지 않았다. 패키징·기기 설치·실행·운영 배포는 요청하지 않았다.
[macOS 빌드](../build/iiSDKBuilder/classification-recovery-product-macos-v2-20261217/report.json)와
[iOS 빌드](../build/iiSDKBuilder/classification-recovery-product-ios-20261217/report.json)를 보존한다.

macOS 세 번들에서 선택한 Helper·웹서버·파일 공급자·SQLite·Core의 보이는
arm64 실행 코드 15건이 각 선택 입력과 일치했다. iOS 앱에 포함된 파일 공급자
프레임워크 다섯 개의 실행 코드도 선택한 입력과 일치했고 앱 본체에는 새 Helper
분류 동기화 심벌이 보였다. 이는 실행 코드 영역과 심벌 이름의 정적 대조이며
전체 데이터, 실행 시 ABI, 모든 라이브러리의 동작 또는 실제 동기화를 증명하지
않는다. iOS 빌드 후 검사는 주 앱 프로세스의 네이티브 진입점, 별도 Qt Core
부재와 보이는 SQLite 단일 런타임을 확인했다. 별도 확장 프로세스와 보이지 않는
구현은 이 SQLite 검사에 포함되지 않는다. [macOS 코드 대조](../build/classification-recovery-product-macos-code-comparison-20261217.json)와
[iOS 코드 대조](../build/classification-recovery-product-ios-code-comparison-20261217.json)를 참고한다.

새 iOS 번들의 앱·프레임워크·확장 25개를 검사했을 때 `PrivacyInfo.xcprivacy`는
발견되지 않았다. 보이는 가져오기 심벌은 파일 메타데이터 후보가 10개 이미지,
디스크 공간 후보가 2개, 시스템 부팅 시간 후보가 2개, 사용자 기본 설정 후보가
1개 이미지에서 관찰되었다. 이는 해당 API의 실제 호출, 모든 동적 호출 또는
수집되는 자료를 확정하는 검사가 아니다. [정적 검사](../build/classification-recovery-ios-privacy-static-20261217.json)를 보존한다.

포함된 SQLite의 소스에는 파일시스템 종류·읽기 전용 여부와 잠금 방식을 판단하기
위한 `statfs`·`fstatfs` 경로가 있다. 이 후보 바이너리가 각 경로를 실제로
호출하는지는 확인하지 않았다. [Apple DTS의 관련 설명](https://developer.apple.com/forums/thread/861564)은
이 목적 자체를 설명하는 승인된 디스크 공간 사유가 현재 목록에 없다고 밝힌다.
별도로 동기화 업로드 코드에는 공간 부족을 확인하고 오류를 반환하는 경로가 있으나,
iOS에서의 실제 호출과 그 응답의 적용 범위도 확인해야 한다. 각 번들의 실제 사용과
자료 처리, 승인 가능한 사유 및 매니페스트 배치를 확인하기 전에는 선언값을
추정하거나 스토어 제출 준비가 끝났다고 표시하지 않는다. 시스템 SQLite로의 전환도
공유 런타임과 WAL 안전성의 별도 검증 없이 적용하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-17 20:23 KST · 격리 제품 빌드와 iOS 개인정보 정적 검사의 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T20:23:45+09:00 | 두 제품 빌드·코드 대조와 매니페스트 부재, SQLite 사용 사유의 미해결을 구분한다.

### macOS 제품 동기화 시험 범위

최신 공급자와 Helper를 선택한 macOS 제품 빌드의 동기화 관련 CTest 10개를
선택해 실행했다. 처음에는 6개가 통과했고 `Society.SyncOwnership`과
`Society.LanRelayFallback`은 기존 시간 제한에서 종료되었다. 이 두 시험을 다른
빌드 없이 각각 기존 제한 그대로 다시 실행해 통과했으므로, 최초 실행과 재시도를
합쳐 8개가 통과한 것이다. 최초 시간 초과의 원인은 확정하지 않았다.
통과한 `Society.DesktopPrivateNetwork`에는 합성 계정으로 세 데스크톱이 하나의
호스트를 통해 동기화하는 사례가 포함된다. 이 시험들은 실제 계정·설치 앱이나
운영 서비스의 실기기 검증을 뜻하지 않는다.

`Society.ClientOnlyNetwork`와 `Society.ClientManagedRelayDiscovery`는 시험 실행
전에 동적 라이브러리를 찾지 못해 중단되었다. 시험 실행 파일이 사용하는 기존
LVRS 라이브러리는 옛 파일 공급자의 `libiiFileProvider.0.4.dylib`을 요구하지만
현재 제품 빌드가 선택한 공급자는 0.8 계열이다. 별도로 발견된 옛 라이브러리는
현재 빌드와 SQLite 연결 방식도 다르므로 이를 함께 적재해 시험을 통과시키지
않았다. 해당 두 시험은 미검증이며, 이 시험용 로더 오류만으로 제품 앱의 성공이나
실패를 단정하지 않는다. [최초 실행](../build/classification-recovery-product-macos-tests-20261217.log),
[소유권 재시도](../build/classification-recovery-product-sync-ownership-retry-20261217.log),
[LAN 중계 재시도](../build/classification-recovery-product-lan-relay-retry-20261217.log)를
보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 20:41 KST · macOS 제품 동기화 시험과 레거시 로더 실패의 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T20:41:52+09:00 | 최초 실행과 재시도 결과 및 남은 시험 로더 실패를 구분한다.

### 저장소 관련 시험용 빌드와 재시도

기존 macOS 시험 빌드는 공개 우산 헤더가 빠진 iiJson 패키지를 선택해
`iiJson` 헤더를 찾지 못했다. 동일한 라이브러리를 포함하면서 공개 헤더와 가져오기
설정이 완전한 패키지를 지정한 별도 iiSDKBuilder 구성에서 기존
`SocietyStorageMainViewTests`와 `SocietyNativeThumbnailBindingTests`를 수정 없이
컴파일하고 연결했다. 두 대상의 빌드 단계는 성공했으며, 이후 자동으로 시작된
중복 제품 전체 빌드는 앞서 성공한 제품 빌드와 중복되어 의도적으로 중단했다.
따라서 이 시험 전용 iiSDKBuilder 전체 보고서는 중단으로 실패 상태이고 제품
전체 빌드 성공 근거는 앞 절의 별도 보고서이다. [시험 대상 빌드 기록](../build/iiSDKBuilder/classification-recovery-storage-tests-macos-20261217/kits/macos-arm64/Release/logs/app/build.log)과
[시험 전용 보고서](../build/iiSDKBuilder/classification-recovery-storage-tests-macos-20261217/report.json)를 보존한다.

이 시험 전용 빌드의 최초 CTest에서 저장소 화면과 썸네일 연결은 통과했으나
썸네일 작업자의 활성 디코딩 취소 검사는 실패했다. 이후 다른 빌드 없이 기존 제한을
유지한 독립 재실행에서는 작업자와 연결 검사가 모두 통과했다. 최초 실패 원인은
확정하지 않았다. 시험 리소스 디렉터리는 CTest 정리 단계에서 제거되었다.
[최초 시험](../build/classification-recovery-storage-tests-ctest-20261217.log)과
[독립 재시도](../build/classification-recovery-thumbnail-tests-isolated-retry-20261217.log)를
보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 20:50 KST · 저장소 시험용 빌드와 최초 실패·재시도를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T20:50:35+09:00 | iiJson 입력 교정, 의도적으로 중단한 중복 빌드 및 저장소 시험 결과를 구분한다.

### iOS 저장소 확인 경로의 추가 정적 분석

동기화 저장소를 여는 `Replica::open`은 Qt `QStorageInfo`로 파일시스템
종류를 확인한다. 선택된 iOS Qt 6.8.3 arm64 아카이브에서는 해당 정보의
초기화가 `statfs`를 호출하는 관계가 보이며, 앱에도 `QStorageInfo`와 `statfs`
심벌이 포함되어 있다. Qt의 같은 버전 [공개 소스](https://github.com/qt/qtbase/blob/v6.8.3/src/corelib/io/qstorageinfo_mac.cpp)는
초기화 시 볼륨 용량 속성도 읽지만, 이 배포 아카이브와 공개 소스의 완전한
일치는 별도로 검증하지 않았다. 이는 기기 실행 추적이 아닌 정적 분석이다.

따라서 시스템 SQLite로 전환하더라도 Qt의 해당 경로와 Helper 업로드의
`fstatvfs` 참조가 함께 제거된다고 볼 수 없다. 기본 iOS 제품은 클라이언트
역할이지만, 호스트 업로드 API가 공간 부족 응답을 만들 수 있는 코드도 포함되어
있다. 실제 실행 여부와 응답의 기기 밖 전달은 아직 확인하지 않았다.
파일시스템 판별 실패의 안전한 처리와 Apple의 사유·전달 제한은 각각 확인해야
하며, 승인 사유를 추정하거나 스토어 제출 준비 완료로 표시하지 않는다.
[정적 분석 기록](../build/classification-ios-qt-storage-audit-20261217.json),
[arm64 코드 발췌](../build/classification-ios-qt-storage-disassembly-excerpt-20261217.log),
[Helper 검토 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md)을 보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 21:06 KST · iOS Qt 저장소 확인 경로를 SQLite와 구분해 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T21:06:02+09:00 | Qt의 statfs 정적 호출과 업로드 공간 검사, 실행·제출 미검증을 구분한다.

### 레거시 네트워크 시험의 연결 의존성 정적 대조

기존 `SocietyClientOnlyNetworkTests` 실행 파일은 `libLVRS.dylib`과 파일
공급자 0.8을 직접 요구한다. 해당 LVRS 바이너리는 파일 공급자 0.4를 요구하고
시스템 SQLite도 연결 의존성에 포함한다. 이 Mac의 기존 0.4 라이브러리는
실제 버전 0.7.3이며 시스템 SQLite를 참조한다. 선택한 새 0.8 공급자는 공통
번들 SQLite를 참조한다. 두 SQLite 런타임과 서로 다른 공급자 세대를 같은 시험
프로세스에 추가하는 것은 동기화 저널의 일관성을 입증하는 방법이 아니다.

LVRS가 옛 공급자에 요구하는 심벌 이름 8개는 새 공급자의 내보내기에도 보인다.
그러나 이름 일치는 C++ 객체 배치·소유권·ABI·실행 동작의 호환성을 증명하지
않는다. 현재 `SDK/LVRS`에는 로컬 소스 프로젝트가 없으며 Workspace의 저장소
목록에 기록된 원격 커밋이 이 LVRS 바이너리의 빌드 원본인지도 확인하지 못했다.
바이너리 재연결, 대체 라이브러리 주입과 재실행은 하지 않았고 두 기존 시험은
미검증으로 유지한다. [라이브러리 대조 기록](../build/classification-legacy-lvrs-link-audit-20261217.json)을
보존한다.

---
수정: Codex (GPT-6) · 2026-12-17 21:08 KST · 레거시 시험의 파일 공급자와 SQLite 의존성을 정적으로 대조한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T21:08:59+09:00 | 두 공급자 세대와 심벌 이름 일치의 한계, LVRS 원본 미확인을 기록한다.

### Apple 저장소 조회 실패 처리의 SDK 갱신

Helper 소스는 macOS·iOS에서 파일시스템 종류를 확인하지 못하면 동기화
컨테이너와 저널을 열기 전 기존 로컬 저장소 오류로 거절한다. 기존 로컬 데이터
보존과 정상 로컬 컨테이너 열기는 합성 회귀로 확인했다. 존재하는 볼륨의
일시적인 조회 오류나 iOS 실기기 동작은 재현하지 않았다. 다른 POSIX 플랫폼의
빈 종류 처리와 iOS 개인정보 선언 문제는 그대로 남아 있다.

갱신된 Helper의 macOS·iOS 격리 빌드와 macOS 동기화 회귀 46건이 통과했다.
이 절의 새 Helper는 앞서 빌드한 제품 번들에 다시 연결하거나 설치하지 않았으며,
이전 실기기 결과도 이 변경의 검증이 아니다. 최초 로더 실패와 재시도, 실제
SQLite 로더 관찰의 범위는 [Helper 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md)을
따른다. 운영 배포는 계속 보류한다.

---
수정: Codex (GPT-6) · 2026-12-17 21:43 KST · Apple 저장소 조회 실패 처리와 제품 미적용 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T21:43:14+09:00 | Helper 빌드·회귀와 이전 제품·실기기 산출물의 차이를 기록한다.
