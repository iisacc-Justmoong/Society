# Society 자체 서버와 NAS 호스팅

Society는 로컬 네트워크를 포함하는 계정 기반 기기 동기화 시스템이다. 같은 계정의 Society 앱과 SocietyDaemon이 컨테이너를 교환한다. NAS, 데스크톱, 별도 서버는 동일한 호스트 역할을 수행할 수 있다. Dreamscapes 등 소비 앱은 각 기기의 동기화된 로컬 컨테이너를 사용한다.

- 배치: 같은 LAN의 기기; 연결 방법: Bonjour/NSD 자동 페어링과 직접 TLS; 컨테이너 제공자: Society 데스크톱
- 배치: NAS에 자체 호스팅; 연결 방법: NAS의 WebSocket 서버에 같은 계정으로 접속; 컨테이너 제공자: NAS의 SocietyDaemon
- 배치: 인터넷의 자체 웹서버; 연결 방법: TLS reverse proxy와 WebSocket 중계; 컨테이너 제공자: 데스크톱 또는 별도 SocietyDaemon
- 배치: 로컬·원격 혼합; 연결 방법: 인증된 서버 목록의 로컬 TLS 주소를 우선 시도하고 원격 중계로 전환; 컨테이너 제공자: 동일한 기본 호스트

NAS의 SMB/NFS 폴더만 지정하는 것이 이 프로토콜의 서버를 만드는 것은 아니다. 지원 OS와 CPU용 SocietyDaemon 및 SDK 런타임을 NAS에 배치하여 컨테이너 소유 프로세스를 실행한다. 동일 컨테이너를 여러 호스트 프로세스가 공유 마운트해 동시에 소유하지 않는다. 일반 웹사이트도 Society WebSocket 프로토콜 구현 없이는 연결 대상이 아니다.

LAN 호스트 요청은 연결을 맺은 뒤에도 현재 계정의 기본 호스트와 등록 컨테이너가
실제로 제공 중인 저장소와 일치할 때만 처리한다. 호스트가 새 등록 컨테이너를
받아들인 시점부터 연결 종료 알림이 아직 처리되지 않은 동안에도 이전 저장소에
대한 새 읽기와 쓰기를 거절한다. 계정 서비스의 변경을 호스트가 아직 받아들이지
못한 기간이나 이미 완료된 요청의 되돌리기까지 보장하는 것은 아니다.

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


### Apple 저장소 확인 변경을 포함한 제품 격리 검증

Apple 저장소 종류를 확인하지 못할 때 동기화를 안전하게 거절하는 최신
Helper를 선택하여 macOS arm64와 iOS arm64 기기용 Society 제품을 각각
iiSDKBuilder로 격리 빌드했다. 두 빌드의 보고서는 성공이며 패키징·설치·실행과
운영 배포는 요청하지 않았다. macOS의 Society·Daemon·Uninstaller 세 번들은
임시 서명 검증에 통과했다. 이 서명은 정식 배포 서명이나 공증이 아니다.
[iOS 빌드](../build/iiSDKBuilder/apple-volume-product-ios-20261217/report.json)와
[macOS 빌드](../build/iiSDKBuilder/apple-volume-product-macos-20261217/report.json)를
보존한다.

macOS 번들에 포함된 선택 라이브러리의 arm64 실행 코드 영역 15건은 각각
선택 입력과 일치했다. iOS에서는 새 Helper의 `Replica::open` 객체 코드와 제품
실행 파일을 비교해 재배치 바이트를 제외한 9,564바이트가 일치했으며, 새
객체를 이전 제품에 비교하는 대조에서는 8,447바이트가 달랐다. 재배치 영역과
전체 데이터·ABI·실제 실행은 이 검사로 확인되지 않는다. [macOS 대조](../build/apple-volume-product-macos-code-comparison-20261217.json)와
[iOS 대조](../build/apple-volume-product-ios-replica-code-comparison-20261217.json)를
보존한다.

최신 macOS 제품의 선택 회귀 8개가 한 번의 실행에서 모두 통과했고 시험
설정·정리 두 단계도 통과했다. 여기에는 합성 계정과 로컬 중계를 이용한 계정
격리, LAN 경로 실패 시 중계 전환, 세 데스크톱의 호스트 경유 수렴이 포함된다.
최신 Helper의 동기화 회귀 46개와 계정·중계 수명 관련 회귀 7개도 통과했다.
시험용 데이터 디렉터리는 정리되었다. [제품 시험](../build/apple-volume-product-macos-selected-ctest-20261217.log),
[Helper 계정 시험](../../../SDK/iiSocietyHelper/build/apple-volume-check-account-relay-ctest-20261217.log)과
[검증 기록](../build/apple-volume-product-validation-20261217.json)을 보존한다.

기존 LVRS와 파일 공급자 세대가 맞지 않는 클라이언트 전용 시험 두 개는 여전히
미검증이다. 새 iOS 번들에서도 개인정보 매니페스트는 발견되지 않았고 서명과
프로비저닝도 없다. API의 실제 호출과 Apple 승인 사유·선언 위치 검토가 남아
있으므로 스토어 제출 준비나 최신 후보의 기기 동작을 확정하지 않는다. 앞서
확인한 iPad 파일 전송은 이전 시험 빌드의 결과이다. Windows의 분류 편집은
계속 안전하게 거절되며 최신 변경의 실기기 검증은 없다. 운영 배포 보류도
유지한다.

---
수정: Codex (GPT-6) · 2026-12-17 23:09 KST · 최신 Helper의 제품 빌드와 정적 대조 및 계정 회귀를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-17T23:09:59+09:00 | 격리 제품 빌드, 회귀 시험, iOS 개인정보와 운영 보류의 범위를 구분한다.


### 클라이언트 회귀의 공급자 라이브러리 선택

기존 macOS 클라이언트 회귀가 시작되기 전 실패한 이유를 추적했다. 기존
패키지의 LVRS 바이너리는 파일 공급자 0.4를 직접 요구하는 반면, 현재 시험
입력은 0.8을 사용한다. 이 바이너리는 교체하지 않았다. 별도의 회귀 시험용
LVRS는 저장소의 `38ffc84c98316b3dfe40936dc2e2bfc5924e7391` 소스와
리소스로 빌드했다. 이 스냅샷의 파일 4,095개와 실행 권한은 해당 Git 트리에
대조했다. 설치된 패키지와 비교할 수 있는 헤더·QML·CMake 보조 파일
139개 중 138개는 같았고 헤더 하나는 달랐다. 따라서 이 후보가 기존 패키지
바이너리와 동일하다고 보지 않는다. [소스 확인](../build/legacy-lvrs-source-provenance-20261217.json)과
[직접 의존성 검사](../build/legacy-lvrs-provider-link-audit-20261217.json)를 보존한다.

새 시험용 LVRS를 사용한 첫 실행도 파일 공급자 카탈로그를 이전 경로에서
로드해 `replicaEdit` 심벌을 찾지 못했다. 세 네트워크 회귀가 macOS에서
선택된 파일 공급자 경로를 우선하도록 CMake 시험 환경을 수정하고, 이
설정이 유지되는지 검사하는 회귀를 추가했다. 새로운 검사는 수정 전 설정에
대해 실패하고 수정 후 설정에 대해 통과했다. 기존 클라이언트 시험의 기대값은
변경하지 않았다. [최초 로더 오류](../build/legacy-lvrs-client-managed-loader-test-20261217.log),
[설정 수정 전](../build/legacy-client-provider-fixture-red-20261217.log),
[설정 수정 후](../build/legacy-client-provider-fixture-green-20261217.log)를 보존한다.

수정 후 선택한 LVRS와 최신 Helper를 사용하는 macOS 제품 전체 격리 빌드가
iiSDKBuilder에서 성공했다. 별도 네트워크 시험 실행 파일도 빌드했다. 첫
제품 빌드 시도는 요청한 시험 실행 파일을 만든 뒤 중복되는 전체 앱 빌드를
의도적으로 취소했으므로 성공한 전체 빌드가 아니며, 이후 수정된 별도 빌드가
전체 성공한 결과이다. 계정 중계 탐색, 클라이언트 전체, 사진 연동과 시험 환경
회귀가 각각 통과했고 두 시험 실행에 수반된 설정·정리 단계도 통과했다. 시험
출력 디렉터리는 정리되었다. [전체 빌드](../build/iiSDKBuilder/legacy-lvrs-client-product-fixed-macos-20261217/report.json),
[중계 시험과 로더 추적](../build/legacy-lvrs-client-managed-fixed-loader-test-20261217.log),
[나머지 회귀](../build/legacy-lvrs-client-fixed-regression-20261217.log),
[검증 요약](../build/legacy-lvrs-client-fixed-validation-20261217.json)을 보존한다.

중계 시험 프로세스에서는 새 시험용 LVRS와 선택된 0.8 공급자·카탈로그·
SQLite가 확인되었고 이전 공급자 경로는 관찰되지 않았다. 시스템 SQLite도
별도로 로드되므로 이 기록은 모든 호출의 출처, 동적 심벌 조회 또는 데이터베이스
핸들의 분리를 증명하지 않는다. [실행 로더 확인](../build/legacy-lvrs-client-fixed-loader-audit-20261217.json)을
보존한다. 이 결과는 시험용 후보를 선택한 격리 환경의 결과이며 기존 패키지의
LVRS 호환성 문제를 영구 수정하거나 설치 앱을 갱신한 것은 아니다. 최신 후보의
iPad·서로 다른 인터넷망 실기기 검증과 iOS 개인정보 매니페스트·필수 사유
분석 및 정식 서명은 여전히 미완료이다. 운영 배포 보류도 유지한다.

---
수정: Codex (GPT-6) · 2026-12-18 00:41 KST · 클라이언트 회귀의 공급자 선택과 격리 검증 결과를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T00:41:20+09:00 | 시험용 LVRS의 출처, 로더 수정, 회귀와 남은 배포 제한을 기록한다.

### 동기화 경계와 2026-12-18 격리 검증

현재 Helper는 공개 저장 섹션의 파일과 허용된 분류 문서를 동기화한다.
내부 제어 파일은 현재 전송 목록과 수신 파일에서 제외하며, 예전 저널에
남은 관련 이력은 삭제하지 않고 해시 연결 검증을 위해 보존한다. 과거
이력의 경로·해시 메타데이터는 인증된 상대에게 전달될 수 있다. 자세한
이전 형식과 커서 처리는 [Helper 동기화 계약](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md)을 따른다.

이 범위를 컨테이너 전체의 의미 정보와 작업 이력까지 동기화한 것으로
해석하지 않는다. 일반 주소의 시멘틱 관계와 메타데이터는 컨테이너의
`.society-file-provider/store/objects.sqlite3`에 기록되는데, 현재 Helper의
공개 섹션 검색과 파일 전송은 이 내부 ObjectStore를 동기화하지 않는다.
이는 소스의 저장 경로와 검색 범위를 대조한 결과이며 사용자 데이터를
열거나 실제 의미 관계의 기기 간 이동을 시험한 결과는 아니다. 서로 다른
기기의 ObjectStore를 임의로 복사하거나 덮어쓰지 않으며, 호스트 권한,
revision·충돌 처리와 기기별 파일 식별자를 보존하는 별도 동기화 계약과
구현이 남아 있다. 프로젝트 패키지 내부의 별도 그래프가 모든 파일과 함께
원자적으로 동기화되는지도 이 관찰만으로 판단하지 않는다.

최종 Helper를 연결한 macOS·iOS 제품의 격리 iiSDKBuilder 빌드가
성공했다. macOS Society와 Daemon 번들의 Helper 코드 영역은 선택한
라이브러리와 일치했고 세 번들의 임시 서명 검증이 통과했다. iOS 후보의
여섯 함수는 재배치 바이트를 제외한 코드가 선택한 정적 라이브러리와
일치했다. 정적 대조는 재배치 대상, 실행 동작이나 기기 호환성의 증명이
아니다. iOS 후보는 서명되지 않았고 `PrivacyInfo.xcprivacy`가 발견되지
않았으므로 필수 사유와 선언 검토가 남아 있다.

macOS 제품의 합성 계정 회귀 첫 실행은 준비·정리를 포함한 9개 중 8개가
통과했다. 여러 기기의 동기화와 중계 사례는 통과했으나, 호스트의 첫
파일 페이지 사례는 128개 대신 0개를 관찰해 실패했다. 해당 사례의 단독
실행과 전체 데스크톱 네트워크 묶음의 재시험은 통과했지만 최초 실패
원인은 확인되지 않았다. 단독 재시험의 첫 준비는 CTest가 지정한 공급자
로더 경로를 재현하지 않아 시작되지 않았으며, 그 경로를 적용한 재시도만
유효하다. [제품 검증 기록](../build/sync-control-boundary-product-validation-20261218.json)은
첫 실패, 재시험, 빌드와 정적 대조를 구분한다.

이전 Test 8의 같은 LAN 및 서로 다른 인터넷망 양방향 파일 해시 확인은
그 당시 시험 빌드에 대한 결과이다. 이번 최신 후보는 실제 기기에서
검증하지 않았고 설치 앱, App Store 또는 운영 중계를 갱신하지 않았다.
사용자의 운영 배포 보류도 유지한다.

---
수정: Codex (GPT-6) · 2026-12-18 02:22 KST · 내부 기록의 동기화 범위와 제품 검증·실패 이력을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T02:22:00+09:00 | ObjectStore 동기화의 미구현 범위, 플랫폼 후보와 제품 회귀의 실패·재시험을 구분한다.

### 원격 목록 페이지의 정합성

호스트가 첫 페이지를 읽는 동안 디렉터리가 변경되어 `drive_directory_changed`를
반환하면, 커서가 없거나 비어 있고 `version`이 지정되지 않은 요청은 기존 요청
기한 안에서 최대 네 번 재시도한다. 재시도마다 새 멱등성 토큰을 사용해 이전
응답이 재생되지 않도록 한다. 이미 버전과 커서가 고정된 후속 페이지는 다른
디렉터리 상태와 합치지 않고 호스트의 오류를 그대로 반환한다. 초기화는 예약된
재시도도 취소한다.

성공 응답은 버전과 최대 128개의 항목을 검사한다. 항목은 객체여야 하고 허용된
종류, 안전한 이름, 음수가 아닌 크기 문자열을 가져야 한다. 이름은 UTF-8 기준
255바이트 이하여야 하며 디렉터리의 크기는 0이어야 한다. 경로가 제공되면 요청
경로와 항목 이름에 정확히 일치해야 한다. 페이지와 다음 커서가 모두 비어 있지
않으면 커서는 그 페이지의 마지막 이름과 일치해야 한다. 하나라도 잘못되면 부분
목록을 표시하지 않고 `invalid_host_listing`을 반환한다. 잘못된 후속 페이지는
이전에 확정한 커서와 버전을 보존한다. 기존 계약에 따라 빈 페이지의 비어 있지 않은 커서는 허용한다. 이
검사는 호스트가 형식상 일관된 응답에서 항목을 누락하지 않았음을 증명하지는
않는다.

두 새 회귀는 이전 코드에서 각각 첫 페이지 오류의 즉시 종료와 잘못된 항목이
섞인 페이지의 성공 반환을 재현했고, 수정 후 통과했다. 기존 시험의 기대값은
바꾸지 않았다. 합성 계정과 격리 저장소를 사용한 macOS 선택 CTest는 준비와
정리를 포함해 10건 모두 통과했으며 시험 디렉터리도 정리되었다. 세 데스크톱의
호스트 경유 동기화, 클라이언트 전용 연결과 계정 격리도 이 선택 범위에 있다.
앞서 관찰한 파일 목록의 일회성 실패 원인은 확인되지 않았으므로 이번에 별도로
재현한 디렉터리 변경 오류가 그 원인이었다고 단정하지 않는다.
[첫 페이지 수정 전 시험](../build/first-page-retry-red-20261218.log),
[잘못된 페이지 수정 전 시험](../build/malformed-page-red-20261218.log),
[제품 회귀](../build/first-page-retry-product-macos-tests-20261218.log)와
[검증 기록](../build/first-page-retry-validation-20261218.json)을 보존한다.

당시 최종 소스의 macOS와 iOS 제품 격리 iiSDKBuilder 빌드가 성공했다. 두 후보의
요청·재시도·응답 함수는 해당 플랫폼 객체 파일과 재배치 바이트를 제외한 코드가
일치했다. macOS Society·Daemon·Uninstaller의 임시 서명 검증도 통과했다.
이 정적 대조는 재배치 대상이나 실행 동작을 증명하지 않는다. iOS 후보에는
서명이 없고 개인정보 매니페스트도 발견되지 않아 필수 사유 API와 스토어 배포
검토가 남아 있다. 이전 Test 8의 실기기 결과를 이번 후보의 검증으로 대체하지
않는다. 내부 ObjectStore의 시멘틱 관계와 이력 동기화도 미구현 범위이다.
운영 배포 보류는 유지하며 설치 앱, App Store와 운영 중계는 갱신하지 않았다.

---
수정: Codex (GPT-6) · 2026-12-18 03:09 KST · 원격 목록의 재시도와 페이지 검증 및 격리 검증 결과를 기록한다.
수정: Codex (GPT-6) · 2026-12-18 03:09 KST · 비어 있는 커서와 후속 페이지의 보존 조건을 명확히 한다.
수정: Codex (GPT-6) · 2026-12-18 04:05 KST · 호스트 목록의 현재 이름 길이 제한을 반영한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T03:09:02+09:00 | 첫 페이지의 제한된 재시도, 잘못된 목록의 원자적 거부와 검증 범위를 기록한다.
- 변경: Codex | 2026-12-18T03:09:51+09:00 | 마지막 페이지의 빈 커서와 후속 페이지의 보존 조건을 명확히 한다.
- 변경: Codex | 2026-12-18T04:05:00+09:00 | 호스트 목록에서 허용하는 UTF-8 이름 길이를 현재 구현에 맞춘다.

### 긴 이름과 생성 경로의 정합성 검증

동기화와 직접 호스트 목록은 경로 구성 요소를 UTF-8 255바이트까지 허용한다.
기존 220바이트 자산에 파일 공급자가 붙인 `.iisacc.json` 분류 문서도 복제할 수
있다. 일반 논리 경로의 상한은 3,500 UTF-16 코드 단위이고, Files 업로드와 직접
생성은 `files/`를 포함한 논리 경로가 이 상한을 넘으면 게시 전에 거부한다.
기존 파일의 조회 범위는 유지한다. 실제 파일 시스템이 더 짧은 한도를 둘 수 있다.

합성 계정과 격리 컨테이너를 사용한 macOS 제품 선택 CTest는 준비·정리 포함
10건 모두 통과했고 시험 디렉터리도 정리되었다. 목록 처리 시험은 255바이트
ASCII·다중 바이트 이름과 256바이트 이름의 거부를 포함한다. Helper의 최종
선택 회귀 4건도 통과했다. Helper의 기존 직접 목록 회귀는 LAN과 중계에서
간헐적으로 실패했으며, 별도 진단에서는 재현되지 않아 원인을 확정하지 못했다.
새 긴 이름 직결 시험의 분류 문서 표시 기대는 기존 비공개 목록 계약과 충돌하여
정정 승인을 기다린다. 이 두 미해결 항목은 위의 제품 회귀 통과에 포함하지 않는다.

macOS와 iOS 제품의 최종 격리 iiSDKBuilder 빌드가 성공했다. macOS Society와
Daemon에 포함된 Helper 코드 영역은 격리 설치본과 일치했고 Society·Daemon·
Uninstaller의 임시 서명 검증이 통과했다. iOS 후보는 변경된 Helper 함수와 제품
목록 처리 함수가 해당 객체의 재배치 부분을 제외하고 일치했다. 이 정적 대조는
재배치 대상이나 실행 동작을 증명하지 않는다. iOS 후보는 미서명 상태이고
`PrivacyInfo.xcprivacy`가 발견되지 않아 스토어 제출 검토가 남아 있다.

분류 대상 경로의 각 구성 요소는 여전히 220바이트로 제한되며, Files 전용
업로드는 분류 등록 실패 시 게시된 원본을 보존하고 `received_but_index_failed`를
반환할 수 있다. 이 업로드의 8 GiB 상한, 혼합 버전 호환성, 일반 주소의
ObjectStore 의미 관계·이력 동기화는 별도 제한이다. 이전 Test 8에서 확인한
실기기 파일 전송은 이번 후보의 검증이 아니다. 운영 배포는 계속 보류하고
설치 앱과 실제 사용자 컨테이너는 변경하지 않았다.

[제품 회귀](../build/long-path-product-macos-tests-20261218.log),
[macOS 정적 검증](../build/long-path-macos-product-static-validation-20261218.json),
[iOS 정적 검증](../build/long-path-ios-product-static-validation-20261218.json)과
[Helper의 시험·제한 기록](../../../SDK/iiSocietyHelper/docs/Sync/README.md#긴-파일-이름과-생성-경로의-동기화-계약)을 참고한다.

---
수정: Codex (GPT-6) · 2026-12-18 04:55 KST · 긴 이름·생성 경로의 구현 및 검증 범위와 남은 제한을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T04:55:11+09:00 | 파일명·경로 경계, 플랫폼 후보, 회귀 실패와 배포 보류를 구분한다.

---
수정: Codex (GPT-6) · 2026-12-18 06:07 KST · 계정의 등록 컨테이너 변경 중 호스트 요청을 거절하는 계약을 정의한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T06:07:07+09:00 | LAN 호스트의 등록 컨테이너 변경 시 요청 인가 요구사항을 기록한다.

## 2026-12-18 LAN 호스트의 계정 변경 중 요청 경계

LAN 호스트는 요청을 처리하기 직전 연결을 시작한 계정 객체와 선택 세대, 기기,
로그인 세션, 계정 범위, 기본 호스트, 등록 컨테이너와 로컬 선택 경로를 다시
대조한다. 제공 중인 저장소의 식별자가 현재 등록과 다르거나 저장소가 준비되지
않았으면 `account_host_mismatch`로 거절한다. 계정 권한이 그대로인 상태에서
관리형 중계 주소만 바뀌는 것은 LAN 요청을 거절하는 이유가 아니다.

합성 계정과 loopback LAN 시험은 같은 계정의 기존 연결이 살아 있는 상태에서
등록 컨테이너를 변경하고, 컨트롤러의 연결 종료 알림보다 앞선 중첩 이벤트 처리에서
이전 저장소에 읽기와 쓰기를 요청한다. 수정 전에는 읽기가 성공하여 시험이
실패했고, 수정 후 두 요청이 거절되고 원본과 기존 파일이 보존되었다. 기존 계정
격리, 합성 세 기기의 LAN·중계 병행 동기화 및 중계 변경 후 LAN 유지 회귀를
포함한 네 시험과 준비·정리 단계도 통과했다. 실제 계정·기기·운영 서비스는 이
시험에 사용하지 않았다. [수정 전 결과](../build/lan-account-container-red-20261218.log)와
[수정 후 회귀](../build/lan-account-container-regression-20261218.log)를 보존한다.

---
수정: Codex (GPT-6) · 2026-12-18 06:28 KST · LAN 요청의 계정·컨테이너 재검증과 합성 회귀 결과를 반영한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T06:28:54+09:00 | 등록 변경 재진입 경계, 중계 독립성 및 수정 전후 시험 범위를 기록한다.

## 2026-12-18 LAN 요청 경계의 빌드와 회귀

같은 소스로 iiSDKBuilder의 macOS arm64, iOS arm64 및 Windows x64 제품
빌드가 성공했다. 이 산출물은 빌드 디렉터리의 후보이며 실행, 설치 및 배포하지
않았다. iOS의 실제 업데이트 적용은 App Store가 담당한다. macOS 후보의 Society
번들에 든 Helper와 Core의 `__TEXT,__text` 코드 영역은 각각 빌드에서 선택한
라이브러리와 일치했다. 이는 해당 코드 영역의 비교이며 라이브러리 전체나 실제
설치본의 동작이 일치한다는 뜻은 아니다.

이번 iOS 후보는 서명하지 않았으며 번들 안에서 `PrivacyInfo.xcprivacy`를
찾지 못했다. App Store 제출 전 배포 서명과 프라이버시 매니페스트 요건을
검토해야 한다. 이는 스토어 제출이나 심사 결과가 아닌
[정적 확인](../build/lan-host-authority-ios-static-store-review-20261218.json)이다.

최종 macOS 빌드에서 네트워크 시험을 다시 빌드했다. 첫 CTest 실행의 동적
로더 기록은 선택한 Helper와 기존 Core가 로드되었음을 보여 주었다. 따라서 원래
네 시험과 준비·정리 정의를 일회성 CTest 검증에 사용하되 선택한 Core 경로를
앞에 두고 다시 실행했다. 동적 로더에서 네 시험 모두 선택한 Core와 Helper를
확인했으며 준비·정리를 포함해 6/6이 통과했다. 이 시험은 합성 계정과 로컬
프로세스를 사용하므로 최신 빌드의 실기기 또는 전체 제품 회귀를 뜻하지 않는다.
[로더와 회귀 기록](../build/lan-host-authority-product-selected-core-regression-20261218.log)과
[코드 영역 비교](../build/lan-host-authority-macos-bundle-validation-20261218.json)를 보존한다.

요청별 인가는 호스트가 이미 관측한 계정 상태를 기준으로 한다. 서버의 등록 변경을
아직 받지 못한 기간까지 즉시 감지하거나 이미 끝난 요청을 되돌리는 보장은 없다.
현재 변경은 소스와 빌드 산출물에만 있으며 실행 중인 호스트나 설치된 제품에는
적용되지 않았다. 운영 배포는 사용자의 지시에 따라 보류한다. 의미 정보와 객체
이력의 기기 간 동기화는 [별도 요구사항](SemanticRelations.md#여러-기기의-의미-정보와-이력-동기화-요구사항)에
기록된 미구현 범위로 남는다.

---
수정: Codex (GPT-6) · 2026-12-18 07:10 KST · 플랫폼 빌드, 선택한 런타임의 회귀와 미배포 범위를 기록한다.
수정: Codex (GPT-6) · 2026-12-18 07:13 KST · iOS 후보의 서명과 프라이버시 매니페스트 정적 확인을 추가한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T07:10:48+09:00 | 세 플랫폼 빌드와 런타임 로더를 확인한 LAN 회귀, 운영 보류 및 미구현 범위를 구분한다.
- 변경: Codex | 2026-12-18T07:13:41+09:00 | 이번 iOS 후보의 미서명 및 프라이버시 매니페스트 정적 확인을 추가한다.

## 2026-12-18 호스트 전송 종료 중 요청 계약

호스트가 전송 종료, 실행 중지, 계정
교체 또는 다른 컨테이너 선택을 시작한 뒤에는 이전 LAN·중계 처리기에 남은
요청이 저장소를 읽거나 변경해서는 안 된다. 종료 알림을 처리하는 직접 관찰자가
중첩 이벤트를 실행하더라도 동일하다. 이후 새로 확정된 전송은 자신의 계정과
컨테이너 권한으로 정상 동작해야 하며, LAN만 종료할 때 독립적인 중계 경로를
함께 취소해서는 안 된다. 이미 완료된 요청의 효과를 되돌린다는 뜻은 아니다.
종료 알림 중 더 새로운 요청이 같은 LAN 호스트를 유지하기로 하여 기존 종료가
취소되면, 동일한 계정과 컨테이너의 기존 연결은 종료 절차가 돌아온 뒤에도
정상 요청을 처리해야 한다. 이 재진입 조건은 별도로 확인한다.

구현은 LAN과 중계의 호스트 요청 세대를 각각 보유한다. 전송 종료가 관찰자에게
알려지기 전에 현재 처리기의 세대를 종료 중으로 표시하여 요청을 차단하고, 실제
전송을 정지하거나 교체할 때 세대를 갱신한다. 종료가 더 새로운 선택에 의해
취소되면 종료 중 표시를 해제하여 기존 권한이 유효한 연결을 계속 사용한다.
관리형 중계가 유지되는 상태에서 자동 LAN만 종료할 때는 LAN만 대상으로 한다.
중계는 요청을 처리하기 직전 계정·기기·세션·등록 컨테이너·선택 경로와 실행
상태도 대조한다. 동기화 대상을 갱신하는 중 관찰자가 권한을 바꾸었을 경우에는
대상 갱신 후 다시 확인한다.

합성 계정과 격리된 로컬 중계·LAN 시험에서 종료 전 읽기와 쓰기가 정상임을
확인했다. 수정 전에는 중계의 실행 중지·컨테이너 변경·계정 교체·연결 해제와
LAN 연결 해제의 다섯 조건 모두에서 종료 알림 중 읽기와 쓰기가 성공했다.
수정 후 다섯 조건에서 모두 거절되었고 원본은 보존되며 종료 중 새 파일은 생성되지 않았다. 관련
LAN·중계 대체, 계정 격리, 새 연결과 세 합성 기기 동기화를 포함한 여섯 CTest는
준비·정리와 함께 8/8이 통과했다. 시험의 동적 로더는 빌드에서 선택한 Core와
Helper를 확인했다. CTest 설정도 선택한 Core를 우선 로드하도록 수정했다.
[수정 전 결과](../build/host-transport-retirement-red-20261218.log)와
[수정 후 회귀](../build/host-transport-retirement-green-regression-20261218.log)를
보존한다. 이는 최신 코드의 실제 기기·운영 검증이나 전체 제품 회귀가 아니다.
기존 시험 빌드 디렉터리의 Daemon 산출물은 이 회귀 준비 중 다시 생성되었으므로,
그 디렉터리의 이전 빌드 보고서는 이전 시점의 증거로 해석한다. 운영 배포는
보류 중이며 실행 중인 호스트와 설치된 제품에는 이 변경을 적용하지 않았다.

처음 적용한 세대 폐기는 종료가 취소된 경우에도 기존 LAN 요청을 계속 거절하는
문제가 있었다. 별도 합성 시험은 기존 읽기와 연결 유지를 확인한 뒤 새 LAN 유지
선택으로 이전 종료를 취소하고, 다시 읽기와 쓰기를 수행한다. 이 시험은 처음에
종료 후 읽기 단계에서 실패했고, 종료 중 표시를 분리한 수정 후 통과했다.
종료 중 거절, 컨테이너 선택 재진입, LAN·중계 대체와 다중 기기 동기화를 함께
실행한 여덟 CTest도 준비·정리를 포함해 10/10이 통과했다.
[수정 전 결과](../build/host-transport-reentrancy-red-20261218.log)와
[수정 후 회귀](../build/host-transport-reentrancy-green-regression-20261218.log)를 보존한다.

---
수정: Codex (GPT-6) · 2026-12-18 07:22 KST · 전송 종료 중 이전 요청의 인가 요구사항을 정의한다.
수정: Codex (GPT-6) · 2026-12-18 07:39 KST · 경로별 요청 세대와 수정 전후 격리 회귀 결과를 반영한다.
수정: Codex (GPT-6) · 2026-12-18 10:47 KST · 종료 취소 후 유지되는 기존 LAN 경로의 요구사항을 추가한다.
수정: Codex (GPT-6) · 2026-12-18 10:55 KST · 취소 가능한 종료 표시와 재진입 회귀 결과를 반영한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T07:22:42+09:00 | 호스트 전송 종료와 재진입 중의 LAN·중계 요청 경계를 구현 전 명세한다.
- 변경: Codex | 2026-12-18T07:39:04+09:00 | 중계·LAN 요청 철회, 선택된 Core 로더와 회귀 범위를 기록한다.
- 변경: Codex | 2026-12-18T10:47:47+09:00 | 더 새로운 LAN 유지 요청이 기존 종료를 취소하는 재진입 계약을 명확히 한다.
- 변경: Codex | 2026-12-18T10:55:20+09:00 | 실제 정지와 취소된 정지의 요청 권한 및 합성 회귀 결과를 구분한다.


### 2026-12-18 호스트 시험의 저장소 격리와 제품 Core 확인

LAN 호스트 계정·컨테이너 검사와 전송 종료 및 종료 취소를 검증하는 세
CTest가 사용자의 저장소 선택과 그룹 경로를 상속할 가능성을 발견했다.
기존 시험에 쓰는 격리 설정을 세 시험에도 명시하고, 현재 선택한 macOS
Core가 공급자 경로보다 먼저 사용되는지 검사한다. 추가 검사는 수정 전
첫 호스트 시험의 빈 컨테이너 경로 설정이 없어 실패했고 수정 후 통과했다.
기존 시험 실행의 상속 환경은 기록되지 않아 그 당시 설정을 소급해
단정하지 않는다. [수정 전 결과](../build/host-transport-fixture-isolation-red-20261218.log)를 보존한다.

합성 저장소·설정·그룹 경로를 상속 환경에 지정해 실행한 네 네트워크 시험과
격리 설정 검사, 준비·정리의 일곱 단계가 모두 통과했다. 가짜 입력의 목록과
내용이 변경되지 않은 것을 확인하고 해당 입력만 제거했다. 네 실행 파일은
각각 해당 시험 빌드에서 선택한 Core와 Helper를 실제로 불러왔다. 결과 취합
스크립트는 상세 CTest 요약 문구의 차이 때문에 처음에는 실패로 종료했으나,
CTest 자체의 성공과 입력 보존을 별도로 다시 검증한 뒤 정리했다.
[회귀 로그](../build/host-transport-fixture-isolation-green-20261218.log)와
[후속 확인 기록](../build/host-transport-fixture-isolation-green-verified-20261218.json)을 보존한다.

제품 후보와 위 시험의 Core 빌드 경로가 달라, 기존 격리 시험 실행 파일에
제품 후보가 선택한 Core와 Helper를 지정한 상태로 다섯 차례 추가 회귀를
실행했다. 호스트 계정·컨테이너 검사, 종료 중 요청 거절, 종료 취소 뒤 기존
연결 유지, 세 합성 기기의 동기화와 모바일 클라이언트의 중계 탐색이
통과했다. 각 시험에서 두 라이브러리의 실제 로드를 확인했고 시험 전후
제품 Core의 해시는 같았다. 이는 제품 앱 번들을 직접 실행한 시험이 아니다.
[제품 Core 회귀](../build/host-transport-product-core-regression-20261218.json)를 보존한다.

최종 호스트 구현과 시험 설정으로 iiSDKBuilder의 macOS arm64, iOS arm64,
Windows x64 제품 빌드가 성공했으며 실행과 배포는 요청하지 않았다. macOS
Society와 Daemon 각각에 포함된 Core·Helper·웹서버·컨테이너·파일 공급자
네이티브 라이브러리의 코드 영역은 선택한 SDK와 일치했다. 세 macOS 빌드
번들의 ad-hoc 서명 검증도 통과했다. 이 대조는 전체 실행 동작을 보증하지
않는다. iOS 빌드 번들은 서명되지 않았고 개인정보 매니페스트가 발견되지
않아 필요한 선언과 정식 서명을 스토어 제출 전에 검토해야 한다.
[macOS 정적 대조](../build/host-transport-fixture-isolation-macos-static-review-20261218.json)와
[iOS 정적 확인](../build/host-transport-fixture-isolation-ios-static-review-20261218.json)을 보존한다.

이 결과는 합성 계정과 시험 저장소를 사용한 자동 검증이다. 이전 Test 8의
실기기 결과는 이번 빌드의 검증이 아니며, 당시 서로 다른 인터넷망 시험의
HTTPS 총량은 개별 데이터의 중계 경로를 증명하지 않는다. 일반 주소의 의미
정보와 객체 이력 동기화는 [미구현 요구사항](SemanticRelations.md#여러-기기의-의미-정보와-이력-동기화-요구사항)으로
남는다. 설치 앱과 실행 중인 호스트는 갱신하지 않았고 운영 배포는 계속
보류한다.

---
수정: Codex (GPT-6) · 2026-12-18 11:43 KST · 시험 저장소 격리와 제품 Core·플랫폼 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T11:43:40+09:00 | 격리 누락과 수정 전후 시험, 제품 Core 회귀, 플랫폼 빌드 및 미배포 범위를 구분한다.


## 2026-12-18 원격 컨테이너 목록의 페이지 정합성

Society의 [원격 컨테이너 접근기](../App/Society/Network/RemoteContainerAccess.cpp)는
호스트가 반환한 하위 디렉터리의 항목이 요청 커서보다 뒤에 있고, 한 페이지
안에서도 호스트와 같은 `QString` 순서로 엄격하게 증가하는지 검사한다. 중복,
역순 또는 이미 본 위치의 항목이 있으면 `invalid_host_listing`으로 페이지
전체를 거부하고 이전에 수락한 버전과 커서를 보존한다. 최상위 섹션은 이름순이
아니므로 페이지 안의 중복을 검사하며, 해당 페이지의 버전이 컨테이너 식별자와
일치하고 비어 있지 않은 다음 페이지 커서를 주장하지 않아야 한다.

이는 응답 형식과 페이지 경계의 검사이다. 호스트가 스스로 누락한 항목이나
빠진 최상위 섹션을 발견할 수 있다는 완전성 증명은 아니다. 기존 시험 계약에
따라 하위 목록에서 항목이 없는 페이지에 비어 있지 않은 커서가 있는 경우는
아직 허용한다. 이를 거부하려면 기존 시험의 입력 변경에 대한 사용자 결정이
필요하며, 준비한 [시험 수정안](../build/remote-order-empty-page-proposal-20261218.patch)은
현재 소스에 적용하지 않았다.

새 자동 시험은 합성 계정과 메모리 전송만 사용한다. 정렬·중복 시험 두 건과
최상위 버전 시험은 각각 수정 전에 실패했다. 최종 [전체 시험](../build/remote-order-root-green-full-details-20261218.log)은
12개 시험과 초기화·정리를 포함해 14개 항목이 통과했다. 잘못된 페이지를
일부만 표시하지 않고 기존 커서로 다시 요청하는 경로, 문자열의 UTF-16 정렬과
최상위의 기존 순서를 함께 확인했다. [검증 기록](../build/remote-order-final-validation-20261218.json)은
수정 전 실패, 최종 시험과 입력 해시를 구분한다.

최신 Helper를 선택한 iiSDKBuilder의 격리 제품 빌드는
[macOS](../build/iiSDKBuilder/remote-order-product-macos-20261218/report.json),
[iOS](../build/iiSDKBuilder/remote-order-product-ios-20261218/report.json),
[Windows](../build/iiSDKBuilder/remote-order-product-windows-20261218/report.json)에서
성공했다. macOS Society와 Daemon에 포함된 Helper의 기계어 영역은 선택한
[Helper와 일치](../build/remote-order-final-macos-helper-code-20261218.json)했다.
이 대조는 정적 검사이며 프로그램 실행이나 설치를 증명하지 않는다. iOS 빌드
번들은 서명되지 않았고 `PrivacyInfo.xcprivacy`가 발견되지 않았다. 이는
[번들의 정적 관찰](../build/remote-order-final-ios-bundle-audit-20261218.json)이며,
스토어 제출에 필요한 서명과 개인정보 선언의 검토는 별도이다.

이전 iPad Test 8의 파일 전송 결과는 당시 빌드의 결과로 남는다. 이번 산출물의
실기기 동작, 설치 및 App Store 적용은 확인하지 않았고 운영 배포도 보류한다.
일반 주소의 의미 관계와 객체 이력 동기화는 [미구현 범위](SemanticRelations.md#여러-기기의-의미-정보와-이력-동기화-요구사항)이다.
앞선 Helper 회귀의 간헐적인 분류 복구 오류와 디렉터리 변경 오류의 원인도
이번 수정으로 해결되었다고 판단하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-18 15:33 KST · 원격 목록의 순서·최상위 페이지 검증과 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T15:33:33+09:00 | 원격 목록의 잘못된 페이지 거부, 플랫폼 빌드와 미해결 범위를 구분한다.


## 2026-12-18 독립 클라이언트의 첫 목록 재시도

Society의 직접 목록 접근기에 이어, 같은 계정의 호스트를 사용하는 독립 SDK
`Client`도 커서와 버전이 없는 첫 페이지의 `drive_directory_changed`를 최대
네 번 추가로 재시도한다. 공개 요청 ID와 최초 기한을 유지하고 내부 토큰만
교체한다. 이미 버전이나 커서가 고정된 요청은 오류를 그대로 반환한다. 호출자가
별도의 계정이나 인증 수단을 입력할 필요는 없다. 상세 계약은
[Helper 문서](../../../SDK/iiSocietyHelper/docs/Client.md#2026-12-18-독립-클라이언트의-첫-목록-재시도)를 따른다.

합성 계정의 LAN·중계 시험은 수정 전에 두 사례가 실패하고 수정 후 두 사례가
통과했다. 관련 선택 회귀 9건과 전체 세션 29개 사례도 통과했다. 이는 임시
시험 저장소를 사용한 결과이며, 이전에 고정 버전 목록에서 관찰한 디렉터리 변경의
원인이 해결되었다는 증거는 아니다.

최신 Helper를 지정한 iiSDKBuilder 제품 후보는
[macOS](../build/iiSDKBuilder/client-first-page-product-macos-20261218/report.json),
[iOS](../build/iiSDKBuilder/client-first-page-product-ios-20261218/report.json),
[Windows](../build/iiSDKBuilder/client-first-page-product-windows-20261218/report.json)에서
빌드되었다. macOS Society와 Daemon에 포함된 Helper의 기계어 영역은 선택한
[최신 Helper](../build/client-first-page-product-macos-helper-20261218.json)와 일치했다.
이는 정적 대조이며 실행 검증은 아니다.

[iOS 후보](../build/client-first-page-product-ios-static-20261218.json)는 서명되지
않았고 `PrivacyInfo.xcprivacy`가 발견되지 않았다. 연결 최적화된 실행 파일의
심볼만으로 독립 클라이언트 기능의 포함 또는 실행을 판정하지 않는다.
[Windows 후보](../build/client-first-page-product-windows-static-20261218.json)는
Helper DLL을 참조하지만 이번 컴파일 출력의 실행 파일 옆에 해당 DLL이 없다.
배포용 런타임 패키지와 실제 Windows 실행은 검증하지 않았다. 세 플랫폼의
[검증 기록](../build/client-first-page-product-validation-20261218.json)은 빌드,
정적 검사와 그 한계를 구분한다.

이번 후보를 설치하거나 App Store 또는 운영 중계에 배포하지 않았다. 이전 iPad
시험은 이 후보의 검증이 아니다. 일반 주소의 의미 관계와 객체 이력 동기화,
하위 목록의 빈 페이지에 다음 커서가 포함되는 기존 시험 계약 및 이전 분류 복구
오류의 원인은 여전히 별도로 남는다.

---
수정: Codex (GPT-6) · 2026-12-18 16:22 KST · 독립 클라이언트의 첫 목록 재시도와 제품 빌드 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T16:22:28+09:00 | SDK 회귀, 세 플랫폼 후보 및 실제 설치·실행과의 차이를 기록한다.

## 2026-12-18 이미 받은 파일의 갱신

Helper 소스의 `MetadataFirst` 동기화는 다른 기기에서 이미 내려받은 파일이
호스트에서 변경되면, 기존 파일을 먼저 제거하지 않고 새 본문을 확인한 뒤
게시하도록 변경되었다. 아직 내려받지 않은 파일의 본문은 계속 필요할 때
가져온다. 이미 내려받은 파일의 새 본문은 자동으로 다시 받으므로 전송량과
저장 공간이 추가로 들 수 있다.

합성 저장소 시험에서는 부분 수신의 중단·재시도, 손상된 본문의 거부와
재시도 및 전송 중 로컬 편집의 충돌 사본 보존을 확인했다. Helper 동기화 관련
58개 CTest와 macOS·iOS·Windows Helper 빌드의 범위는
[상세 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#2026-12-18-선택한-파일의-호스트-갱신)을
따른다. 이 검증 당시 발견한 POSIX 게시 경합의 후속 수정과 남은 범위는
아래 절에 기록한다.

이 Helper 변경을 포함한 새 Society 제품은 아직 빌드하지 않았다. 위 제품 후보와
이전 iPad 시험은 이번 변경 전 결과이며, 실제 기기·스토어·운영 중계에는
적용하지 않았다. 의미 관계와 객체 이력의 동기화도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-18 16:53 KST · 선택한 파일의 갱신과 제품 미적용 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T16:53:00+09:00 | Helper의 기존 파일 보존, 추가 전송과 남은 게시 경쟁을 구분한다.


## 2026-12-18 게시 중 외부 편집 보존

Helper의 POSIX 파일 게시 경로는 기존 파일을 덮어쓰지 않는 방식으로 복구
위치에 확보한 뒤 수신한 파일을 게시하고, 중단된 작업은 기록을 확인해 복구한다.
두 이동 사이에는 파일 이름이 잠시 없어질 수 있다. 복구 상태가 모호하거나
필요한 파일 시스템 기능이 없으면 덮어쓰지 않고 중단한다. 확인을 마친 후
이전 파일 핸들에 추가로 기록되는 내용의 자동 전파는 보장하지 않는다.
이 검증 당시 일반 파일 삭제와 Windows의 기존 파일 교체에는 같은 경합 보호가 없었다.
다른 볼륨 간 동작은 실행 검증하지 않았다.

합성 저장소 시험에서는 교체 직전 다른 앱의 저장이 첫 동기화를 안전하게
중단시키고, 재시도에서 충돌 파일로 보존되어 호스트에 전달되는 경우를
확인했다. Helper의 59개 동기화 CTest, 별도의 게시 10개 사례, 최종 복제본
시험 5개 사례와 macOS·iOS·Windows 빌드의 조건 및 제한은
[Helper 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#2026-12-18-게시-대상의-경합과-중단-복구)을
따른다. iOS와 Windows의 실제 기기 실행 및 최신 변경을 포함한 LAN·인터넷
중계 시험은 수행하지 않았다.

이번 Helper를 연결한 새 Society 제품 빌드나 설치, App Store 제출과 운영
배포는 하지 않았다. 일반 주소의 의미 관계 및 객체 이력의 동기화도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-18 18:03 KST · 파일 게시 복구와 미완료 경계를 제품 문서에 반영한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T18:03:59+09:00 | Helper 합성 시험과 제품·기기·운영 미적용 범위를 구분한다.


## 2026-12-18 파일 삭제 중 외부 편집 보존

Helper의 POSIX 일반 파일 삭제는 원래 파일을 복구 위치에 먼저 확보하고,
실제로 확보한 파일과 관찰한 상태·내용이 다르면 삭제를 확정하지 않는다.
다른 앱이 같은 이름으로 저장한 경우 원본을 덮어쓰지 않고 중단하며, 다음
동기화에서 편집을 충돌 파일로 보존할 수 있다. 진행 중 종료되면 기록을 확인해
복구한다. 마지막 확인 뒤 이전 핸들에 쓰인 변경의 자동 전파는 보장하지 않는다.

두 합성 복제본에서는 삭제 대상 확보 전과 직후에 저장한 편집이 재시도 후
호스트까지 전달되었다. Helper의 삭제 7개 사례와 전체 동기화 CTest 재실행
60건이 통과했으며 iOS·Windows는 빌드만 확인했다. 최초 전체 회귀의 인계 시험
시간 초과, 선택적 S3 하위 사례 생략과 검증 범위는
[Helper 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#2026-12-18-일반-파일-삭제-중-외부-편집-보존)을
따른다. 이 검증 당시 폴더 분리 중의 동시 생성, Windows의 기존 파일 삭제·교체,
다른 볼륨 간 복구는 별도 보호 또는 실행 검증이 필요했다. Windows 삭제의 후속
보완과 나머지 한계는 아래 절을 따른다.

새 Helper를 포함한 Society 제품을 빌드·설치하거나 App Store 또는 운영 서비스에
배포하지 않았다. 최신 변경의 실제 LAN·인터넷 중계 및 기기 검증과 일반 주소의
의미 관계·객체 이력 동기화도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-18 18:42 KST · 일반 파일 삭제 중 편집 보존과 미완료 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T18:42:00+09:00 | 합성 복제본 검증, 최초 시간 초과와 제품·기기·운영 미적용을 구분한다.


## 2026-12-18 Windows 삭제의 복구 대상

Helper의 Windows 일반 파일 삭제는 이미 열어 둔 삭제 대상에서 복구 링크를
만들도록 보완했다. 복구 링크나 기록을 만들지 못하면 삭제를 진행하지 않는다.
기존 파일을 다른 내용으로 교체하는 경로에는 여전히 같은 이름의 동시 저장
경합이 남는다.

Windows 전용 세 사례와 라이브러리는 교차 빌드했지만 실제 Windows에서 실행하지
않았다. macOS 전체 동기화 회귀 최초 실행의 두 시간 초과, 해당 시험과 전체
재실행 결과 및 플랫폼별 범위는 [Helper 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#2026-12-18-windows-삭제의-열린-파일-복구)을
따른다. 이 결과는 Windows 기기 검증이나 최신 변경의 LAN·인터넷 중계 검증이
아니다.

이번 Helper를 포함한 새 Society 제품 빌드·설치, App Store 제출과 운영 배포는
하지 않았다. 일반 주소의 의미 관계와 객체 이력 동기화도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-18 19:14 KST · Windows 삭제 복구의 대상과 미검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T19:14:19+09:00 | 교차 빌드·macOS 회귀와 Windows 기기 및 운영 미적용을 구분한다.


## 2026-12-18 원격 목록 커서의 반복 방지

Society의 [원격 컨테이너 접근기](../App/Society/Network/RemoteContainerAccess.cpp)는
호스트가 반환하는 다음 커서를 실제 하위 항목 이름과 같은 형식으로 검사한다.
경로 구분자, NUL, 잘못된 UTF-16, 255바이트를 넘는 이름과 이미 사용한 커서는
페이지 전체의 `invalid_host_listing` 오류로 거부한다. 앞서 수락한 위치는 남겨
같은 위치에서 다시 요청할 수 있다. 한 목록에서 서로 다른 비어 있지 않은 커서를
최대 10만 개 기억하고, 다음 커서가 상한을 넘으면 오류를 반환한다. 목록 완료,
새 목록 시작 또는 연결 초기화 때 기록을 지운다.

기존 시험 계약 때문에 항목이 없는 페이지가 서로 다른 커서를 반환하는 경우는
계속 허용하며 그 커서가 이전보다 뒤에 있는지까지 요구하지 않는다. 따라서
호스트가 누락한 항목이나 역행하는 빈 페이지로 인한 누락을 이 검사만으로
찾아낼 수 없다. 별도 네트워크 통합 시험은 다음 페이지에 이미 반환한 항목이
다시 나타나도 성공하기를 기대하므로 기존 중복 항목 거부 시험과 충돌한다. 이
통합 시험의 입력과 기대값은 변경하거나 이번에 실행하지 않았다.

합성 식별자와 메모리 전송만 사용하는 [수정 전 시험](../build/cursor-cycle-red-test-20261218.log)은
같은 커서를 다시 수락해 실패했다. [최종 전체 회귀](../build/cursor-cycle-bound-full-ctest-20261218.log)는
14개 사례와 초기화·정리를 포함해 16개 항목이 통과했다. 반복·순환·잘못된
이름의 거부와 이전 커서 보존, 10만 개의 서로 다른 커서 이후 상한 거부 및
기존 커서로 정상 종료하는 경로를 확인했다. 실제 계정이나 사용자 컨테이너는
사용하지 않았다.

최신 Helper를 선택한 Society 제품의 iiSDKBuilder 빌드는
[macOS](../build/iiSDKBuilder/cursor-cycle-product-macos-20261218/report.json),
[iOS](../build/iiSDKBuilder/cursor-cycle-product-ios-20261218/report.json),
[Windows](../build/iiSDKBuilder/cursor-cycle-product-windows-20261218/report.json)에서
성공했다. 세 플랫폼 모두 원격 접근 코드를 컴파일했다. macOS Society와 Daemon
번들의 Helper 기계어 영역은 [선택한 라이브러리와 일치](../build/cursor-cycle-product-macos-helper-audit-20261218.json)했다.
[iOS 정적 점검](../build/cursor-cycle-product-ios-static-audit-20261218.json)은
최신 Helper 아카이브의 연결 설정을 확인했으나 번들에는 서명과
`PrivacyInfo.xcprivacy`가 없다. [Windows 정적 점검](../build/cursor-cycle-product-windows-static-audit-20261218.json)에서
제품 실행 파일이 참조하는 Helper DLL은 실행 파일 옆에 없었으며, 배포 패키지는
만들지 않았다. 이 결과들은 실행이나 배포 구성을 증명하지 않는다.

[검증 기록](../build/cursor-cycle-validation-20261218.json)은 입력 해시와 시험,
빌드 및 정적 점검을 구분한다. 이 빌드는 기존 미커밋 작업이 포함된 검증용
작업 트리의 결과이며 확정된 릴리스가 아니다. 최신 후보의 실제 LAN·인터넷망
전송, Windows 실행, iOS 기기 실행과 App Store 적용은 검증하지 않았다.
이전 Test 8의 실기기 전송은 당시 후보의 결과이다. 운영 배포 보류를 유지하며,
일반 주소의 의미 관계와 객체 이력 동기화, Windows 기존 파일 교체 경합 및 폴더
분리 중 동시 변경의 검증은 미완료이다. 앞선 Helper 전체 회귀의 최초 두 시간
초과와 재실행 결과는 [Helper 검증 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#2026-12-18-windows-삭제의-열린-파일-복구)에
구분되어 있다.

---
수정: Codex (GPT-6) · 2026-12-18 19:55 KST · 원격 목록 커서의 유한성, 제품 빌드 및 미검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T19:55:28+09:00 | 커서 반복과 상한 시험, 플랫폼별 정적 확인 및 남은 동기화 제한을 기록한다.


## 2026-12-18 별도 Files 분리 중 편집 보존

macOS의 별도 `Files`에서 일반 파일을 이전 컨테이너의 복구 위치로 분리할 때
Helper는 보관본과 원본의 내용·식별자를 확인하고, 복구 기록이 있는 보호 삭제를
통해 공개 위치를 정리한다. 다른 앱의 저장이 확인 사이에 발생하면 진행을
중단하고 편집 내용을 보존한다. 분리할 폴더에 포함된 미리보기는 일반 삭제처럼
미리 제거하지 않는다. 기존 복구 자료 외에 별도 Files 볼륨과 컨테이너 양쪽의
저장 공간이 필요할 수 있다.

합성 디렉터리 시험은 수정 전 편집 내용이 사라지는 문제를 재현했고 최종 파일
접근 19개 사례와 Helper 동기화 60개 CTest가 통과했다. 중간에 발견한 잠금 폴더와
미리보기 처리의 회귀, 선택적 S3 하위 사례 및 시험 범위는
[Helper 상세 기록](../../../SDK/iiSocietyHelper/docs/Sync/Snapshots.md#2026-12-18-별도-files-분리-중-편집-보존)을
따른다. 시험에 사용한 두 디렉터리는 같은 파일 시스템이며 실제 다른 볼륨 간
복사나 정전 복구를 증명하지 않는다. 공급자 제어 파일과 임시 잠금 파일의 기존
경합 및 마지막 확인 이후 열린 핸들의 쓰기도 별도 제한이다.

이 Helper를 선택한 [macOS 제품 빌드](../build/iiSDKBuilder/public-detach-product-macos-20261218/report.json)는
성공했으며 Society와 Daemon 번들의 Helper 기계어 영역은
[선택한 라이브러리와 일치](../build/public-detach-product-macos-validation-20261218.json)했다.
이는 정적 확인이며 실행이나 설치를 뜻하지 않는다. 최신 Helper의 iOS·Windows
빌드는 성공했지만 이 변경을 연결한 iOS·Windows 제품은 다시 빌드하지 않았다.

최신 후보의 실제 기기 동작, 다른 인터넷망 전송과 App Store 적용은 확인하지
않았고 운영 배포는 보류한다. 기존 Windows 파일 교체 경합과 일반 주소의 의미
관계·객체 이력 동기화도 미완료이다. 이전 Test 8의 실기기 결과는 당시 빌드의
결과로 유지한다.

---
수정: Codex (GPT-6) · 2026-12-18 23:33 KST · 별도 Files 분리의 편집 보존과 제품 빌드 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-18T23:33:08+09:00 | Helper 회귀, macOS 제품의 정적 대조와 기기·운영 미검증을 구분한다.


## 2026-12-19 합성 계정의 다중 기기 수렴 확인

최신 Helper를 선택한 [macOS 제품 시험 빌드](../build/iiSDKBuilder/account-convergence-tests-macos-20261218/report.json)와
기존 저장소 격리 시험이 성공했다. 빌더는 앱을 실행하거나 설치·배포하지 않았다.
[검증 기록](../build/account-convergence-validation-20261218.json)은 선택한 Helper의
기계어 영역이 Society와 Daemon 시험 빌드의 번들에 포함된 것과 일치함을 기록한다.
혼합 경로 시험에서도 선택한 Helper가 실제로 로드되었다.

기존 제품 자동 시험 세 사례를 각각 독립된 임시 저장소에서 실행했으며 설정과
정리 단계를 포함해 모두 통과했다. 합성 계정과 가짜 기기 검색을 사용하고 직접
연결과 중계는 이 컴퓨터의 루프백에서 수행했다.

- [최초 연결](../build/account-convergence-results-20261218/Society.AccountMergeSynthetic.log)은
  호스트와 클라이언트의 기존 파일이 양쪽에 전달되고 같은 이름의 서로 다른
  내용이 충돌 복사본으로 함께 보존되는지 확인한다. 로그아웃 뒤 클라이언트의
  로컬 파일도 유지되었다.
- [세 기기의 직접 연결](../build/account-convergence-results-20261218/Society.AccountThreeLanSynthetic.log)은
  하나의 호스트와 두 클라이언트가 각자의 파일 세 개를 모두 수신하는지 확인한다.
- [직접 연결과 계정 중계의 병행](../build/account-convergence-results-20261218/Society.AccountMixedRoutesSynthetic.log)은
  같은 합성 계정의 한 클라이언트가 직접 연결하고 다른 클라이언트가 중계만
  사용해 세 파일을 수렴하는지 확인한다. 계정 서비스가 알려 주는 중계 경로를
  바꾼 뒤 추가 파일을 전달하고, 중계 중단 뒤에도 기존 직접 연결을 통한 전송이
  지속되는지 확인한다. 별도 서버 주소나 페어링 코드를 사용자에게 요구하지 않는
  시험 경로이다.

이 결과는 실제 LAN 검색, 서로 다른 인터넷망의 운영 중계, 실기기 또는 현재
설치본의 동작을 증명하지 않는다. 시험별 임시 저장소는 정리되었고 실제 계정과
사용자 컨테이너는 사용하지 않았다. 운영 배포는 보류 중이며 iOS·iPadOS의 갱신은
App Store를 따른다. 일반 주소의 의미 관계와 객체 이력 동기화, 앞서 기록한
파일 분리와 Windows 경합의 제한도 여전히 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-19 00:09 KST · 합성 계정의 다중 기기 및 중계 수렴 시험 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T00:09:39+09:00 | 최초 연결의 충돌 보존, 세 기기 수렴과 실제 네트워크 미검증 범위를 구분한다.


## 2026-12-19 인증 증명과 권한 철회 회귀

같은 제품 후보에서 기존 권한 철회 시험 세 사례를 각각 격리된 저장소로 실행했다.
등록 컨테이너가 바뀌는 순간 이전 직접 연결의 읽기와 쓰기가 거부되었고, 명시적
직접 연결 종료 중에도 이전 요청이 거부되었다. 중계는 실행 중지, 컨테이너 변경,
계정 교체와 연결 해제의 네 조건 각각에서 종료 알림 도중 이전 요청을 거부하고
기존 파일을 보존했다. 세 CTest는 각각 준비·시험·정리 3/3이 통과했다.
[상세 결과](../build/account-authorization-validation-20261219.json)는 시험별 로그와
선택한 Helper 로딩을 기록한다.

Helper의 [계정 증명 시험](../../../SDK/iiSocietyHelper/build/account-proof-test-20261219.log)은
유효한 합성 증명이 원래 문맥에서는 수락되고, 다른 계정 범위·다른 문맥·만료된
증명이나 빈 증명은 거부되는지 확인했다. 이 사례는 계정 범위를 변경한 서명 검증
단위 시험이며 두 실제 계정과 운영 인증 서버의 종단 간 격리 시험은 아니다. 제품
시험의 계정 서비스와 중계도 이 컴퓨터의 합성 서비스이다. 실제 사용자 계정,
컨테이너, 설치 앱과 기기는 사용하지 않았고 운영 배포는 보류한다.

---
수정: Codex (GPT-6) · 2026-12-19 00:14 KST · 합성 인증 증명과 권한 철회 회귀 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T00:14:10+09:00 | 계정 범위 검증과 호스트 권한 철회의 시험 결과 및 실제 서비스 미검증을 구분한다.


## 2026-12-19 최신 Helper의 iOS·Windows 제품 빌드

별도 Files 분리 보존 변경을 포함한 최신 Helper를 선택하여 Society 제품을
[iOS](../build/iiSDKBuilder/public-detach-product-ios-20261219/report.json)와
[Windows](../build/iiSDKBuilder/public-detach-product-windows-20261219/report.json)에서
다시 빌드했다. 두 교차 빌드는 성공했고 앱 실행·설치·패키징·배포는 요청하지
않았다. 이전 절에서 iOS·Windows 제품을 아직 다시 빌드하지 않았다고 기록한 것은
그 당시의 상태이다. [통합 검증 기록](../build/public-detach-product-cross-platform-validation-20261219.json)은
두 제품과 Helper 빌드 보고서, 입력과 정적 점검 결과의 해시를 보존한다.

[iOS 정적 점검](../build/public-detach-product-ios-static-audit-20261219.json)은
선택한 Helper 정적 라이브러리의 경로가 생성된 Xcode 프로젝트와 빌드 로그에
있는지 확인했다. `arm64` 앱 번들은 이번 빌드 설정에 따라 서명되지 않았으며,
검사한 번들에서 `PrivacyInfo.xcprivacy`를 찾지 못했다. 이는 스토어 제출을 위한
서명·패키지 검증이나 실기기 실행이 아니다. iOS·iPadOS 업데이트 적용은 Apple
App Store를 따른다.

[Windows 정적 점검](../build/public-detach-product-windows-static-audit-20261219.json)은
Society와 Daemon의 링크 설정이 선택한 Helper 연결 라이브러리를 참조하고, 두
실행 파일이 Helper DLL을 가져옴을 확인했다. 이번 빌드 디렉터리의 실행 파일
옆에는 해당 DLL이 없었다. 배포 패키지를 만들지 않았으므로 패키지에서의 DLL
배치나 Windows 기기 실행은 확인하지 않았다.

이 빌드만으로 최신 후보의 실제 LAN·서로 다른 인터넷망 전송, 사용자 계정이나
기기 동작을 증명하지 않는다. 운영 배포는 보류 중이며 일반 주소의 의미 관계·
객체 이력 동기화와 앞서 기록한 파일 경합의 제한도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-19 00:39 KST · 최신 Helper를 연결한 iOS·Windows 제품 빌드와 정적 점검을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T00:39:09+09:00 | 플랫폼별 빌드, 서명·매니페스트 및 DLL 배치의 확인 범위를 구분한다.


## 2026-12-19 대기 중 임시 폴더 교체 방지

[FileProvider 임시 임대](../../../SDK/iiFileProvider/src/Temporary/TemporaryLease.cpp)는
POSIX에서 잠금을 얻은 뒤 원래 경로를 다시 열어 처음 고정한 폴더와 같은지
확인한다. 잠금을 기다리는 동안 폴더가 이동되거나 같은 경로에 새 폴더가 생기면
옛 잠금으로 새 경로의 작업을 진행하지 않고 오류를 반환한다. 기존 독점 잠금과
경합 중인 대기자가 오류 뒤 잠금을 해제하는 것도 확인했다. 이 보장은 잠금에
참여하지 않는 외부 변경을 최종 확인 이후까지 방지한다는 뜻은 아니다.

수정 전 합성 시험은 서로 다른 잠금으로 같은 경로의 작업이 허용되는 상황을
재현했다. 수정 후 교체·소실 시험과 관련 FileProvider 회귀가 통과했고,
새 라이브러리를 실제 로드한 Society의 최초 연결, 세 기기 직접 연결 및 모의
중계 병행 시험도 통과했다. 입력 해시와 범위는
[검증 기록](../../../SDK/iiFileProvider/build/lease-parent-validation-20261219.json)을
따른다. 시험은 독립된 임시 저장소와 합성 계정으로 수행했다.

수정된 FileProvider를 선택한 Society 제품은
[macOS](../build/iiSDKBuilder/lease-parent-product-macos-20261219/report.json)와
[iOS](../build/iiSDKBuilder/lease-parent-product-ios-20261219/report.json)에서 빌드되었다.
macOS Society·Daemon과 iOS 앱에 포함된 임시 임대 라이브러리의 기계어 영역은
선택한 라이브러리와 각각 일치했다. [macOS 대조](../build/lease-parent-product-macos-audit-20261219.json)와
[iOS 대조](../build/lease-parent-product-ios-audit-20261219.json)는 정적 검사이다.
iOS 번들은 서명되지 않았고 검사한 번들에 개인정보 매니페스트가 없다.

최신 후보의 실제 기기·서로 다른 인터넷망 동작, App Store 적용과 운영 배포는
확인하지 않았다. 일반 주소의 의미 관계와 객체 이력 동기화도 미완료이며,
의미 이력의 공유 범위는 별도 결정이 필요하다.

---
수정: Codex (GPT-6) · 2026-12-19 01:29 KST · 임시 폴더 교체 보호와 제품 빌드 검증을 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T01:29:45+09:00 | 합성 경합·동기화 시험과 플랫폼별 번들 대조 범위를 기록한다.

## 최초 호스트 등록과 계정 갱신 계약

최초 호스트 등록 요청이 진행되는 동안 계정 갱신이나 로그아웃이 이를 취소할 수
있다. 이후 인증된 계정 조회에서 등록된 호스트가 없다고 다시 확인하면, 현재
선택된 데스크톱 컨테이너의 등록을 다시 시도할 수 있어야 한다. 계정 조회가
실패했거나 다른 호스트가 이미 등록된 경우에는 새 등록을 시작하지 않는다.
재시도는 계정 서비스의 revision 조건을 따르며 기존 로컬 컨테이너를 옮기거나
삭제하지 않는다. 계정 갱신·인증 상태 변화·계정 요청의 실패는 종료 통지를 받지
못한 등록 대기를 해제하지만, 그 자체로 새 등록을 시작하지는 않는다. 서버가
이미 등록을 저장한 뒤 응답만 유실되었다면 다음 조회에서 그 등록을 유지한다.

합성 계정 서버가 첫 등록을 반영하기 전에 요청을 보류한
[수정 전 시험](../build/registration-retry-red-20261219.log)은 계정 갱신과
로그아웃 후 재로그인 두 경우 모두 새 등록이 시작되지 않아 실패했다. 수정 후
[최종 회귀](../build/registration-retry-product-final-tests-20261219.log)는 두
상태 전환에 대해 서버 반영 전과 반영 후 응답 유실을 각각 검사한 네 사례와
빈 선택이 다른 기본 컨테이너를 열지 않는 사례를 통과했다. 반영 전에는 다음
검증된 빈 조회 뒤 등록하며, 반영 후에는 기존 등록을 다시 쓰지 않는다.

별도의 [동일 계정 합성 시험](../build/registration-retry-product-convergence-20261219.log)은
최초 호스트 등록, 두 기기의 기존 파일 보존, 세 기기 수렴, 직접 연결과 모의
중계의 병행을 통과했다. 계정 서비스의 기존 단위 시험은 메모리 저장소에서
2개 시험과 16개 검증 항목을 통과했다. 이는 운영 Redis의 실제 동시 요청에 대한
시험은 아니다. 이번 시험은 합성 계정, 로컬 시험망과 일회성 컨테이너만
사용했으며 시험 저장소는 정리했다.

[macOS](../build/iiSDKBuilder/registration-retry-product-macos-20261219/report.json),
[iOS](../build/iiSDKBuilder/registration-retry-product-ios-20261219/report.json),
[Windows](../build/iiSDKBuilder/registration-retry-product-windows-20261219/report.json)
제품 빌드가 성공했다. macOS에서 데몬과 두 시험이 빌드한 등록 코드 객체의
해시는 일치했고, Society와 Daemon 앱 번들의 디스크 서명 검사가 통과했다.
iOS 앱 번들에는 등록 코드가 포함되지만 서명되지 않았고 앱 루트에
`PrivacyInfo.xcprivacy`가 없다. Windows 데몬은 등록 코드를 컴파일했으나
빌드 디렉터리의 실행 파일 옆에는 참조하는 Helper·FileProvider DLL이 없었다.
패키징하지 않았으므로 배포 패키지의 DLL 배치를 검증한 결과는 아니다.
[검증 기록](../build/registration-retry-validation-20261219.json)은 시험 로그,
입력과 빌드 보고서의 해시 및 확인 범위를 보존한다.

최신 후보를 실제 기기에 설치하거나 실행하지 않았고 운영 배포도 하지 않았다.
iOS·iPadOS 업데이트는 App Store가 적용한다. 기존 원격 목록 시험의 상충하는
기대값 때문에 전체 네트워크 시험은 실행하지 않았으며, 일반 주소의 의미 관계와
객체 이력 동기화 및 앞서 기록한 파일 경합의 제한도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-19 01:38 KST · 최초 호스트 등록 취소 후 재시도 계약을 정의한다.
수정: Codex (GPT-6) · 2026-12-19 02:10 KST · 등록 취소·응답 유실 회귀와 플랫폼 빌드의 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T01:38:00+09:00 | 계정 갱신과 로그아웃으로 중단된 등록의 재시도 조건을 명시한다.
- 변경: Codex | 2026-12-19T02:10:42+09:00 | 네 가지 등록 중단 경로와 합성 동기화 시험, 제품 빌드 및 미검증 범위를 기록한다.

## 2026-12-19 계정 호스트 등록 응답 대조

[계정 모듈](../../../SDK/iiAccountManager/src/Accounts/AccountManager.cpp)은
호스트 등록·교체의 성공 응답이 요청한 경로·컨테이너 ID와 인증된 호스트 기기
ID를 확인하는지 검사한다. 응답이 비어 있거나 다른 위치·기기를 가리키면 쓰기
실패를 알리고 기존 계정 모델과 보안 세션 캐시를 유지한다. 쓰기 실패만으로
서버 저장 여부를 추측하지 않으며, 이후 인증 조회로 서버 상태를 확인한다.
호스트가 없는 정상 읽기의 `null`은 계속 허용한다.

합성 응답으로 등록·교체 각각의 네 불일치 사례를 검사했을 때
[수정 전](../../../SDK/iiAccountManager/build/drive-ack-red-20261219.log)에는
여덟 사례가 모두 잘못 성공했다. [최종 계정 회귀](../../../SDK/iiAccountManager/build/drive-ack-final-network-20261219.log)는
여덟 사례의 상태 보존과 후속 조회를 포함한 계정 네트워크 전체 79개 사례가
통과했다.
Society에서도 합성 계정의 최초 호스트 등록, 기존 파일 보존, 세 기기 수렴과
직접 연결·모의 중계 병행을 새 계정 모듈로 시험했다. 시험 데이터와 네트워크는
일회성 로컬 환경에 한정했고 시험 저장소를 정리했다.

macOS 시험 중 하나가 처음에는 이전 계정 라이브러리를 불러오는 것을 확인해
계정 모듈과 프레젠테이션의 빌드 선택 경로를 함께 맞추었다. 이후 두 제품 시험과
동기화 회귀가 실제로 새 라이브러리를 불러왔고 통과했다. 선택한 계정 모듈과
Society·Daemon 번들에 포함된 라이브러리의 실행 코드 영역은 일치하며, 기존과
새 프레젠테이션의 실행 코드 영역도 일치한다. 두 macOS 번들의 디스크 서명
검사가 통과했다.

새 계정 모듈을 사용한 Society 빌드는
[macOS](../build/iiSDKBuilder/drive-ack-product-macos-20261219/report.json),
[iOS](../build/iiSDKBuilder/drive-ack-product-ios-20261219/report.json),
[Windows](../build/iiSDKBuilder/drive-ack-product-windows-20261219/report.json)에서
성공했다. iOS의 실제 링크 명령과 Windows의 연결 설정은 해당 플랫폼의 새 계정
라이브러리를 가리킨다. iOS 번들은 서명되지 않았고 개인정보 매니페스트가 없다.
Windows 빌드 실행 파일 옆에는 계정·동기화 DLL이 없으며 배포 패키지는 만들지
않았다. iOS 계정 모듈의 빌드에는 생성된 리소스 객체 경로의 빌드 내부 별칭이
필요했다. 자세한 입력 해시와 검사 범위는
[검증 기록](../build/drive-ack-product-validation-20261219.json)과
[계정 계약](../../../SDK/iiAccountManager/docs/ACCOUNT_CONTRACT.md#account-owned-society-drive-location)을
따른다.

최신 후보를 실제 기기에 설치·실행하거나 운영 서버에 배포하지 않았다.
iOS·iPadOS 갱신은 App Store를 따른다. 기존 원격 목록 시험의 상충하는 기대값으로
전체 네트워크 회귀는 실행하지 않았으며, 일반 주소의 의미 관계와 객체 이력
동기화 및 앞서 기록한 파일 경합의 제한도 미완료이다.

---
수정: Codex (GPT-6) · 2026-12-19 02:55 KST · 호스트 위치 쓰기 응답 대조와 제품별 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T02:55:53+09:00 | 응답 불일치·후속 조회 시험, 라이브러리 선택과 플랫폼 빌드의 한계를 기록한다.


## 원격 파일 목록의 페이지 계약 검토

호스트는 요청한 커서보다 뒤에 있는 이름만 다음 페이지에 반환하며, Helper는
결과 항목이 없는 중간 페이지의 다음 커서를 거부한다. Society 목록 처리기도
이전 페이지의 마지막 항목이 다시 나타나거나 순서가 뒤바뀌면 해당 페이지를
거부한다. 이 처리는 [독립 목록 시험](../build/remote-list-order-current-20261219.log)에서
확인했다. 그러나 [통합 시험](../build/remote-list-integration-conflict-20261219.log)은
같은 마지막 항목을 다음 페이지에 다시 넣고 성공을 기대해 실패했다. 호스트의
실제 응답 순서에 맞추는 [시험 데이터 수정안](../build/remote-list-integration-fixture-proposal-20261219.patch)을
준비하고 당시에는 기존 시험의 변경에 대한 사용자 결정을 기다렸다. 이후 사용자는
두 번째 페이지의 모의 항목만 다음 이름으로 바꾸는 것을 허용했으며, 변경 뒤
해당 통합 사례가 통과했다.

이 검토 당시 Society 목록 처리기는 항목이 없는 중간 페이지에서 임의의 다음 커서를
허용했다. 잘못된 응답이 이런 커서를 보내면 그 앞의 파일 목록을 건너뛸 수
있다. 합성 전송만 사용한 [분리 시험](../build/remote-empty-contract-red-20261219.log)에서
빈 마지막 페이지는 허용되었고 빈 중간 페이지를 거부해야 한다는 검사는 실패했다.
이는 실제 운영 서버가 그러한 응답을 보냈다는 관측은 아니다. 해당 처리를
호스트·Helper 계약에 맞추고 영향받는 세 기존 시험을 실제 항목이 있는 페이지로
바꾸는 [수정안](../build/remote-empty-page-contract-proposal-20261219.patch)을
준비했다. 이 제안의 기존 시험 교체는 적용하지 않았으며, 기존 어댑터 계약을
유지한 채 제품에서 엄격한 정책을 선택한 후속 구현은 아래 최종 검증을 따른다.

[검토 기록](../build/remote-list-contract-review-20261219.json)은 소스와 시험,
수정안의 해시 및 실행 범위를 보존한다. 확인은 합성 전송과 격리된 시험에
한정하며 실제 계정, 운영 서비스, 설치된 앱과 사용자 컨테이너를 사용하지
않았다. 이 검토 당시 전체 네트워크 회귀와 최신 후보의 운영·실기기 검증은
완료되지 않았다. 이후 회귀 결과는 아래 절에 기록한다.

---
수정: Codex (GPT-6) · 2026-12-19 03:10 KST · 원격 목록 페이지 계약의 충돌과 검증 범위를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T03:10:35+09:00 | 중복 항목 시험 충돌과 빈 중간 페이지의 합성 검증, 승인 대기 중인 수정안을 기록한다.

## 2026-12-19 계정 서비스부터 제품 복제까지의 격리 회귀

`Society.AccountServiceRelayIntegration`은 계정 서비스와 제품 동기화 경계가
함께 동작하는지 확인한다. 격리된 웹 시험이 실제 공개 GraphQL 처리기, Rails
계정·컨테이너 처리, 일회용 Redis와 기기 인증을 요구하는 iiWebServer 중계를
연결한다. 외부 로그인 공급자의 응답만 합성하며, 세 기기의 세션은 격리된
계정 저장소에서 발급한다. Society 네트워크 컨트롤러 세 개는 하나의 시험
프로세스에서 실행하고 임시 컨테이너와 loopback 네트워크만 사용한다.

시험은 첫 데스크톱의 계정 호스트 등록, 다른 두 데스크톱의 자동 중계 발견과
연결, 세 기기의 기존 파일 교환을 검사한다. 첫 번째 클라이언트를 중지한 뒤
호스트와 클라이언트 양쪽에서 파일을 만들고, 추가 로그인이나 서버 주소 입력
없이 클라이언트를 다시 연결하여 세 컨테이너가 두 변경을 수신하는지도 확인한다.
웹 측의 같은 시험은 다른 계정과 기기 ID 위장 거부 및 세션 철회 후 재인증
거부를 별도로 검사한다. macOS 제품의 iiSDKBuilder 앱 트리와 시험 바이너리
빌드가 성공했고 [계정·중계 통합 시험](../../../Service/iisacc.com/build/account-stack-integration-20261219.log)은
두 시험을 통과했다. 원격 목록·클라이언트 중계 탐색·시험 저장소 격리도
[별도 회귀](../build/account-stack-adjacent-20261219.log)에서 통과했다.

[넓은 네트워크 회귀](../build/account-stack-regression-20261219.log)의
`Society.DesktopPrivateNetwork`는 21개 사례가 통과하고 두 사례가 실패했다.
원격 목록 사례는 앞서 기록한 중복 페이지 기대값과 충돌했다. 사용자가 허용한
모의 항목 수정 이후 [다시 실행한 회귀](../build/account-stack-post-fixture-regression-20261219.log)에서
이 사례는 통과했고 전체 결과는 22개 통과와 한 개 실패였다. 중계 탐색 사례는
로그아웃 직후 서버가 관측한 페어링 요청 수가 기대보다 하나 많았다. 이 사례를
[분리 반복](../build/account-stack-discovery-repeat-20261219.log)하면 두 번
통과한 뒤 세 번째에 같은 실패가 재현되었다. 요청의 발행 시점과 서버 도착
시점은 이 결과만으로 구분할 수 없으므로 원인은 확정하지 않았다. 처음에 두
보조 시험은 바이너리가 없어 실행되지 않았고, 빌드 후 위의 별도 회귀에서
통과했다. 승인 전에는 기존 시험을 변경하지 않았고, 승인 후 원격 목록의 모의
항목만 고쳤다. 사용자 데이터는 사용하지 않았다.

이번 검증은 실제 로그인 공급자, 공인 인터넷, 서로 다른 물리 기기, 현재 운영
중계 또는 설치된 앱을 검증하지 않는다. 실행 중인 호스트와 운영 설정을
변경하지 않았다. 2026-12-15 실기기 기록은 당시의 별도 결과이며 현재 배포
상태를 뜻하지 않는다. 관리형 중계는 전송 내용을 볼 수 있다.

---
수정: Codex (GPT-6) · 2026-12-19 11:24 KST · 계정 서비스와 제품 간 다중 기기 통합 및 회귀 실패 범위를 기록한다.
수정: Codex (GPT-6) · 2026-12-19 11:34 KST · 사용자가 승인한 원격 목록 모의 항목 수정과 재실행 결과를 반영한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T11:24:10+09:00 | 실제 계정 처리와 합성 로그인으로 구성한 세 기기 중계·재연결 시험 및 미해결 회귀를 기록한다.
- 변경: Codex | 2026-12-19T11:34:00+09:00 | 승인된 목록 시험 데이터 수정과 이후 회귀 결과를 기록한다.


## 2026-12-19 제품 목록 검증과 최종 계정 중계 회귀

Society의 원격 목록 탐색은 현재 호스트 프로토콜을 명시적으로 선택하여,
항목 없이 다음 커서만 반환한 첫 페이지 또는 중간 페이지를
`invalid_host_listing`으로 거부한다. 거부한 페이지는 수락된 커서를 전진시키지
않으므로 마지막으로 수락한 페이지부터 다시 요청할 수 있다. 항목 없는 마지막
페이지는 허용한다. 기존 어댑터 생성자의 빈 연속 페이지 계약은 호환성을 위해
유지하며, 이전에 제안된 세 시험의 교체는 적용하지 않았다. 이 검사는 호스트가
그럴듯한 응답에서 항목을 누락한 모든 경우를 증명하지 않는다.

사용자는 앞선 중복 목록 모의 항목의 수정과 로그아웃 시험의 대기 조건 추가를
허용했다. 후자는 로그아웃 전에 이미 시작된 요청의 응답을 기다린 다음, 원래의
로그아웃 후 신규 요청 없음 검사를 그대로 수행한다. 해당 중계 탐색 사례와
제품의 빈 중간 페이지 거부 사례는 [다섯 차례 반복](../build/account-stack-final-repeat-20261219.log)하여
통과했다. 현재 제품 네트워크·계정 등록·목록 접근 관련
[최종 회귀](../build/account-stack-final-regression-20261219.log)는 설정과 정리를
포함한 CTest 항목 12개가 모두 통과했다.

변경된 macOS 제품 앱 트리와 시험 실행 파일의
[빌드](../build/account-stack-strict-pages-build-20261219.log),
[iOS 제품 트리 교차 빌드](../build/account-stack-strict-pages-ios-build-20261219.log),
[Windows 제품 트리 교차 빌드](../build/account-stack-strict-pages-windows-build-20261219.log)가
성공했다. 계정 처리·기기 인증 중계를 통과하는 세 컨트롤러의 파일 교환 및
오프라인 후 재연결과 다른 계정·위장 기기·철회 세션의 거부는
[최종 계정 서비스 통합 시험](../../../Service/iisacc.com/build/account-stack-strict-pages-integration-20261219.log)의
두 시험에서 통과했다. 이 통합 시험은 합성 로그인과 계정, 하나의 시험
프로세스에 있는 세 컨트롤러, 임시 컨테이너 및 loopback 네트워크를 사용한다.
시스템 LAN 발견과 실제 로그인 공급자는 이 회귀의 검증 범위가 아니다.

현재 확인된 동기화는 공개 저장 섹션의 파일에 대한 것이다. 일반 주소의 의미
관계와 객체 이력은 별도 로컬 ObjectStore에 남으며, 그 전송·병합과 독립 이력 및
영구 삭제의 정책은 아직 완료되지 않았다. 앞서 기록한 Windows 기존 파일 교체
경합과 열린 핸들의 후속 쓰기 제한도 이 회귀가 해결한 것은 아니다. 최신 후보를
실제 기기에 설치·실행하거나 운영 서비스에 배포하지 않았고, 실행 중이던 호스트는
그대로 유지했다. iOS·Windows 교차 빌드는 실제 기기 실행의 증거가 아니다.
관리형 중계는 전송 내용을 볼 수 있다.

---
수정: Codex (GPT-6) · 2026-12-19 12:18 KST · 제품 원격 목록의 엄격한 페이지 정책과 최종 계정 중계 회귀를 기록한다.

## 작성·변경 기록

- 변경: Codex | 2026-12-19T12:18:00+09:00 | 승인된 시험 대기, macOS 회귀, 세 기기 계정 중계와 플랫폼 교차 빌드 및 남은 동기화 범위를 기록한다.
