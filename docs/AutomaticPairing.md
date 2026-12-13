> 계정 호스트 정책 ( 2026-09-21 ): 제공된 서버의  `societyContainerDrive.hostDeviceId` 와  `containerId` 가 저장된 미러 바인딩 및 발견 선거보다 우선합니다. 수동  QR 도 상호 계정 증명을 필요로 합니다. 계정 변경은 현재 피어 접근을 취소하며, 승인된 대체 항목은 새 네임스페이스를 받기 전에  `.society-sync/detached/` 에 기존 콘텐츠를 유지합니다. [페어링](Pairing.md)을 참조하세요.

# 같은 iisacc 계정의 자동 LAN 페어링

## 저장된 호스트 재연결

검증된 호스트 ID·컨테이너 ID·계정 scope와 최대 8개의 최근 LAN 주소/포트를
iiSocietyHelper의 암호화된 그룹 상태에 저장한다. 앱 재실행과 전경 복귀에서는
기존 자격 증명을 복원한 뒤 저장 주소로 새 서명 challenge를 즉시 보내고,
Bonjour/BLE 발견도 병행한다. 호스트 응답은 scope·ID·주소·challenge·5초 수명과
서명을 확인하며, 이후 기존 TLS 지문·상호 계정 인증 절차는 그대로 수행한다.
주소는 권한이 아니며 과거 QR이나 연결 nonce를 재사용하지 않는다. 호스트 주소나
프로세스가 바뀌면 일반 발견으로 복구한다. 빠른 경로는 호스트와 클라이언트의
iiSocietyHelper를 함께 갱신해야 하며, 구버전 호스트는 일반 발견으로 연결된다.
주소는 인증된 TLS 연결 직후 저장하므로 파일 동기화의 잠금·재시도가 다음
실행의 재연결 정보를 저장하는 일을 지연시키지 않는다.
인증된 새 실행 nonce를 받으면 이전 실행을 대상으로 한 초대도 즉시 종료한다.
이전 연결 시도의 20초 제한 시간이 새 실행의 연결을 막지 않도록 한다.
새 challenge로 교체가 확인된 이전 nonce는 지연된 Bonjour 응답에서 70초 동안
무시한다. 최대 128개만 보관하며 새 상호 인증된 resume 증명이 있으면 다시 허용한다.

완료된 미러와 현재 계정의 등록 호스트·컨테이너가 일치하면 `workspaceReady`로
저장된 화면을 즉시 사용한다. `hostConnectionReady`는 여전히 실제 연결 및 새
호스트 검증을 요구하므로 오프라인을 Online으로 표시하지 않는다. 최초 설정,
로그아웃, 계정/호스트/컨테이너 변경은 완료되지 않은 워크스페이스로 처리한다.
Retry 버튼은 파일 동기화의 busy 펄스가 아닌 안정된 `reconnecting` 상태를 따른다.
명시적으로 자동 연결을 중단하면 저장 정보는 보존하되 자동 접속은 중지한다.

`Society.Pairing::authenticatedFirstLaunchAutomaticallyOpensTheHostContainer`는
첫 설정 후 연결을 닫고 새 모바일 컨트롤러를 생성하여 오프라인 워크스페이스 복원,
안정된 재연결 상태, Bonjour 광고 없이 저장 주소를 이용한 실제 TLS 재연결을 검사한다.
`tests/verify_ios_reconnect.py --device <UDID>`는 실제 앱을 데이터 삭제 없이
세 번 종료·실행하고 메타데이터만 수집한다. 각 실행의 고유 ID와 프로세스 ID로
이전 실행의 보고서를 배제한다. 첫 실행에서 주소를 저장한
뒤 두 번째부터 QML 루트 준비 후 작업 공간 5초·인증된 TLS 연결 10초 이내 복원을
검사한다. 측정 결과는 `build/reconnect-device/`에 남으며 마지막에는 진단 환경
변수 없이 정상 앱을 실행한다. 연결된 등록 호스트와 opt-in 런타임 probe 빌드가 필요하다.
`firstHostReadyMs`는 연결 시간과 별도로 새 호스트 컨테이너 검증 완료를 기록한다.
파일 동기화가 대기 중이면 이 값과 `hostConnectionReady`가 아직 준비되지 않을 수 있다.
실측된 로컬 초기화는 부하에 따라 1~3초 이상 걸릴 수 있어 화면 기준은 5초로 둔다.
더 엄격한 성능 검사는 `--workspace-budget-ms`와 `--connection-budget-ms`로 지정한다.
기기가 잠겨 실행이 거부되면 검증은 실패로 종료하며 iOS의 오류 사유를 출력한다.
설치 성공을 재실행 검증 성공으로 간주하지 않는다.

이 문서는 직접 LAN 연결 경로의 계약이다. Society의 전체 동기화 범위에는 [계정 기반 자체 서버·NAS 호스팅](SelfHosting.md)도 포함된다.

Society를 같은 계정으로 로그인하고 같은 사설 IPv4 LAN에서 실행하면 검증된 기기를 자동 대기열에 넣고 순서대로 연결한다. 패널 열기, 초대 수락, 수동 코드 비교가 필요하지 않다. 모바일은 전경과 OS가 허용한 백그라운드 실행 시간에 동작하며 Files 호스트가 되지 않는다.

iiSocietyHelper Sync 0.6부터 발견은 SDK `BleDiscovery`의 BLE 광고/GATT bootstrap과 OS Bonjour/NSD를 함께 사용한다. BLE에는 연결 정보만 전달하고 파일은 인증된 TCP/TLS로 전송한다. Bluetooth 권한 거부나 하드웨어 부재에서도 LAN 발견을 계속한다. `NearbyDevices`는 BLE에서 받은 레코드에도 같은 scope/HMAC/nonce 검증을 적용한다. 새 버전끼리는 바이너리 파일 본문과 최대 4개 동시 조각 요청을 사용한다. [SDK 상세 계약](../../../SDK/iiSocietyHelper/docs/Sync/NearbySync.md)을 참고한다. AP 없는 AWDL/Wi-Fi Direct 그룹 생성과 QUIC는 현재 구현에 포함되지 않는다.

## 연결 정책

인증된 계정의 `societyContainerDrive.hostDeviceId`와 `containerId`에 등록된 호스트·컨테이너만 연결 대상으로 사용한다. 계정 서비스가 성공적으로 빈 등록을 반환한 경우 선택된 유효한 데스크톱 컨테이너를 최초 호스트로 등록한다. 동시에 요청하면 서버의 조건부 갱신이 하나를 확정하며, 이미 등록된 다른 호스트는 자동으로 바꾸지 않는다. 다른 데스크톱, 휴대폰, 태블릿은 등록된 호스트에만 연결한다. 호스트는 한 번에 한 기기를 처리하고, 연결된 ID와 중복 발견은 다시 등록하지 않는다. 대기열은 메모리에만 존재하고 재실행 시 현재 기기로 다시 구성한다.

최초 미러가 호스트 UUID를 채택하면 비동기 로컬 상태 재검증 중 동일한 등록 호스트와 TLS를 다시 연결할 수 있다. `LanPeer::paired`는 각 인증된 연결 완료를 알리므로 최초 실행 전체의 신호 수와 기기 수는 같지 않을 수 있다. 회귀 검사는 알림에 등장한 고유 기기 ID와 현재 연결된 정확한 두 세션, 각 클라이언트의 호스트 ID·Files 목록·완료된 수신 컨테이너를 함께 확인한다. 준비·재인증 이후 중복 발견을 보냈을 때 새 연결 알림이 추가되지 않는지도 별도로 검사한다. 계정 호스트 준비와 이 재연결 검사를 포함하는 `Society.Pairing` 전체 CTest 상한은 90초이며 개별 연결 시도의 20초 제한은 유지한다.

각 시도는 최대 20초이다. 실패하면 0.25·0.5·1·2·4초 간격으로 LAN에서 재시도하면서 다른 후보를 진행한다. 이탈한 기기는 대기열에서 지우고 재발견 시 다시 시도한다. 계정 변경·로그아웃·로컬 권한 만료·모바일 백그라운드 실행 시간 만료는 자동 연결과 미완료 작업을 정리한다. 전경 복귀는 유효한 내부 상태를 사용하며 서버 요청을 매번 만들지 않는다.

**Disconnect**, 명시적인 모드 변경, 수동 QR/초대 시작은 자동 작업을 일시 중지한다. **Resume automatic pairing**으로 재개한다. 패널 닫기는 자동 작업에 영향을 주지 않는다. 상태는 **Queued**, **Connecting…**, **Retrying…**, **Connected**로 표시한다.

연결 형태는 한 호스트와 여러 클라이언트이다. 기존 미러의 동기화는 iiSocietyHelper Sync의 계정·호스트·컨테이너 바인딩과 복제 정책을 따른다. 독립 컨테이너를 가진 다른 데스크톱은 그 UUID를 자동 교체하거나 기존 파일을 병합하지 않고 등록된 호스트를 탐색한다. 모바일도 기존 클라이언트 정책으로 참여한다. Files 공개 루트는 계속 `Files/`이다. 복제와 같은 기기 내 Helper 협업의 경계는 [Synchronization.md](Synchronization.md)를 따른다.

## 인증

공개 계정 ID 해시만으로 접근을 허용하지 않는다. `AccountController`는 기존 HTTPS 쿠키 저장소를 사용하여 `/Account/GraphQL`의 `appSession` mutation에 `variables.input.intent: "pairing"`을 보낸다. Rails의 `app_pairing`은 활성 세션, 원래 등록된 기기 ID·유형과 `com.iisacc.society` 앱 ID를 검사하고 계정 subject와 서비스 origin에 묶인 LAN 전용 키를 발급한다. 이 키로 iisacc에 로그인할 수는 없다.

현재 앱은 기기 요청에 `pairingVersion: 2`를 포함한다. 서버는 현재 UTC 날짜부터 최대 7일의 계정·origin 전용 일별 seed를 준비하고, 앱의 `SocietyPairingCredentials`가 해당 날짜 seed에서 5분 구간별 HMAC-SHA-256 키를 직접 계산한다. 기간이 바뀌거나 기기가 늘어날 때 서버에 질의하지 않는다. 새 권한은 여섯 번째 UTC 자정부터 준비하며 기존 권한의 만료까지 계속 LAN을 사용할 수 있다. 발급 세션 만료가 더 빠르면 그 시각까지만 유효하다.

일별 seed는 `HMAC-SHA256(serverSecret, "society-auto-pair-day-v2\n" + scope + "\n" + UTC day)`이고 구간 키는 `HMAC-SHA256(seed, "society-auto-pair-key-v2\n" + scope + "\n" + five-minute epoch)`이다. 서버 비밀과 로그인 토큰을 앱의 LAN 프로토콜에 넣지 않는다. 공개 subject·이메일·기기 ID만으로 키를 만들지 않는다. 구형 앱에는 같은 계산으로 만든 현재·다음 구간 키를 반환하므로 기존 wire HMAC과 호환된다. 배포 이전 키를 캐시한 앱은 기존 키 갱신까지 최대 10분의 전환 시간이 생길 수 있다.

seed·연결 기기 이력·자동 연결 설정과 계정 스냅샷은 모바일을 포함한 [그룹 컨테이너](GroupState.md)에 암호화한다. QML 속성·평문 설정·로그·Bonjour TXT·UDP에는 키를 넣지 않는다. 서버에도 새 키 저장소를 추가하지 않는다.

기존 앱의 짧은 권한이 아직 유효하더라도 업데이트 후에는 로컬 권한으로 한 번 즉시 전환한다. 구형 서버가 짧은 권한만 반환하면 해당 권한의 실제 만료까지 기다리므로 전환 요청이 반복되지 않는다.

발견 레코드의 ID·이름·역할·실행 nonce와 자동 초대·수락·거절·취소·연결 확인 메시지를 HMAC으로 검증한다. 요청 ID, 양쪽 nonce와 대상 ID를 검사한다. 클라이언트는 인증된 초대의 인증서 지문으로 TLS를 연결하고 해당 연결의 확인 코드를 서명하여 반환한다. 호스트는 자기 연결의 코드와 일치할 때만 `LanPeer::confirmDevice()`를 호출한다. 그 전에는 Files 목록·바이트를 제공하지 않는다. 다른 계정 키, 변조 레코드, 다른 대상, 만료 요청과 이전 실행 nonce는 자동 연결을 허용하지 않는다.

최초 로그인과 seed 준비에는 서버가 필요하다. 계정 데이터 검증·인증 여부·계정 바인딩과 세션 수명은 iiAccountManager가 전담한다. Society는 SDK의 `authenticated`, `matchesSessionBinding()`, `acceptsSessionCredential()` 결과를 사용한다. 계정 스냅샷은 SDK가 같은 보안 그룹 저장소의 독립 레코드로 저장한다. 페어링 seed가 없거나 만료되어도 유효한 계정 캐시는 HTTP 없이 복원된다.

로그인/SDK 서버 확인 완료, 페어링 캐시 복원으로 확인된 누락, 실제 권한 만료에만 seed가 필요하면 요청한다. SDK가 보고한 실제 변경과 명시적 새로고침은 실패한 준비를 다시 허용한다. `refreshAt`만 지났거나 앱이 전경으로 돌아왔다는 이유로 갱신하지 않는다. LAN의 5초 발견 갱신·HMAC 회전·페어링 큐·Sync는 계정 HTTP를 생성하지 않는다.

하루/45분 계정 확인, 6일 seed 선갱신, 15분/1시간/6시간 실패 재시도를 제거했다. 실패한 seed 요청은 그룹 상태의 `requestBlocked`에 저장해 다음 실행에도 새 트리거를 기다린다. 유효한 권한은 일시적 네트워크 실패로 지우지 않고 만료 후에는 자동 연결을 중단한다. 서버의 인증 오류는 SDK에 전달하여 철회 판단과 세션 종료를 일원화한다. 서버에 접속하지 않는 동안 원격 철회를 즉시 알 수 없으며 LAN 권한은 발급된 seed와 SDK 세션의 유효기간까지만 사용한다.

구형 페어링 캐시의 즉시 업그레이드 회귀 테스트는 서버 요청 수와 저장 형식 변경뿐 아니라 비동기 응답으로 새 자격 증명이 반영될 때까지 기다린다. 캐시 형식 변환은 응답 수신 전에 완료될 수 있으므로 형식 변경 자체를 인증 갱신 완료로 판단하지 않는다.

## 구현·의존성·검증

`AutomaticPairing`은 대기열·호스트 선택·재시도를, `NetworkDriveController`는 계정·컨테이너·앱 수명과 인증된 전송의 연결을, `iiSocietyHelper Sync`는 다른 기기의 Society와 Files 전송·컨테이너 복제를, `NearbyDevices`는 발견·서명·초대·연결 확인을 담당한다. `DevicePairing`은 수동 UI를 담당한다.

기존 Qt 6.8 [QMessageAuthenticationCode](https://doc.qt.io/qt-6.8/qmessageauthenticationcode.html), Ruby [OpenSSL::HMAC](https://ruby-doc.org/3.2.4/exts/openssl/OpenSSL/HMAC.html), OS Bonjour/Android NSD 및 iiWebServer 0.4.1 TLS를 재사용한다. 새 암호 라이브러리·유료 서비스·자체 암호 알고리즘은 추가하지 않으며 기존 유지보수·라이선스 범위를 따른다.

`Society.Discovery`는 로컬 구간·날짜 변경, 서버의 호환 키와 로컬 seed의 상호 인증, 서로 다른 키, 무서명·변조 레코드와 만료를 검사한다. `Society.Pairing`은 실제 로컬 TLS 다중 연결, 목록·다운로드 바이트, 중복 발견, 패널 종료, 연결 해제·재개, 호스트 선택과 재시도를 검사한다. `Society.Account`는 캐시 복원 후 HTTP 0회, 서버 장애 중 로컬 인증, 반복 발견 시 추가 호출 없음, 구형 권한의 즉시 전환·구형 서버 응답의 중복 억제와 실패 후 새 트리거 대기, 서버 철회 후 캐시 제거를 검사한다. 식별자와 키는 합성 값이며 물리 기기 검증은 별도로 기록한다. 이번 실행·배포 결과는 `build/local-autopairing/REPORT.md`에 기록한다.

`Society.Account::accountVerifiedPairingAutomaticallySynchronizesContainers`는 합성 계정으로 두 Society가 자동 페어링된 뒤 실제 TLS에서 Models 내려받기와 Files 올리기를 완료하는지 검사한다. 서버 요청은 두 기기의 로그인·seed 준비 총 4회이며 동기화 때문에 증가하지 않는다. 로그인 그룹 상태·Helper 큐는 복제 대상이 아니다.

The pairing integration fixtures log in through the synthetic account server and
use its device/session-bound credentials and registered host/container UUID.
Both automatic connections and manual invitations retain that authentication
boundary. `registeredHostOutranksANewLowerIdDesktop` checks that device ID order
cannot replace the account's registered host; the multi-device queue also uses
server-issued credentials that are two days old and checks that pairing does not
request another grant. File-list assertions expose only the user-populated
`Files/` section of each `.societycontainer` package. Separate in-memory session
stores keep these synthetic accounts isolated from the user's login state.
The manual selection regression opens the QR-first panel, clicks its visible
Nearby devices tab, and then performs invitation, acceptance and code
confirmation through the actual QML buttons.
The QR download regression first verifies both authenticated manual connections,
the single QR completion notification on each side, and the public Files list.
It then ends the optional manual pairing state and resumes normal automatic pairing
on both devices before waiting for the receiver's real container bootstrap and
registered host readiness. UUID adoption may reauthenticate that same host;
these recovery events must not be counted as additional QR completions.
The test verifies the adopted UUID, exactly one current session on each side,
the downloaded bytes inside the receiver's Files, and rejection of the consumed
QR code. It never creates a ready mirror manifest by hand. Runtime workers are
closed before either temporary package is removed, including on assertion failure.

## 복수 LAN 주소

같은 기기가 여러 인터페이스에서 발견되면 초대 패킷의 발신 주소·포트를 그 기기의 모든 최근 발견 endpoint와 대조한다. 목록 표시용으로 선택한 한 주소와 다르다는 이유로 정상 초대를 버리지 않는다. 발견되지 않은 발신 주소, 계정 증명, 인스턴스 nonce, 초대 수명과 TLS 지문 검사는 유지한다. `Society.Discovery`의 복수 endpoint 검사는 기존 임의 선택 경로에서 실패하고, 수정 경로에서 통과한다. 선택적 `SOCIETY_DISCOVERY_TRACE=1`은 패킷 내용·토큰 대신 송수신 및 거부 단계만 기록한다.

Apple과 Windows DNS-SD는 서비스가 발견된 인터페이스에서 8초의 조회 창 동안 여러 IPv4 응답을 수집하고, Linux는 조회된 모든 주소, Android 14 이상은 `getHostAddresses()`의 모든 IPv4 주소를 전달한다. Windows에는 주소 조회를 지원하는 Bonjour SDK와 런타임 서비스가 필요하다. Android 이전 버전은 OS가 제공하는 단일 주소 API를 유지한다. 동일 서비스의 여러 주소를 별도로 보관하며 서비스 이탈은 모든 주소를 정리한다. 프로세스 nonce 또는 포트 변경 시 이전 주소 기록도 제거한다. 진단 모드의 경로 불일치 로그는 사설 IP·포트만 기록한다.

## 자동 연결의 기본 화면과 실행 수명

Devices의 기본 동작은 같은 계정 로그인 후 자동 동기화이며, Sync now는 자동 연결을 재개하고 현재 변경을 즉시 확인한다. 수동 연결은 Connect manually 보조 동작으로 제공한다. 현재와 같은 모드의 재설정은 자동 연결을 멈추지 않는다. 발견 변경·TLS 단계 변경은 이벤트 루프의 다음 차례에 연결 큐를 실행하며, 기존 500ms 타이머는 이벤트 누락과 재시도를 보완한다. 인증·nonce·TLS 검사는 그대로 유지한다.

데스크톱 GUI와 SocietyDaemon은 하나의 기기 실행 소유권을 공유한다. 창 종료 후 데몬이 계정 캐시와 선택된 컨테이너로 자동 재연결하며, 실행 소유권은 250ms마다 확인한다. 모바일의 UIKit background task와 Android dataSync foreground service는 현재 회차가 끝나거나 허용 시간이 끝날 때 반환한다. 자세한 수명과 제약은 [Synchronization.md](Synchronization.md)를 따른다.


## 2026-12-13 데스크톱 사이의 계정 호스트 탐색

GUI와 데몬은 독립 계정 객체를 사용하며, 데몬은 암호화된 계정 레코드의 리비전 변경을 감시한다. 로그인·계정 전환·로그아웃으로 레코드가 바뀌면 기존 네트워크를 중지하고 현재 세션으로 다시 구성한다. 관련 없는 암호화 레코드 변경은 연결을 끊지 않는다. 최초 계정 확인 및 LAN 키 발급에는 계정 서비스가 필요하다. LAN에서는 기존 계정 HMAC 증명과 인증서 지문이 고정된 TLS를 사용하고, 설정된 자체 릴레이에서는 같은 계정 호스트만 클라이언트로 연결한다.

Devices에서 계정에 등록된 호스트의 아홉 논리 영역을 `society.sync`의 `drive.list`, `drive.stat`, `drive.read`로 조회한다. 목록 구간은 디렉터리 버전에, 응답은 컨테이너 UUID에 묶는다. 선택 파일은 수신 기기의 `Files`에 사본으로 저장하며 iiSocietyHelper 0.12.1의 원자적 독점 게시로 전송 중 다른 작업이 만든 대상 파일을 보존한다. 직접 탐색 경로는 원격 원본의 편집이나 독립 데스크톱 컨테이너의 양방향 병합을 제공하지 않는다.

macOS arm64의 격리 시험은 같은 계정의 데스크톱 두 개를 모의하고 실제 루프백 TLS 및 별도 릴레이, 아홉 영역, 분할 전송, 계정 변경, 다른 컨테이너의 보존과 동시 대상 생성 충돌을 검사했다. `Society.DesktopPrivateNetwork`를 포함한 제품 회귀 12건과 준비·정리 2건이 통과했다. 두 물리 머신, 실제 사용자 계정·서비스와 Windows·Linux 앱 실행은 검증하지 않았다.


---
수정: Codex (GPT-6) · 2026-12-13 14:53 KST · 데스크톱 계정 호스트 등록과 원격 탐색 범위·검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-13T14:53:04+09:00 | 데스크톱 계정 호스트 등록과 원격 탐색 범위·검증 기록

## 2026-12-13 계정 호스트 컨테이너의 명시적 교체

기존 계정 등록의 컨테이너를 바꾸려면 등록된 호스트에서 현재 선택되어 준비된 컨테이너를 대상으로 `society-cli account replace-container ABSOLUTE_PATH --confirm`을 실행한다. 계정 서비스는 호스트 기기와 최신 리비전을 검사하고 명시적 교체 요청에만 새 UUID를 허용한다. 명령은 서버 응답 후 암호화된 로컬 계정 기록까지 확인한다. 서버 처리 또는 로컬 저장 여부가 불확실한 실패는 `uncertain`으로 구분한다. Python에서는 `replace_account_container(path, confirm=True)`를 사용한다.

컨테이너 내부의 기존 동기화 기록이 다른 계정 범위에 묶여 있으면 자동으로 덮어쓰거나 연결하지 않는다. 이번 실제 Mac 설정에서는 연결된 복제본과 미완료 전송이 없는 것을 확인한 뒤 기존 기록 전체를 별도로 보존하고 새 계정 범위의 기록을 만들었다. 이 일회성 보관은 자동 마이그레이션 기능의 구현을 뜻하지 않는다.

실제 계정의 Mac 컨테이너 등록과 계정 증명이 있는 LAN 호스트 광고를 확인했다. 사용자가 Windows 랩탑에서 로그인 후 앱 종료를 보고하여 물리 기기 간 연결과 전송은 검증하지 못했다.

이 실험에서 Mac 호스트는 설치본이 아닌 로컬 빌드의 임시 데몬으로 실행한다. 검증한 계정 SDK와 공통 코어를 포함하는 데몬으로 유휴 상태에서 정상 전환한 뒤 로그인, 컨테이너·시스템 드라이브 준비와 호스트 광고를 확인했다. 운영체제 재시동 후 자동으로 유지되는 서비스로 설치한 것은 아니다.

Windows의 Bonjour 주소 조회 경로는 교차 문법 검사만 수행했다. 실제 시스템 DNS-SD를 이용한 시험은 같은 Mac에서 합성 식별자 두 개를 사용해 주소 발견까지 확인했으며, Windows 로그인 종료나 두 기기 간 연결을 검증한 결과는 아니다.

현재 실행 중인 Mac 호스트의 DNS-SD 광고를 선택된 컨테이너의 기존 암호화 페어링 기록과 대조해 계정 범위, 유효 시간과 HMAC 증명이 일치함을 확인했다. 진단은 새 기기 등록, TLS 연결 또는 파일 접근을 수행하지 않았으며 두 물리 기기 사이의 전송 검증을 대체하지 않는다.

`Society.DesktopPrivateNetwork`의 두 데스크톱 시험은 내려받기에 더해 클라이언트의 700,123바이트 파일을 인증된 루프백 TLS 연결로 호스트에 보내고 수신 내용이 일치하는지 확인한다. 호스트에 같은 이름이 이미 있으면 수신이 거부되고 양쪽 원본이 유지되는지도 검사한다. macOS arm64에서 이 시험을 세 번 연속 통과하고 전체 빌드도 확인했다. 발견 서비스와 계정은 시험용이며 두 컨트롤러는 같은 프로세스에서 실행되므로 실제 Windows 호스트나 두 물리 기기의 전송 결과는 아니다.

`Society.DesktopPrivateNetworkSystemDiscovery`는 독립된 두 시험 프로세스가 각자의 임시 컨테이너와 합성 계정 세션으로 실제 운영체제의 Bonjour 발견을 사용하여 연결하는지 확인한다. Bluetooth 발견은 끄고 계정에 등록된 호스트의 Models 목록 조회, 인증된 TLS를 통한 700,123바이트 내려받기와 반대 방향의 700,123바이트 올리기, 양쪽 수신 내용의 일치를 검사한다. 시험 데이터와 계정 서비스는 격리되어 있으며, 실행 중인 사용자 호스트나 실제 계정은 사용하지 않는다. 기본 시험에서는 실제 LAN 발견을 시작하지 않도록 건너뛰며 다음 명령으로 명시적으로 실행한다.

```sh
SOCIETY_TEST_SYSTEM_DISCOVERY=1 ctest --test-dir build -R '^Society.DesktopPrivateNetworkSystemDiscovery$' --output-on-failure
```

2026-12-13 macOS arm64에서 이 실네트워크 시험을 두 차례 통과했고, 기본 실행에서 건너뛰는 것도 확인했다. `build/` 전체 빌드와 패키징·실행·배포를 요청하지 않은 iiSDKBuilder Society·Daemon·Uninstaller 빌드, 계정·발견·네트워크 드라이브와 로컬 연결·썸네일 관련 회귀 7건 및 시험 준비·정리도 통과했다. 두 시험 프로세스는 같은 Mac에서 실행되었으며 실제 Windows 로그인 종료, 두 물리 기기의 전송 또는 Windows 호스트의 받기를 검증한 결과는 아니다.

추가로 세 번째 시험 프로세스가 같은 공개 계정 범위를 광고하되 다른 비밀 seed를 사용할 때를 검사한다. 호스트와 이 프로세스가 Bonjour로 서로를 실제 발견했지만 상대를 미검증으로 표시하고, 발견 후 2초 동안 호스트가 자동 연결을 열지 않으며 초대도 전달되지 않는지 확인한다. 이후 올바른 키를 가진 클라이언트의 송수신이 성공해야 한다. 변경된 실네트워크 시험은 macOS arm64에서 두 차례 통과했고, 전체 빌드와 iiSDKBuilder 앱 트리 빌드, 발견·데스크톱 네트워크 관련 회귀 및 시험 준비·정리도 통과했다. 이 검사는 같은 Mac의 합성 계정·키를 사용한다.

20:44 KST 진단에서는 실행 중인 실제 Mac 데몬의 UDP 포트와 Bonjour 광고의 대상 포트가 일치했다. 이 데몬은 앞서 준비한 임시 번들이며, 포함된 Helper 실행 코드 구역은 이후 빌드한 Helper와 해시가 다르다. 이후 빌드를 이 실행 중인 호스트에 적용하지 않았고, 바이너리 차이만으로 실제 기기 연결 성공이나 실패를 판단하지 않는다.

`Society.DaemonPrivateNetworkSystemDiscovery`는 현재 빌드의 Society 데몬 실행 파일을 별도 프로세스로 시작하고, 합성 계정 서비스에 로그인하여 임시 호스트 컨테이너가 최초 등록되는 과정을 검사한다. 별도 클라이언트 프로세스가 실제 Bonjour 발견과 인증된 TLS 연결을 거쳐 호스트 Models 목록을 조회하고 700,123바이트를 내려받은 뒤 같은 크기의 파일을 호스트 Files로 올린다. 데몬 상태의 소유권·로그인·컨테이너 준비·연결과 양방향 파일 내용을 확인한다. 자격 증명 파일과 컨테이너는 시험 전용이며 실제 계정·호스트를 사용하지 않는다.

이 시험도 기본적으로 건너뛰며 `SOCIETY_TEST_SYSTEM_DISCOVERY=1 ctest --test-dir build -R '^Society.DaemonPrivateNetworkSystemDiscovery$' --output-on-failure`로 명시적으로 실행한다. 2026-12-13 macOS arm64에서 두 차례 통과했고 기본 건너뛰기, 전체 빌드, 패키징·실행·배포를 요청하지 않은 iiSDKBuilder 앱 트리 빌드와 발견·데몬·데스크톱 네트워크 관련 회귀도 통과했다. 두 프로세스는 같은 Mac에 있으므로 Windows 충돌이나 물리 기기 간 전송을 검증한 결과는 아니다.

---
수정: Codex (GPT-6) · 2026-12-13 16:21 KST · 명시적 계정 호스트 교체와 실기기 검증 한계 기록
수정: Codex (GPT-6) · 2026-12-13 17:14 KST · 임시 호스트의 검증된 런타임 전환과 실행 수명 기록
수정: Codex (GPT-6) · 2026-12-13 17:47 KST · Windows DNS-SD 인터페이스 조회와 검증 한계 기록
수정: Codex (GPT-6) · 2026-12-13 18:12 KST · 실행 중인 Mac 호스트 광고의 계정 증명 대조 결과 기록
수정: Codex (GPT-6) · 2026-12-13 20:09 KST · 데스크톱 호스트의 파일 수신과 충돌 보존 통합 시험 기록
수정: Codex (GPT-6) · 2026-12-13 20:39 KST · 독립 프로세스의 실제 Bonjour 발견과 양방향 전송 시험 기록
수정: Codex (GPT-6) · 2026-12-13 20:48 KST · 다른 계정 키의 거부와 현재 호스트 광고·바이너리 범위 기록
수정: Codex (GPT-6) · 2026-12-13 20:56 KST · 실제 데몬의 합성 계정 등록과 별도 클라이언트 전송 시험 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-13T16:21:01+09:00 | 계정 호스트 교체와 동기화 이력 보존, 실기기 상태 기록
- 변경: Codex | 2026-12-13T17:14:55+09:00 | 임시 호스트의 검증된 런타임 전환과 실행 수명 기록
- 변경: Codex | 2026-12-13T17:47:06+09:00 | Windows DNS-SD 인터페이스 조회와 검증 한계 기록
- 변경: Codex | 2026-12-13T18:12:31+09:00 | 실행 중인 Mac 호스트 광고의 계정 증명 대조 결과와 검증 범위 기록
- 변경: Codex | 2026-12-13T20:09:30+09:00 | 인증 TLS를 통한 호스트 수신·파일 충돌 보존 시험과 실기기 한계 기록
- 변경: Codex | 2026-12-13T20:39:37+09:00 | 격리된 두 프로세스의 Bonjour 발견과 TLS 양방향 전송 검증 및 실행 조건 기록
- 변경: Codex | 2026-12-13T20:48:24+09:00 | 서로 다른 키의 발견·연결 차단 시험과 실제 호스트의 광고·실행 코드 비교 기록
- 변경: Codex | 2026-12-13T20:56:40+09:00 | 실제 데몬 실행 파일의 최초 호스트 등록·발견·양방향 전송 검증과 실기기 한계 기록
