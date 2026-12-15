> 계정 호스트 정책 ( 2026-09-21 ): 제공된 서버의  `societyContainerDrive.hostDeviceId` 와  `containerId` 가 저장된 미러 바인딩 및 발견 선거보다 우선합니다. 수동  QR 도 상호 계정 증명을 필요로 합니다. 계정 변경은 현재 피어 접근을 취소하며, 승인된 대체 항목은 새 네임스페이스를 받기 전에  `.society-sync/detached/` 에 기존 콘텐츠를 유지합니다. [페어링](Pairing.md)을 참조하세요.

# Society 컨테이너 동기화와 SDK 책임

앱 협업·인증·발견·자동 페어링·호스트 접근은 통합 iiSocietyHelper 0.10.0이 담당하며, 기기 간 복제는 같은 Core 라이브러리의 Sync 구현을 사용한다. Dreamscapes는 Society 앱이 중단되어도 앱 안의 iiSocietyHelper로 호스트에 연결한다. 생성은 로컬 iiLocalDiffusion이 담당한다. [이미지 생성 책임](Generation.md)을 참조한다.

- 계층: iiAccountManager 0.2.6; 담당 책임: 계정 검증·인증 상태·세션 바인딩·이벤트 기반 갱신·캐시 수명
- 계층: Society 앱; 담당 책임: 보안 그룹 저장소 제공, LAN 발견·자동 페어링, 계정 기반 자체 서버 연결·NAS 호스팅, 호스트 선택, 데몬·모바일 백그라운드 수명과 사용자 화면
- 계층: iiSocietyHelper 0.10.0; 담당 책임: 기기 내 관측·메시지/ACK·객체 스냅샷·계정 참조·로컬 Container 접근
- 계층: iiSocietyHelper Core의 Sync; 담당 책임: Namespace authority·리비전 그래프·변경 저널·저장 공급자·청크 복제·원격 Files 탐색
- 계층: iiSocietyContainer 0.14.0; 담당 책임: 드라이브 UUID·9개 영역·로컬 공유 및 Files 전용 OS 투영
- 계층: iiWebServer 0.6.0; 담당 책임: 계정으로 인증된 일반 연결과 TLS, 요청·응답·Files 전용 전송 원시 기능

Sync는 Helper Core의 내부 기능이며 별도 SDK를 링크하지 않는다. Monitoring은 같은 패키지의 독립 네이티브 구성요소이다. 하위 SDK는 Society 앱을 참조하지 않는다. 새 외부 의존성은 없으며 기존 Qt/SQLite·Container·ServerHost를 재사용한다. 파일 시스템·버전·충돌의 상세 계약과 외부 문서는 [Sync README](../../../SDK/iiSocietyHelper/docs/Sync/README.md)에 있다.

## Namespace와 저장 공급자

자체 호스팅과 클라우드 호스팅은 동일한 authority 모델이다. 고정 호스트가 진실 소스이며, 논리 Namespace 아래의 Revision Graph → Change Journal → Object Metadata가 상태를 결정한다. Mac Storage·NAS·S3는 호스트 권한 아래의 저장 공급자이다. 제공자 변경과 연결 장애가 다른 primary host를 만들지 않는다. Mac 호스트는 연결된 peer가 없어도 로컬 변경을 확정하며, 클라이언트의 오프라인 편집은 제출 대기 상태로 남는다. 서버 relay와 LAN/TLS는 같은 저널을 복제한다.

SDK의 `objectMetadata()`는 확정 상태, `record()`는 작업 상태를 반환한다. 공급자 배치/복구는 `Controller::placeObject`/`restoreObject`와 `ObjectProvider`를 사용한다. 외부 공급자의 endpoint·자격 증명은 호스트 설정이며 다른 기기에 복제하지 않는다. 현재 배치는 명시적 파일 단위이며 앱의 로컬 투영을 유지한다. [SDK Namespace 계약과 검증 범위](../../../SDK/iiSocietyHelper/docs/Sync/Namespace.md)를 따른다.

호스트의 로컬 저널은 캐시된 계정 세션의 안정적인 scope로 열린다. LAN 페어링 증명을 갱신할 수 없거나 증명이 만료돼도 로컬 변경 확정은 계속된다. 이 scope는 원격 접근 권한이 아니며 다른 기기와의 연결은 유효한 계정 증명·TLS 검사를 계속 요구한다. 로그아웃하거나 런타임을 중지하면 해당 계정의 저널 작업도 닫는다. `Society.Account`는 페어링 증명이 있는 경우와 없는 경우 모두 인터넷·peer 없이 확정·재열기를 검사한다.

## 실행 흐름

오프라인 호스트 회귀 검사는 대상 파일의 메타데이터가 스토리지 맵에 공개될 때까지 기다린 뒤 런타임을 중단한다. 게시된 리비전이 보존되고 최종 head와 파일 기록이 재열기 후에도 유지되는지 확인한다. 초기 폴더 등록도 head를 변경하며 화면 알림은 비동기이므로, 임의의 head 변경만으로 해당 파일의 저장이 끝났다고 판단하거나 화면 snapshot을 최종 head와 동일시하지 않는다.

1. AccountController가 그룹 캐시의 로그인 상태와 연결 설정을 복원한다.
2. NearbyDevices와 AutomaticPairing이 계정 증명·기기 nonce·TLS 지문을 확인하여 LAN에서 자동 연결한다. 계정 서비스가 유효한 관리형 중계 주소를 안내하면 기기 인증 WebSocket도 함께 연결한다. 같은 호스트에 LAN 경로가 있으면 우선 사용하고 없으면 중계를 사용한다. 기존에 명시적으로 저장된 자체 서버 설정은 별도 호환 경로로 유지한다.
3. NetworkDriveController가 현재 컨테이너와 계정 scope, 인증된 peer ID 목록, 원격 호스트를 Sync Controller에 제공한다.
4. Sync는 계정에 등록된 호스트와 컨테이너의 descriptor를 확인한다. Society 데스크톱 데몬의 첫 연결은 기존 로컬 파일을 먼저 기록하여 호스트에 제출할 변경으로 보존하고, 같은 경로의 충돌은 양쪽 내용을 충돌 사본으로 유지한다. 호스트 UUID를 채택하고 초기 상태와 전송 중 변경을 받은 뒤 미러를 공개한다. 이미 바인딩된 호스트를 교체하는 경우에는 기존 복구 영역 분리 정책을 유지하며, 이 데스크톱 정책을 켜지 않은 소비자는 기존 정책을 따른다. 이후 변경은 호스트가 확정한 리비전·저널·결과 파일로 교환하고, 업로드 ACK 이후에도 확정 결과 수신까지 회차를 유지한다.
5. 양방향 해시·매니페스트 페이지의 교환과 마지막 ACK가 끝난 뒤 파일 바이트를 전송한다. 로컬 변경은 75ms로 합친 파일 감시 이벤트로 시작하고, 1초 간격 재검사로 원격 변경·누락을 회복한다. 대형 전송도 약 1초마다 청크 경계에서 매니페스트를 갱신하여 삭제와 작은 파일을 먼저 처리하고 부분 파일의 다음 오프셋부터 이어간다. 한 요청·해시·파일 적용에 걸리는 시간은 이 예약 간격에 포함되지 않으므로 완료 시간의 상한은 아니다. 새 파일 바이트가 없으면 변경 목록만 교환한다. Devices 화면은 동기화 상태·오류를 표시한다.

주기 동기화는 파일 뷰를 초기화하지 않는다. Sync는 전용 작업 스레드에서 실행하고, 완료 후 컨테이너 확인도 기존 QtConcurrent 작업으로 합쳐 처리한다. 동일한 미러 상태와 동일한 디스크 결과는 화면 변경 알림을 내보내지 않는다. 파일 뷰는 SDK StorageDirectoryModel 인스턴스를 유지하여 호스트 목록·프리뷰와 로컬 보유 파일을 합치고, 1초 갱신에서 변경된 결과만 반영한다. 실제 파일 추가·삭제로 Qt가 행을 다시 게시할 때에도 파일 경로로 선택 항목을 복원하고 유효 범위 안에서 스크롤을 유지한다. 모델 재생성은 사용자가 경로나 필터를 바꿀 때만 수행한다. 컨테이너 전환 뒤 도착한 오래된 결과는 폐기하고, 확인 도중 다른 폴더로 이동한 경우 이전 경로 검사로 현재 탐색 위치를 되돌리지 않는다. 회귀 검사는 반복 완료 신호 이후 모델·선택·스크롤 유지와 실제 파일 추가·삭제 반영을 함께 확인한다.

한 기본 호스트와 여러 클라이언트 형태이다. 기본 호스트는 데스크톱 또는 NAS·자체 서버에서 실행하는 SocietyDaemon이다. [자체 호스팅 문서](SelfHosting.md)를 따른다. 각 클라이언트의 업로드는 호스트를 통해 다른 클라이언트의 다음 회차에 전달된다. 모바일은 전경과 허용된 백그라운드 시간에 내려받기와 올리기를 모두 수행하며 Files/Sync 리스너를 만들지 않는다. 백그라운드 실행 시간 만료·로그아웃·계정 만료·컨테이너 변경은 이전 전송과 작업을 취소한다. 돌아온 뒤 현재 연결의 기기 권한으로 재개한다.

모바일에서 연결된 동기화 회차가 실행 중일 때만 화면 자동 잠금을 늦춘다. 완료·연결 해제·비활성 또는 백그라운드 상태에서는 즉시 해제한다. 수동 화면 잠금이나 백그라운드 실행 제한을 우회하지 않는다. OS 설정을 변경하지 않고 앱 범위의 [Apple idle timer](https://developer.apple.com/documentation/uikit/uiapplication/isidletimerdisabled)와 [Android 화면 유지 플래그](https://developer.android.com/develop/background-work/background-tasks/awake/screen-on)를 사용한다.

일반 수동 QR 연결은 Files 접근 권한만 갖는다. 공개 계정 해시나 QR 소지만으로 Models 등 전체 영역을 복제하지 않는다. 계정 증명으로 승인된 LAN 기기와 계정 세션에 기기를 바인딩한 관리형 중계가 전체 동기화에 참여한다. LAN과 관리형 중계가 함께 준비되면 둘 다 유지하며, 중계가 끊겨도 인증된 LAN 경로는 계속 사용할 수 있다.

## 저장과 개인정보 경계

9개 영역의 일반 파일·디렉터리와 삭제 기록을 대상으로 한다. 컨테이너 UUID는 호스트와 모든 클라이언트가 공유한다. 매니페스트의 `localIdentifier`는 기기별 OS 등록을 유지하고 `replicaReady`는 초기 미러 공개 여부를 나타낸다. `.society-sync/` 저널·임시 청크·복구 파일과 replica UUID는 기기마다 유지한다. 로그인 쿠키·계정 스냅샷·seed·페어링 이력은 기존 [보안 그룹 상태](GroupState.md)에 보관하며 Sync에 전달하지 않는다. Finder와 모바일 OS 파일 앱의 공개 드라이브는 계속 `Files/`만 보여준다.

Helper 관측과 SQLite 메시지/ACK는 별도 로컬 런타임 디렉터리에 둔다. Helper를 동기화 컨테이너 내부나 알려진 네트워크 파일 시스템에서 시작할 수 없다. 실행 후 해당 위치가 컨테이너 내부가 되어도 다음 작업에서 기록을 거부한다. 로컬 앱은 Helper로 완료된 컨테이너 파일을 작성하고, 그 파일의 다른 기기 복제는 Sync에 맡긴다.

Sync 자체는 iisacc.com 요청을 생성하지 않는다. 유효한 캐시가 있는 LAN 동기화는 인터넷이 없어도 동작한다. 최초 로그인·권한 준비·변경 및 만료 이벤트 정책은 [AutomaticPairing.md](AutomaticPairing.md)의 계정 수명을 따른다.

## 데이터 보존과 제약

최초 클라이언트 내용은 `.society-sync/detached/<이전 UUID>-<마이그레이션 UUID>/`에 영역별로 보존하며 호스트에 섞지 않는다. SQL 이동 계획·원자적 UUID 채택·중단 복구로 영역 루트는 항상 유지한다. SHA-256 검증 후 파일 단위로 원자적 교체한다. 손상·중단 시 기존 목적지를 유지하고 다음 회차에 재시도한다. 동시 편집의 다른 내용은 충돌 사본으로 남긴다. 오래된 기준의 파일 제출은 호스트의 확정 상태를 유지하고 다른 파일 내용을 충돌 사본으로 보존한다. 비어 있지 않은 디렉터리를 삭제나 파일로 덮지 않는다. 대소문자·정규화 충돌은 오류로 드러낸다. 동일 호스트가 다른 드라이브를 선택하면 이전 미러·미전송 변경을 보존하고 새 드라이브를 초기 미러링한다. 다른 primary로의 임의 전환은 거부한다.

교체·삭제된 일반 파일은 기기 로컬 `.society-sync/recovery/`에 경로 JSON과 hard link로 남는다. 삭제 기록·복구 자료는 자동 삭제하지 않는다. 이는 파일 단위 복제이며 여러 파일이나 실행 중인 SQLite DB의 트랜잭션 스냅샷이 아니다. 소비 앱은 닫힌 DB·정상 백업·완료된 파일을 저장해야 한다.

파일 적용 구현은 POSIX(macOS/iOS/Android/Linux)와 Windows NT 핸들 기반 구현이다. Windows는 디렉터리 상대 열기·원자적 교체, reparse point 거부, 파일 ID 고정, hard link 복구를 사용한다. 로컬 볼륨의 hard link 지원이 필수이며 예약 이름·ADS·끝의 점/공백은 원본을 보존한 채 오류로 처리한다. Windows 페어링 직후의 Files 목록과 읽기·생성 서비스도 Sync의 같은 파일 접근 구현을 사용한다. OS 제공자의 Windows Files/Dokan 기능과 Sync의 전체 컨테이너 복제는 별도 책임이다. 물리 기기 간 Wi-Fi 연결·모바일 실행 검증 범위는 작업 보고서에 따로 기록한다.

## 검증

SDK의 실제 파일/SQLite 검사와 loopback TLS 검사는 손실 ACK·재시작·증분 전송·동시 편집·삭제·유형 충돌·파일명 충돌·심볼릭 링크·컨테이너 교체·손상 해시·인증 거부를 포함한다. 설치 소비자가 같은 기능을 설치 헤더·라이브러리만으로 검사한다.

Society.Account 통합 검사는 합성 계정 두 개 세션으로 자동 발견→페어링→TLS 연결→Models 700,000바이트 내려받기와 Files 올리기까지 실행하고 실제 바이트를 비교한다. HTTP 요청은 2회의 로그인과 2회의 권한 발급에서 증가하지 않는다. 기존 수동 QR·Files 탐색·모바일 호스트 거부 검사를 유지한다.

`tools/build_ios.py`, iOS presets, `tools/build_android.py`는 각 ABI에서 Container/ServerHost 뒤에 통합 Helper를 설치한다. iOS는 정적 링크하고 Android는 Helper 공유 라이브러리를 APK에 포함한다. Sync와 Remote를 별도 패키지로 빌드하지 않는다. 빌드·설치·실행 결과는 `build/responsibility-boundary/REPORT.md`에 기록한다.

2026-09-10 실제 Mac 호스트와 iPhone 클라이언트에서 같은 UUID 채택, 32% 중단 후 이어받기, 초기 미러 완료, 양쪽의 생성·수정·삭제 및 호스트 종료 후 재실행·자동 재연결을 검증했다. iPhone의 8개 영역을 직접 복사해 독립적으로 SHA-256을 계산한 결과 17개 파일 6,941,660,775바이트가 Mac 원본과 일치했다. 인터넷 연결을 차단한 검사는 아니며, Android는 빌드 검증 범위이다. 실기기 증거와 산출물은 로컬 `build/host-mirror/REPORT.md` 및 `evidence.json`에 기록했다.

## 동일 드라이브 화면과 native 제공자

미러가 완료되기 전 앱은 이전 독립 파일 목록·모델 가져오기·native 연결을 열지 않는다. 완료 후 DriveController를 다시 열고 대시보드·파일 모델을 갱신한다. Apple은 기기별 기존 File Provider domain을 유지하고 논리 UUID를 재채택하여 중복 드라이브를 만들지 않는다. 기존 provider anchor는 유지해 이전 파일 제거와 새 파일 추가를 OS에 전달한다. Android는 바뀐 매니페스트를 감지하여 cached DriveStore를 다시 만들고 루트 변경을 알린다. 완료된 미러는 오프라인에도 사용할 수 있다.

Storage의 초기 미러 화면에는 현재 파일의 전송률·준비 단계·오류를 직접 표시한다. 연결된 상태에서 다시 연결하라는 고정 문구를 보여주지 않는다. 파일명과 오류는 일반 텍스트로 렌더링한다.

처음 정한 호스트는 로컬 primary 기록과 서명된 발견 메타데이터로 유지한다. 미러의 primary가 오프라인이어도 다른 독립 드라이브를 자동 승격하지 않는다. 계정 판단과 서버 이벤트 정책은 iiAccountManager에 그대로 위임하며 이 과정에는 새 서버 요청이 없다.

실기기 검증용 `SOCIETY_GROUP_STATE_RUNTIME_PROBE=ON` 빌드는 `SOCIETY_GROUP_STATE_PROBE_STAGE=mirror-inspect|mirror-write|mirror-remove`일 때만 최대 100분간 `Documents/mirror-probe.json`에 UUID·준비/연결 상태와 합성 파일의 해시를 기록한다. 쿠키·계정 ID·토큰·실제 파일 내용은 출력하지 않는다. 쓰기/삭제는 준비된 드라이브의 `Files/Society-mirror-check-<소문자 영숫자 또는 하이픈>.txt` 한 개만 대상으로 하며, 기존 파일을 덮지 않고 삭제 시 예상 합성 내용과 일치해야 한다. 검사 후 기본 빌드 옵션은 OFF로 유지한다.

검사 기록에는 자동 페어링 활성 여부·검증된 인접 기기 수·연결 단계·전경 상태·OS 백그라운드 실행 허가 여부도 포함한다. `SOCIETY_MIRROR_PROBE_RESUME=1`을 명시하면 첫 표본에서 앱의 정상 재개 API를 한 번 호출해 이전 수동 검사에서 저장된 일시정지를 해제한다. 계정 증명과 권한 검사는 동일하게 유지한다. ClientOnlyNetwork 검사는 전경 전송 중 유지와 완료·연결 해제·비활성·백그라운드 해제를 검증한다.

iOS의 선택적 discovery 진단 모드는 UIKit에 화면 유지 상태가 적용되거나 해제된 시점도 기록한다. 수동 잠금·앱 전환과 자동 잠금 정책 적용을 구분하는 검사 근거이다.

## 자동 백그라운드 동기화

macOS 로그인 서비스의 SocietyDaemon --sync는 보안 그룹 캐시를 복원해 GUI가 마지막으로 선택한 컨테이너를 동기화한다. 그룹 상태의 SyncRuntime에는 선택 경로만 보관하며 계정 비밀을 복제하지 않는다. foreground.lock과 owner.lock으로 한 기기의 GUI·데몬·중복 창이 같은 기기 ID를 동시에 연결하지 못하게 한다. GUI가 우선하며, 소유권 변경 때 이전 연결을 정리한 후 새 프로세스가 계정 증명과 TLS를 다시 확인한다. 잠금은 250ms마다 확인하고 비정상 종료된 프로세스의 잠금을 복구한다. 상세 등록은 [SocietyDaemon.md](SocietyDaemon.md)에 있다.

iOS는 전경 연결 시 UIKit beginBackgroundTask를 준비하고 앱 전환 후에도 현재 동기화 회차를 계속한다. 완료 시 즉시 반환하고, expiration handler 또는 실행 허가 실패 시 연결을 정리한다. iOS의 실행 시간은 OS가 정하며 독립 상주 데몬이나 무기한 LAN 실행은 제공하지 않는다. [Apple 실행 시간 연장](https://developer.apple.com/documentation/uikit/extending-your-app-s-background-execution-time)의 계약을 사용한다.

Android는 같은 프로세스의 비공개 dataSync foreground service와 전송 알림·제한된 CPU wake lock을 사용한다. 서비스는 앱이 전경일 때 시작하고 회차 완료·OS 시간 만료·15분 회차 한도에서 중단한다. Android 15의 dataSync 예산 종료도 onTimeout으로 처리하며 강제 종료 후 자체 부활하지 않는다. 허용 시간이 끝나면 저장된 청크와 커서에서 전경 복귀 시 다시 시작한다. [Android foreground service 시작](https://developer.android.com/develop/background-work/services/fgs/launch), [실행 시간 제한](https://developer.android.com/develop/background-work/services/fgs/timeout), [Qt 백그라운드 실행](https://doc.qt.io/qt-6/android-services.html)을 따른다.

Society.SyncOwnership은 GUI 우선권·동시 소유 방지·종료 후 데몬 재획득·경로 보존을 검사한다. Society.ClientOnlyNetwork는 백그라운드 허가·만료·이전 콜백 무효화·연결 유지·전경 복귀를 검사한다. 설치된 SDK 소비자와 물리 기기·서비스 실행 검증은 build/automatic-sync/REPORT.md에 별도로 기록한다.

네이티브 회귀 검사는 동적 Qt의 각 테스트 실행 파일에서 반복되는 QML 정적 플러그인 검색을 생략하며, 실제 QML 로딩은 기존 GUI 테스트로 검사한다. 빌드/실행 검증 시 셸의 DYLD_LIBRARY_PATH·DYLD_FRAMEWORK_PATH·QML_IMPORT_PATH·QML2_IMPORT_PATH가 설치 경로를 덮어쓰지 않도록 제거해야 한다. CMake의 패키지 선택과 실제 로드된 dylib는 별도로 확인한다.

Apple 기기의 파일 해시는 CommonCrypto SHA-256을 사용한다. 같은 Mac의 512MiB 메모리 입력에서 기존 Qt 5,677ms와 CommonCrypto 228ms를 관측했고 결과가 일치했다. 이 수치는 해시 계산 측정이며 네트워크 전송 속도나 모든 기기의 성능 보장은 아니다. 파일 상태가 바뀐 대용량 모델은 첫 식별 정보 교환 전에 전체 해시를 다시 검증하며 이후 동일 상태는 저널의 검증된 해시를 재사용한다.


## 모바일 시작과 화면 응답성

모바일과 `SOCIETY_CLIENT_ONLY`에서는 컨테이너 경로 설정이 디스크를 읽지 않고 SDK의 `inspectContainer`에 조회를 예약한다. QML의 `containerReady`와 동기화 상태는 메모리의 UUID·미러·primary host snapshot만 읽는다. 최초 조회가 끝날 때까지 자동 호스트 선택을 보류하며, 전경 복귀·주기 재확인·미러 변경·동기화 완료 시 비동기로 상태를 갱신한다. 컨테이너나 계정이 바뀌면 이전 조회 결과를 폐기하고, 동일 snapshot은 화면 모델을 다시 갱신하지 않는다.

SDK는 열기·SQLite·감시·해시·매니페스트·전송을 작업 스레드에서 실행한다. 원격 Files 다운로드의 목적지 열기·청크 검사·쓰기·최종 저장도 별도 작업 스레드에서 처리한다. UI에는 queued 결과와 진행 상태를 전달하며 완료 파일을 저장한 뒤 완료를 알린다. 모바일 실행권 반납은 비동기 `close`, 객체 소멸은 `shutdownAsync`를 사용한다. 데스크톱의 프로세스 실행권 인계는 기존 `closeAndWait`를 유지한다. OS가 부여하는 백그라운드 시간은 기존 정책을 따른다.

Society는 Namespace 계약을 포함하는 iiSocietyHelper Sync 0.8.0 이상을 요구한다. `Society.ClientOnlyNetwork`는 앱 진입의 비동기 반환, 파일을 다시 열지 않는 getter, 전경 복귀 시 재확인과 오래된 컨테이너 결과의 폐기를 검사한다. SDK 테스트는 다운로드 원자성과 실제 TLS 동기화도 함께 검증한다.

iOS 에서 전경 앱 열기 추월은 실제 파일 및 사진 작업에 대한 계속 처리 권한을 자동으로 요청합니다. 두 큐가 모두 완료되면 종료되며 취소/만료에 따르고 다음 활성화 시 재개됩니다. [iOS 수명 주기 및 제스처](iOS.md#app-opening-sync-and-touch-navigation)를 참조하세요.

## 메타데이터 우선·선택 다운로드

호스트의 파일명·논리 경로·크기·버전과 작은 프리뷰를 먼저 받는다. Files와 Generation History는 원본이 없어도 항목을 표시한다. 일반 파일 열기와 갤러리의 View original은 해당 파일의 다운로드가 끝나야 실행된다. Photos도 alias·프리뷰만 자동 수신하고 원본 열기/다운로드 시 원본을 받는다. 로컬에서 완성한 파일은 호스트로 업로드하며 전원이 꺼지거나 연결이 끊겨도 파일과 저널이 재시도의 근거로 남는다.

모바일 Society와 소비 앱은 `.society-sync/client-session.lock`으로 동일 기기의 세션을 직렬화한다. Society의 백그라운드 회차 종료나 실행 허가 만료 시 작업을 닫고 점유를 해제하며, Dreamscapes는 앱 내부 SDK로 이어받는다. 계정 scope는 AccountSession의 단일 계산을 공유한다. 다른 계정, 미검증 피어와 다른 primary 호스트로의 변경은 허용하지 않는다. 최초 로그인·호스트 선택은 Society에서 수행한다.
Files 화면은 선택 파일을 받는 동안 다운로드 상태를 표시한다. 호스트 버전 변경 등의 실패는 재선택 안내로 표시하고, 파일 공개가 끝나기 전 외부 뷰어를 열지 않는다. `Society.Gui`는 목록만 있는 파일의 대기·실패·재요청·완료 후 열기를 검사한다.

## 회귀 검사 환경

CTest는 로그인 셸에서 상속한 `DYLD_*` 라이브러리 경로를 비워 빌드가 연결한 SDK와 LVRS를 검증한다. 이전 설치본이 새 SDK나 QML 모듈을 덮어쓰지 않게 한다. 선택 다운로드 검사는 호스트 업로드 승인 완료 후의 캐시 무효화와 승인 전 로컬 변경 보존을 구분한다.

## 계정 기반 데스크톱 복제의 검증 범위

`Society.DesktopPrivateNetwork`는 합성 계정과 임시 컨테이너로 두 대와 세 대의 최초 파일 병합, 계정 관리형 중계 자동 발견, LAN과 중계의 동시 사용 및 중계 중단 후 LAN 전송을 검사한다. iiWebServer 호스팅 검사는 세션에 등록된 기기 ID의 위장과 기기 인증이 없는 중계로의 격하를 거부하는지 검사한다. macOS 빌드는 선택한 iiNetwork와 iiJson을 앱·데몬 번들에 우선 배치하고 선택한 바이너리와 일치하는지 검사한다. 이 검사는 실제 인터넷 회선이나 설치된 앱의 배포를 증명하지 않는다.

같은 격리 테스트는 계정 서비스의 일시적인 503 응답 후 재시도, 중계 주소의 추가·변경·해제, 일시 중지와 로그아웃 시 탐색 중단, 세 기기의 연결 도중 중계 주소를 교체한 뒤 LAN과 원격 복제가 계속되는지도 확인한다. `Society.ClientOnlyNetwork`는 기존 클라이언트 전용 동작을 검사한다.

클라이언트 전용 기기는 기존 페어링 증명에 중계 주소가 없더라도 로그인된 계정을 온라인으로 확인한 후 관리형 중계를 다시 탐색한다. 실행 중지나 OS 백그라운드 허가 만료 시 탐색을 멈추고 전경 복귀 시 재개한다. `Society.ClientManagedRelayDiscovery`는 로그인 전후의 탐색, 주소 갱신과 실행 수명 주기를 검사한다. `Society.DesktopPrivateNetwork`는 LAN 안내가 없는 합성 클라이언트가 계정으로 등록된 호스트를 찾아 중계를 통해 700,123바이트 파일을 내려받고 내용이 일치하는지도 확인한다.

관리형 중계의 계정 검증이 일시적으로 실패하면 인증되지 않은 연결을 허용하지 않고 점차 늘어나는 간격으로 다시 연결한다. 같은 오류는 취소되거나 무효인 세션도 나타내므로 사용자가 로그아웃하거나 연결을 중지할 때까지 재검증을 시도하며, 유효한 계정·기기로 확인된 후에만 접근한다. `Society.ManagedRelayAuthRecovery`는 LAN 안내 없이 두 개의 임시 컨테이너와 합성 계정으로 호스트와 클라이언트의 자동 복구 및 파일 다운로드를 검사한다. 이 검사는 실제 인터넷망이나 설치된 앱의 검증이 아니다.

첫 호스트 등록은 현재 네트워크 소유자가 제공하는 컨테이너와 유효한 선택 경로가 일치할 때만 수행한다. 현재 선택이 없을 때 기억된 컨테이너를 사용하는 소유자는 동일한 기억 경로를 등록 후보로 사용할 수 있다. 선택 경로가 비어 있으면 SDK의 기본 컨테이너 열기를 호출하지 않는다. `Society.AccountRegistrationIsolation`은 별도 임시 컨테이너의 유지관리 부작용을 이용해 이 경계를 검사한다. 관련 CTest는 기본 컨테이너 환경 변수를 비우고 저장소 설정과 공유 루트를 시험 전용 경로로 제한하며, `Society.NetworkFixtureIsolation`은 생성된 시험 설정을 검사한다.

2026-12-15 macOS에서 앱·데몬 빌드와 위 사설 네트워크 및 웹서버 회귀는 통과했다. 전체 대상 빌드는 기존 `native_thumbnail_binding.cpp`와 `storage_main_view.cpp`가 현재 iiJson과 iiSDKCore의 서로 다른 값 형식을 섞어 컴파일하지 못했다. iiSocietyHelper의 `application_storage`와 `Sync.Controller`에도 현재 컨테이너의 메타데이터 전용 저장과 과거 저널·RAW 기록 기대가 일치하지 않는 실패가 남았다. `Sync.Synchronizer` 전체 실행에서 시간 초과된 네 사례는 각 사례를 기존 제한 그대로 재실행하여 통과했으나 전체 실행의 통과로 합산하지 않는다.

---
수정: Codex (GPT-6) · 2026-12-15 01:37 KST · 계정 기반 데스크톱 병합과 LAN·인터넷 중계 동기화 계약을 기록
수정: Codex (GPT-6) · 2026-12-15 02:20 KST · 중계 재탐색과 클라이언트 전용 회귀 범위를 기록
수정: Codex (GPT-6) · 2026-12-15 03:37 KST · 클라이언트 중계 탐색과 호스트 등록 격리 검증을 기록
수정: Codex (GPT-6) · 2026-12-15 04:19 KST · 계정 확인 장애 후 중계 자동 복구와 검증 범위를 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-15T01:37:37+09:00 | 계정 기반 데스크톱 병합과 LAN·인터넷 중계 동기화 계약을 기록.
- 변경: Codex | 2026-12-15T02:20:44+09:00 | 중계 장애 복구와 주소 변경의 격리 테스트를 기록.
- 변경: Codex | 2026-12-15T03:37:06+09:00 | 클라이언트 중계 탐색과 호스트 등록·시험 환경 격리를 기록.
- 변경: Codex | 2026-12-15T04:19:37+09:00 | 계정 확인 실패 후 자동 재검증과 격리 복구 시험을 기록.
