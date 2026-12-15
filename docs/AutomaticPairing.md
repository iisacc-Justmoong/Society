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

연결 형태는 한 호스트와 여러 클라이언트이다. Society 데스크톱 데몬은 계정에 등록된 호스트와 컨테이너를 인증한 뒤 다른 데스크톱의 기존 파일을 최초 복제에 병합한다. 호스트가 충돌을 확정하고 두 내용을 보존한다. 이 정책을 켜지 않은 독립 SDK 소비자의 탐색 전용 동작과 모바일의 기존 클라이언트 정책은 유지한다. Files 공개 루트는 계속 `Files/`이다. 복제와 같은 기기 내 Helper 협업의 경계는 [Synchronization.md](Synchronization.md)를 따른다.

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

## 2026-12-14 로컬 요청 경계와 재검증

데몬은 로컬 소켓 연결을 받을 때 같은 사용자인지 검사한다. 각 `storageNetwork` 요청에서는 응답 캐시를 확인하기 전에 운영체제가 제공한 소켓 상대 프로세스의 실행 파일과 현재 선택한 컨테이너를 검사한다. 같은 프로세스의 데몬 내부 요청도 허용한다. 응답 캐시는 연결마다 최근 요청 32개로 제한하고 연결이 끝나면 지운다. 네트워크 제공자나 선택한 컨테이너가 바뀌면 캐시에 남은 이전 요청 ID는 오류로 거부하여 전송과 페어링의 부수 효과를 새 제공자에서 반복하지 않는다.

병합본의 macOS arm64 전체 빌드, 로컬 인증·연결·Storage·페어링 관련 회귀 15건과 준비·정리 2건이 통과했다. 실제 Bonjour를 사용하는 `Society.DaemonPrivateNetworkSystemDiscovery`도 별도 재실행에서 10.47초에 통과했고 준비·정리도 통과했다. 앞선 동시 빌드 중 실행에서는 데몬 준비가 40초 안에 관찰되지 않아 시험이 실패했으며 그 지연의 원인은 확인하지 않았다. 재실행은 같은 Mac의 독립 프로세스와 합성 계정·컨테이너를 사용한다.

2026-12-14 09:06 KST에 실행 중인 임시 Mac 데몬의 UDP 포트와 Bonjour 광고의 해석 결과가 일치함을 다시 확인했다. 이 점검은 상대 기기 등록, TLS 연결 또는 파일 전송을 수행하지 않았다. 실행 중인 데몬은 이전에 준비한 임시 번들이다. 실제 두 물리 기기 사이의 연결·전송과 Windows 호스트 수신은 확인되지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 09:17 KST · 로컬 인증·재시도 경계와 병합 후 재검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T09:17:32+09:00 | 로컬 요청 격리, 데몬 발견 시험의 실패와 재실행 및 호스트 광고 확인 범위 기록.

## 2026-12-14 최신 임시 Mac 호스트 전환

최신 iiSocietyHelper를 연결한 Society 앱 트리를 iiSDKBuilder로 빌드했다. 별도 임시 번들에 기존 호스트와 같은 개발자 서명과 앱 그룹 권한을 적용하고, 앱과 데몬의 지정 요구 사항 및 권한이 기존 번들과 일치하는지와 중첩 서명을 검증했다. SQLite와 TLS 런타임 점검도 통과했다.

`Society.DaemonPrivateNetworkSystemDiscovery`는 기본 데몬 대신 `SOCIETY_TEST_DAEMON_EXECUTABLE`로 지정한 절대 실행 파일을 시험할 수 있다. macOS에서 `SOCIETY_TEST_DAEMON_FRAMEWORK_DIR`을 지정하면 데몬 자식 프로세스만 그 번들의 프레임워크를 사용한다. 경로가 잘못되면 시험은 중단된다. 실제 사용자 계정과 컨테이너 대신 합성 계정 서비스와 임시 컨테이너를 쓰는 기존 경계는 유지한다. 이 방식으로 서명된 후보 데몬의 Bonjour 발견, TLS 연결과 700,123바이트 양방향 전송을 같은 Mac의 별도 클라이언트 프로세스와 두 차례 확인했다.

기존 호스트에 연결·동기화 중인 기기가 없는지 확인하고 종료를 요청해 프로세스가 끝난 뒤 후보를 시작했다. 새 프로세스가 현재 Mac 컨테이너의 로그인, 소유권과 준비 상태를 회복했고 번들 안의 최신 Helper를 불러왔다. 실행 프로세스의 UDP 포트와 Bonjour 광고 해석 결과도 일치했다. 이는 다른 실제 기기의 인증이나 전송 확인은 아니다. 호스트는 임시 빌드의 독립 프로세스이며 운영체제 재시작 후 자동 재실행을 보장하는 서비스가 아니다. 이전 번들은 복구를 위해 보존한다.

macOS 전체 빌드와 iiSDKBuilder 앱 트리 빌드, 데스크톱 네트워크·Storage 네트워크·로컬 상대 식별·계정 회귀가 통과했다. Windows 로그인 충돌의 원인, 두 물리 기기 사이의 전송과 Windows 호스트 수신은 확인되지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 10:22 KST · 최신 임시 호스트 전환과 실제 번들 데몬의 격리 전송 검사 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T10:22:06+09:00 | 서명된 후보 데몬 검증과 Mac 호스트 전환, 실기기 미검증 범위 기록.

2026-12-14 10:31 KST의 로컬 확인에서 `/Applications/Society/Society.app`의 버전과 빌드는 모두 `0.1.0`이며, 이 설치본의 Helper에는 이번 `received_but_index_failed` 응답이 없다. 이 설치본은 실행하거나 교체하지 않았다. 앞서 실행한 현재 호스트는 별도의 `build/private-network-live-host-v3/Society.app` 데몬이며 설치된 앱을 갱신했다는 뜻이 아니다.

---
수정: Codex (GPT-6) · 2026-12-14 10:31 KST · 설치된 Mac 앱과 임시 호스트의 버전 경계 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T10:31:20+09:00 | 설치된 앱의 버전과 별도 임시 호스트를 구분.

## 2026-12-14 LAN 보조 발견을 포함한 Mac 호스트

iiSocietyHelper에 계정 서명 레코드를 사용하는 데스크톱 LAN 멀티캐스트
발견을 추가했다. Bonjour가 실패하면 멀티캐스트 인터페이스가 참가된 동안에는
Bonjour만 재시도한다. 발견은 후보 정보이며 계정 증명과 TLS 인증을 대체하지
않는다. 자세한 필드·제한과 자동 시험은 [Helper 근거리 동기화 문서](../../../SDK/iiSocietyHelper/docs/Sync/NearbySync.md)를 따른다.

제품의 SDK 패키지 경로를 명시해 Helper를 iiSDKBuilder에서 빌드하고,
기존 임시 번들의 사본에 변경된 라이브러리와 필요한 런타임을 담았다. 일부
빌드 의존성과 기존 번들 런타임의 패치 버전은 달라 아래 시험에서 실제
번들 조합을 사용했다. 이
후보의 서명·기존 지정 요구 사항·권한과 SQLite·TLS 런타임을 확인했다.
후보 데몬을 격리된 합성 계정·컨테이너로 실행한 시스템 발견 시험에서
별도 클라이언트 프로세스의 TLS 연결과 각 방향 700,123바이트 전송이
통과했다. 이 시험은 한 대의 Mac에서 이루어졌다.

추가 격리 시험에서는 시험 데몬과 클라이언트의 Bonjour 등록 호출을 각각
실패시키고 BLE도 껐다. 두 프로세스에 새 Helper 실행 코드가 로드되고 표본에서
Qt가 중복 로드되지 않았음을 확인한 뒤, LAN 멀티캐스트 발견과 TLS를 거쳐 각
방향 700,123바이트를 전송하고 수신 내용을 비교했다. 실제 Mac 호스트의
Bonjour나 사용자 컨테이너는 시험에 사용하지 않았다. 초기 시도는 CTest가
클라이언트 라이브러리 경로를 덮어써 이전 Helper가 로드되었고, 다음 시도는
Qt 런타임이 중복 로드되어 두 격리 시험을 중단했다. 위 성공 결과는 경로를
고친 후의 별도 시험이다.

기존 호스트에 연결이나 동기화 중인 기기가 없는 상태를 확인하고 정상 종료한
뒤 후보를 시작했다. 새 데몬은 `/Volumes/Workspace/Society.societycontainer`의
로그인·컨테이너 준비·네트워크 소유권을 회복했다. 이 데몬의 실제 LAN 발견
패킷에서 서명 필드의 존재와 초대 포트가 데몬의 소켓과 일치함을 확인했으며,
이 관찰 자체는 서명의 암호학적 검증이나 다른 기기의 연결을 뜻하지 않는다.
새 호스트는 `build/private-network-live-host-v4-beacon/Society.app`의 임시
프로세스이고, 기존 v3 번들은 복구용으로 보존한다. 재시작 후 자동 실행을
보장하지 않으며 `/Applications`의 설치 앱은 교체하지 않았다.

12:46 KST에 같은 데몬의 실제 멀티캐스트 광고를 다시 수신하여 로컬 발신
주소와 데몬이 보유한 초대 UDP 포트를 대조했다. 서명된 광고의 기기·계정
범위와 선택한 컨테이너의 기존 암호화 페어링 기록을 대조하고 현재 유효
시간과 HMAC을 검증했다. 계정 키와 광고 내용은 결과에 기록하지 않았으며
검증용 실행 파일과 입력 소스는 삭제했다. 첫 수신 시도는 공유 소켓 옵션이
부족해 포트 바인딩에 실패했고, 두 공유 옵션을 지정한 두 번째 시도에서
검증했다. 이 검사는 다른 기기 등록, TLS 연결 또는 전송을 수행하지 않았다.

12:30 KST의 `vmmap` 표본은 이 데몬의 물리 풋프린트를 약 6.6 GB,
상주 크기를 약 3.2 GB로 표시했다. 대부분의 큰 영역은 `Untagged`로
분류되었다. 이전 호스트의 동시 비교 값과 할당 원인은 확인하지 않았으므로
이번 발견 경로가 그 사용량을 일으켰다고 단정하지 않는다.

12:37 KST 재표본에서는 물리 풋프린트가 약 6.6 GB였으며 쓰기 가능
영역 중 약 6.6 GB가 스왑된 것으로 표시되었다. 소스상 컨테이너를 선택하면
로컬 API의 에이전트 백엔드가 모델 준비와 상주 로딩을 요청할 수 있다.
실행 중인 프로세스에서 모델 카탈로그 잠금은 열려 있었지만 당시에는 실제
모델의 상주 여부와 메모리 할당 원인을 확인하지 못했다. 12:52 KST에 기존
로컬 `ResidentClient`로 상태만 구독했을 때 데몬은 모델 상태를 `ready`로
반환했다. 현재 구현에서 이 상태는 상주 모델의 고정이 완료된 뒤에 설정된다.
이 사실만으로 위 메모리 사용량 전체의 원인을 확정할 수는 없다. 임시 네트워크
호스트와 모델 서비스를 유지했으며 이 점검에서 모델 추론을 요청하지 않았다.

Windows 노트북에서 보고된 로그인 종료의 원인과 설치된 버전은 확인되지
않았으며 새 Windows 빌드도 만들지 않았다. 두 물리 기기 사이의 전송과
Windows 호스트 수신은 계속 미검증이다.

13:13 KST에 실행 중인 Mac 호스트 번들의 `iiWebServer` 라이브러리를 별도
시험 프로세스에 직접 불러와 합성 계정과 로컬 loopback으로 인증을 검사했다.
같은 계정 키에서는 연결과 목록 요청이 성공했고, 다른 키나 계정 증명이 없는
구형 클라이언트는 연결되지 않았으며 호스트 파일 요청과 페어링 기록도 없었다.
잘못된 TLS 인증서 지문도 연결과 파일 요청 전에 거부되었다. 동적 로더 기록으로
해당 번들의 웹서버와 단일 Qt Core가 실제 로드되었는지 확인했다. 최초 두
컴파일 시도는 시험용 헤더 경로가 빠져 실패했고, 경로를 보완한 첫 성공
실행에서는 로더 출력 형식을 잘못 해석해 경로 검증이 실패했다. 출력 판독을
수정하여 네 사례와 로드 경로를 다시 확인했다. 실행 중인 호스트나 실제 계정·
컨테이너를 이 시험의 연결 대상으로 쓰지 않았으며, 임시 시험 소스와 실행
파일은 정리했다. 요약은 [시험 결과](../../../SDK/iiWebServer/build/live-bundle-security-20261214/verification.json)에 있다.
이 결과는 실제 두 기기의 계정 연결이나 Windows 실행을 검증하지 않는다.

## 2026-12-14 인증 후보 우선 변경을 포함한 호스트 전환

중복 발견에서 유효한 계정 서명의 후보를 우선하는 Helper 변경을 포함하여
기존 v4 번들의 별도 사본을 준비했다. 새 Helper의 실행 코드가 iiSDKBuilder
산출물과 같고, 의존성이 기존 번들과 일치하며, 앱과 데몬의 지정 요구 사항·
권한과 중첩 서명이 유지되는지 확인했다. 후보 데몬의 SQLite와 TLS 런타임
검사도 통과했다. 기존 호스트와 설치 앱의 파일은 변경하지 않았다.

후보 데몬을 별도 합성 계정·컨테이너로 실행한 실제 Bonjour 발견 시험에서
TLS 연결과 양방향 각 700,123바이트의 전송이 통과했다. 시험 중 후보 번들의
Helper와 단일 Qt Core가 실제 로드되었음을 확인했다. 시험과 준비·정리
3건의 결과는 [격리 전송 기록](../build/private-network-live-host-v5-verified/synthetic-transfer-verification.json)에 있다.
이는 한 대의 Mac에서 수행한 검사이다.

13:39 KST에 기존 호스트의 연결 기기·동기화, 모델 작업과 에이전트 작업이
유휴인 것을 확인했다. 연결된 로컬 소켓은 OS의 mDNS 서비스뿐이었다. 기존
데몬에 정상 종료를 요청하고 프로세스가 끝난 뒤 후보를 시작했다. 새 데몬은
같은 Mac 컨테이너의 로그인·준비·네트워크 소유권을 회복했으며, 실제
프로세스에서 새 Helper와 단일 Qt Core가 로드되었다. 전환 전 준비 상태였던
상주 모델도 재로딩 후 13:42 KST에 다시 `ready`로 조회되었다. 이 과정에서
모델 추론을 요청하지 않았다.

새 호스트의 멀티캐스트 패킷도 수신하여 서명 필드 형식과 초대 포트가
데몬의 UDP 포트와 일치함을 확인했다. 이 관찰에서는 HMAC을 다시 검증하지
않았다. 새 호스트는 `build/private-network-live-host-v5-verified/Society.app`의
임시 프로세스이며 재부팅 후 자동 실행은 보장하지 않는다. Windows 로그인
종료의 원인, 두 물리 기기 사이의 전송과 Windows 호스트 수신은 여전히
확인되지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 12:09 KST · LAN 보조 발견 후보 검증과 임시 Mac 호스트 전환 기록
수정: Codex (GPT-6) · 2026-12-14 12:22 KST · Bonjour 차단 상태의 합성 전송과 시험 구성 오류 기록
수정: Codex (GPT-6) · 2026-12-14 12:30 KST · 실행 중인 임시 호스트의 메모리 표본과 원인 미확인 상태 기록
수정: Codex (GPT-6) · 2026-12-14 12:41 KST · 호스트의 스왑 표본과 모델 서비스 초기화 경로 기록
수정: Codex (GPT-6) · 2026-12-14 12:46 KST · 현재 호스트의 계정 바인딩과 멀티캐스트 광고 HMAC 검증 기록
수정: Codex (GPT-6) · 2026-12-14 12:52 KST · 실행 중인 데몬의 상주 모델 상태 조회 기록
수정: Codex (GPT-6) · 2026-12-14 13:13 KST · 실제 호스트 번들의 인증 거부와 TLS 지문 시험 기록
수정: Codex (GPT-6) · 2026-12-14 13:43 KST · 인증 후보 우선 변경의 후보 검증과 실행 호스트 전환 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T12:09:00+09:00 | 후보 데몬의 격리 전송 시험, 호스트 전환과 Windows 미검증 상태를 기록.
- 변경: Codex | 2026-12-14T12:22:31+09:00 | Bonjour 차단 상태의 격리 전송과 초기 시험 구성 오류를 기록.
- 변경: Codex | 2026-12-14T12:30:39+09:00 | 임시 호스트의 메모리 사용 표본과 미확인 원인을 기록.
- 변경: Codex | 2026-12-14T12:41:00+09:00 | 임시 호스트의 스왑 표본과 미확인 원인을 기록.
- 변경: Codex | 2026-12-14T12:46:19+09:00 | 현재 호스트의 광고·계정 바인딩과 HMAC 검증 범위를 기록.
- 변경: Codex | 2026-12-14T12:52:54+09:00 | 추론 요청 없이 조회한 실제 상주 모델 상태와 메모리 원인의 한계를 기록.
- 변경: Codex | 2026-12-14T13:13:12+09:00 | 호스트 번들 웹서버의 합성 계정 및 TLS 지문 검사와 시험 범위를 기록.
- 변경: Codex | 2026-12-14T13:43:08+09:00 | 후보 번들 전송 검증, 유휴 확인 후 호스트 전환과 상주 모델 복구를 기록.


## 2026-12-14 Mac Bluetooth 권한 플러그인과 호스트 전환

Mac 데몬은 번들 대상이 아니므로 Qt가 바깥 앱의 `Info.plist`에서 Bluetooth 권한
플러그인을 자동 선택하지 못했다. 이전 실행 중인 데몬에는 관련 플러그인 심벌이
없었고 권한 플러그인을 찾지 못한다는 로그가 있었다. 데몬의 빌드에 Qt의 정적
Bluetooth 권한 플러그인을 명시하고 앱·데몬 심벌 검사 시험을 추가했다. 이전
데몬에서 실패하던 검사는 새 Mac 빌드에서 통과했다. 별도 Qt 시험에서는 권한을
요청하지 않고 정적 플러그인 등록 여부를 비교했다.

기존 활성 번들의 분리 사본에 새 데몬을 넣고 실행 코드, 서명, 지정 요구 사항과
권한을 확인했다. 첫 런타임 검사는 번들 라이브러리보다 개발 경로의 다른 파일을
먼저 읽어 실패했다. 기존 호스트와 같은 번들 라이브러리 검색 경로를 지정한 뒤
SQLite·TLS 검사와 합성 계정·컨테이너를 사용하는 같은 Mac의 두 프로세스 간
양방향 전송이 통과했다. 이 시험은 실제 사용자 컨테이너를 사용하지 않았다.

17:02 KST에 기존 호스트의 연결·동기화와 모델·에이전트 작업이 유휴인 것을
확인하고 정상 종료한 뒤 후보 데몬으로 전환했다. 새 데몬은 같은 계정의 로그인,
컨테이너 준비와 네트워크 소유권을 회복했다. 기존 상주 모델도 다시 준비 상태가
되었고 이 작업에서 추론을 요청하지 않았다. [전환 기록](../build/private-network-live-host-v6-bluetooth-candidate/host-switch.json)과
[전환 후 확인](../build/private-network-live-host-v6-bluetooth-candidate/post-switch-verification.json)에
따르면 해당 시점의 Bonjour 서비스 포트는 새 데몬의 UDP 포트와 일치했고 이전
Bluetooth 플러그인 누락 경고는 관측되지 않았다. 권한 승인 여부와 다른 기기의
Bluetooth 발견은 확인하지 않았다.

이 호스트는 `build/`의 임시 번들로 실행되며 재부팅 후 자동 실행은 보장하지 않는다.
상대 기기가 발견되지 않아 파일 서버는 대기 중이었다. 두 물리 기기 전송과
Windows 호스트 수신은 여전히 검증되지 않았다.

---
수정: Codex (GPT-6) · 2026-12-14 17:30 KST · Mac 데몬 Bluetooth 플러그인과 호스트 전환 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T17:30:00+09:00 | Mac 데몬 Bluetooth 플러그인과 호스트 전환 검증 기록.

## 2026-12-14 계정 기록 감시자의 지연 재구성 수명

계정 기록의 변경 알림이 짧은 간격으로 두 번 발생하면 이전 감시자가 예약한
재구성이 첫 번째 작업에서 감시자를 교체한 뒤에도 남을 수 있다. 이전 구현은
원시 주소만 비교했으므로 새 감시자가 같은 주소를 재사용하면 오래된 작업을
새 세션의 작업으로 오인할 수 있었다. 변경된 구현은 알림을 보낸 감시자의
`QPointer` 수명과 현재 감시자 일치를 함께 검사하며, 실행 컨텍스트가 살아
있는 동안에만 지연 재구성을 수행한다. 계정 기록 변경 시 기존 네트워크를
먼저 중지하고 동기화 소유권이 있을 때 재구성하는 계약은 유지한다.

실제 `AccountRecordWatcher`를 동일 저장 공간에 다시 생성하는
[회귀 시험](../tests/account_record_reload.cpp)에서 이전 주소 비교 구현은
오래된 작업까지 실행하여 재구성이 두 번 일어났고, 변경 후에는 한 번만
일어났다. 새 감시자가 예약한 후속 작업은 실행되었다. 별도 암호화 저장소를
쓰는 로그인·로그아웃 전달 시험도 실제 지연 재구성 함수를 사용하며 통과했다.
이 결함과 사용자가 보고한 Windows 로그인 직후 종료의 인과관계는 확인되지
않았다. 현재 Windows 충돌 로그를 확인할 수 없어 원인을 확정하지 않았다.

[iiSDKBuilder macOS 제품 빌드](../build/iiSDKBuilder/macos-account-reload-product-20261214/report.json)와
[Windows 교차 제품 빌드](../build/iiSDKBuilder/windows-account-reload-20261214/report.json)는
Society, 데몬 및 제거 도구의 빌드를 완료했다. 초기 macOS 시도는 네이티브
도구가 iiGUI 0.5.0을 선택하여 실패했으며 기존 0.6.4 경로를 빌드 설정에
지정하여 다시 빌드했다. 두 빌드는 실행·설치를 요청하지 않았고 설치된 앱은
교체하지 않았다. Windows 감시자 회귀 시험 실행 파일도 교차 컴파일했으나
Windows에서 실행하지 않았다.

macOS에서 감시자 재구성, 동기화 소유권, 다른 컨테이너 격리 및 데스크톱
비공개 네트워크 회귀 시험이 통과했다. 새로 빌드한 데몬과 다른 시험
프로세스가 독립된 합성 계정·컨테이너로 시스템 발견, TLS 연결과 각 방향
700,123바이트의 전송을 완료했다. 별도의 두 프로세스 발견 시험에서는 다른
개인 키를 가진 후보가 신뢰된 연결 정보를 얻지 못했다. 두 시험 모두 한 대의
Mac에서 수행했고 실제 사용자 계정·컨테이너는 시험 대상으로 사용하지 않았다.

[Windows PE 정적 검사](../build/iiSDKBuilder/windows-account-reload-20261214/static-product-msys.json)는
선택한 75개 이미지의 내부 이름 심벌 21,666개와 내부 순번 24개에서 누락을
찾지 못했고 `dnssd.dll`의 일반 가져오기도 발견하지 못했다. 동일 이름의 서로
다른 Core, Core Observation, 파일 제공 Native DLL 후보 3종은 남아 있으며,
운영체제 DLL·동적 로딩·ABI·실제 실행은 검사 범위 밖이다. 이 교차 빌드는
앞서 기록한 공유 SQLite 및 ICU 시험 의존성을 사용하므로 배포본이 아니다.
외부 파일의 이전 동기화 이력 시험 한 건도 앞 절의 미해결 상태로 남는다.

사용자가 지정한 Mac 컨테이너를 제공하는 임시 호스트는 기존 v6 번들에서 계속
실행 중이다. 이번 감시자 변경은 해당 실행 중인 호스트에 반영하지 않았다.
마지막 확인에서는 로그인과 컨테이너 준비가 완료되었으나 상대 기기가 발견되지
않아 파일 서버는 대기 중이었다. 실제 두 기기 사이의 전송, Windows 호스트
수신과 Windows 로그인 종료의 원인은 계속 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 18:53 KST · 계정 감시자 지연 재구성의 수명 보호와 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T18:53:38+09:00 | 오래된 계정 재구성 작업의 차단과 빌드·시험 범위를 기록.

## 2026-12-14 데스크톱 재발견과 Mac 호스트 반영

한 번 연결한 다른 데스크톱도 저장된 주 호스트 경로로 서명된 새 발견을 요청한다.
이는 같은 계정의 등록 호스트와 다른 기기일 때만 수행하며, 저장된 주소만으로
파일 접근을 허용하지 않는다. 응답을 받기 전 등록 호스트가 바뀌면 이전 호스트의
응답을 버리고 새 등록 호스트의 확인을 기다린다. 상세한 범위와 저장 경로가
낡았을 때의 제한은 [Helper 문서](../../../SDK/iiSocietyHelper/docs/Sync/NearbySync.md)를 따른다.

제품의 [데스크톱 재연결 시험](../tests/tst_networkdrive.cpp)은 합성 계정과 두
독립 컨테이너를 연결한 뒤 발견 서비스의 발표를 중단하고 클라이언트를 교체한다.
이전 Helper를 실제로 로드한 실행은 재연결에서 실패했고, 새 Helper를 로드한
실행은 새 TLS 페어링과 파일 양방향 전송까지 통과했다. 이는 한 Mac에서 수행한
격리 시험이다. 계정 호스트 변경 중 지연 응답에 대한 별도 Helper 회귀도 수정
전 실패하고 수정 후 통과했다.

[iiSDKBuilder macOS 제품 빌드](../build/iiSDKBuilder/macos-desktop-resume-20261214/report.json)와
[Windows 교차 제품 빌드](../build/iiSDKBuilder/windows-desktop-resume-20261214/report.json)가
완료되었다. macOS 제품 회귀에서는 최초 실행 시 파일 제공자 카탈로그가 다른
설치본의 Native 라이브러리를 불러와 두 시험이 시작 전에 중단되었다. CTest의
검색 경로를 선택된 Native SDK에 맞춘 후 계정 감시자·소유권·컨테이너 격리·
데스크톱 비공개 네트워크와 준비·정리 6건이 통과했다. 별도의 시스템 발견과
합성 데몬 전송 시험도 통과했다.

Windows의 [PE 정적 검사](../build/iiSDKBuilder/windows-desktop-resume-20261214/static-product-msys.json)는
선택한 75개 이미지와 내부 심벌 21,666개 및 내부 순번 24개에서 누락을 찾지
못했다. 서로 다른 같은 이름의 DLL 후보 3종, 동적 로딩과 실제 ABI는 여전히
검증 범위 밖이며, 이 빌드는 앞서 기록한 ICU 시험 의존성을 사용하므로
배포본이 아니다. Windows에서 실행하거나 설치하지 않았다.

기존 Mac 호스트의 연결·동기화, 모델과 에이전트 작업이 유휴인 것을 확인하고
새 Helper만 포함한 서명된 분리 후보로 정상 전환했다. 후보의 실행 코드와
Helper 빌드 산출물, 기존 공개 심벌, 앱 서명과 권한을 비교했고, 합성 계정의
양방향 전송을 확인했다. [전환 후 기록](../build/private-network-live-host-v8-desktop-resume/post-switch-verification.json)에
따르면 사용자가 지정한 컨테이너의 로그인·준비·네트워크 소유권과 기존 상주
모델의 준비 상태가 회복되었다. 이 작업에서 모델 추론을 요청하지 않았다.

현재 호스트는 `build/private-network-live-host-v8-desktop-resume/Society.app`의
임시 프로세스이며 재부팅 후 자동 실행은 보장되지 않는다. 상대 기기가 없어
파일 서버는 대기 상태이다. 데몬 실행 파일은 이전 호스트의 것을 유지했으므로
앞 절의 계정 감시자 수명 수정은 현재 실행 중인 데몬에는 반영되지 않았다.
Windows 로그인 종료의 원인과 두 물리 기기의 전송, Windows 호스트 수신은
계속 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 19:48 KST · 데스크톱 재발견과 최종 Mac 임시 호스트 전환 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-14T19:48:09+09:00 | 저장 경로 재발견, 호스트 변경 경합 및 Mac 호스트 전환을 기록.

## 2026-12-14 원격 파일 응답의 경로 확인

같은 LAN에서 계정에 등록된 호스트의 논리 컨테이너를 탐색할 때
`RemoteContainerAccess`는 기존 컨테이너 UUID 확인에 더해 `drive.stat`과
`drive.read`의 응답 경로가 요청한 경로와 정확히 같은지 확인한다. 경로가 없거나
문자열이 아니거나 다른 파일을 가리키면 해당 응답을 거부한다. 이는 잘못 연결된
응답을 선택한 파일의 정보나 내용으로 저장하지 않기 위한 검사이며, 호스트 자체가
임의의 내용을 반환하는 경우를 암호학적으로 검증하는 기능은 아니다.

macOS arm64에서 최신 Helper 빌드에 연결한 Society `build/`의 전체 빌드가
완료되었다. 최종 빌드 후 `Society.DesktopPrivateNetwork`,
`Society.ContainerAccountIsolation`, `Society.NativeFilesViewModel` 및 시험
준비·정리가 통과했다. 새 회귀 검사는
파일 정보와 데이터 응답 각각에서 일치하는 경로와 다른 경로·숫자·누락을 검사한다.
기존 데스크톱 시험은 합성 계정과 컨테이너, 가짜 발견 서비스 및 루프백 TLS로
등록 호스트 탐색, 송수신, 재접속과 독립 컨테이너의 보존을 검사한다. 실제 두
물리 기기, 설치 앱과 운영 계정은 이 시험의 대상이 아니다.

`Society.NativeFilesViewModel`은 통과했다. `Society.Discovery`의 기존 한 사례는
변조 광고 이후 이전에 인증된 경로를 미검증으로 바꾸길 기대하지만, 현재 Helper는
유효한 기존 경로를 보존해 그 기대와 일치하지 않았다. `Society.SyncOwnership`의
전체 CTest는 두 차례 모두 15초 제한에 도달했다. 이 두 결과를 통과로 처리하지
않으며, 실제 두 기기 연결과 Windows 실행도 계속 미검증이다.

---
수정: Codex (GPT-6) · 2026-12-14 22:06 KST · 원격 파일 응답 경로 검증과 자동 검사 범위 기록
수정: Codex (GPT-6) · 2026-12-14 23:16 KST · 전체 빌드와 최종 관련 검사 결과 기록
수정: Codex (GPT-6) · 2026-12-15 01:37 KST · 계정에 등록된 호스트를 통한 데스크톱 최초 병합 정책을 반영

## 작성·변경 기록

- 변경: Codex | 2026-12-14T22:06:01+09:00 | 원격 파일 정보·데이터의 경로 검증과 회귀 검사 및 미해결 시험 결과를 기록.
- 변경: Codex | 2026-12-14T23:16:06+09:00 | macOS 전체 빌드와 최종 관련 자동 검사 결과를 기록.
- 변경: Codex | 2026-12-15T01:37:37+09:00 | 계정에 등록된 호스트를 통한 데스크톱 최초 병합 정책을 반영.
