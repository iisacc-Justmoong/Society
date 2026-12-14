# Windows 배포와 라이선스 검증 설계

이 문서는 2026-12-10 17:12 KST 사용자 결정(사업 전략 담당이 전달)에 따른 Windows 배포 구조를 설계한다. 설계 문서이며 코드는 바꾸지 않았다. [Society 1.0 완성 계획](Society-1.0-Plan.md) 4항의 "Windows 배포 범위" 질문에 대한 답이다. 현재 구현을 근거로 삼은 부분과 아직 정하지 않은 제안을 구분해 적고, 공개 문서로 확인하지 못한 것은 `확인 필요`로 표시한다.

## 2026-12-14 현재 상태

아래의 2026-12-10 설계·제안은 당시의 이력이다. 현재 작업 범위는 [Windows Store 연결과 직접 관리 경계](AppsMainWindow.md#2026-12-14-windows-store-연결과-직접-관리-경계)를 따른다. Store 경로와는 별도로 Society가 Windows 제품 디렉터리의 설치·증분 업데이트를 직접 관리해야 하며, 그 제공자는 아직 구현되지 않았다.

Partner Center에서 Society, Congregation, Dreamscapes 세 제품은 모두 미제출로 확인했다. Society 제출 초안의 가격 0, 공개·검색 가능과 인증 후 수동 게시를 저장하고 재조회했다. 두 제품의 초안은 검색 제외·직접 링크만 허용으로 이미 설정되어 있었고 유효한 가격 스케줄은 아직 필요하다. 확인된 패키지 패밀리는 Congregation `iisacc.com.Congregation_y6p2zgw9ndvp8`, Dreamscapes `iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8`, Society `iisacc.com.Societybyiisacc_y6p2zgw9ndvp8`이다. 예약된 식별자는 인증·게시나 실제 설치를 증명하지 않는다.

Store의 검색 제외와 직접 링크 방식은 링크를 아는 사람의 앱 획득을 막지 않는다. Congregation은 무료이며 Dreamscapes의 체험판 설치 예외가 적용된다. 그 외 제품에 대한 계정 기반 설치 권한은 아직 연결되지 않았다. Windows Dreamscapes 라이선스 브로커는 확인된 PFN `iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8`을 사용한다. 실제 Store 패키지와 파이프의 실기기 검증은 남았다.

## 1. 확정된 구조와 판매 조건

사용자가 정한 구조는 다음과 같다. 이 절은 설계가 아니라 전제이다.

- Society는 Microsoft Store에 무료·공개로 설치한다.
- 다른 iisacc 앱(Congregation, Dreamscapes 등)은 Microsoft Store에서 비공개로 둔다.
- Society 앱 허브에서 설치를 누르면 비공개 Store 앱이 설치된다.
- 설치하려면 라이선스를 보유해야 한다.
- 라이선스 검증은 Society 데스크톱 앱과 iisacc.com 웹서버의 통신으로 한다.

판매 조건은 2026-12-10 사용자 결정을 따른다.

- 일시불 $200은 1.x의 모든 플랫폼을 포함한다.
- 연 $100은 Paddle 자동 갱신이다. 만료 후에는 판과 관계없이 제한 모드이다(사용자 결정 2026-12-10 18:16·18:17, 11.2). 앞 판의 "만료 후에는 그 시점에 보유한 버전이 계속 동작한다"는 이 결정으로 대체되었다.
- 체험판은 30일이다.
- Windows도 사이트(Paddle)에서 구매하고 그 키를 Store 빌드에서도 쓴다.
- iisacc 앱은 오프라인 동작을 지향한다.

2026-12-10 17:17~17:19 사용자 결정과 Dreamscapes 담당의 참고 정보를 더한다.

- 라이선스 검증은 Society 데몬이 iisacc.com 웹서버와 비동기로 한다. 앱 실행과 생성 작업은 검증 응답을 기다리며 막히지 않는다.
- 오프라인 유예는 7일이다. 마지막 검증 성공 뒤 7일 동안 재검증이 없으면 키가 동작하지 않는다.
- 환불이나 폐기는 다음 검증 때 반영한다.
- Dreamscapes 30일 체험판은 앱 안에 있고 Paddle에는 체험 기간이 없다.
- 일시불($200)과 연 라이선스 모두 1.x만 포함한다. 일시불은 macOS·Windows·Linux·Store판 전부에서 1.x를 쓴다. 연 라이선스가 만료되면 판과 관계없이 제한 모드이다(사용자 결정 2026-12-10 18:16·18:17). 평생 $200 키는 1.x 빌드에서만 유효하고 2.x에서는 무효이다.
- Paddle 가격의 `custom_data`(`license_type`, `license_scope`, `after_expiry`, `platforms`)는 영업 담당의 Paddle 카탈로그 계획 10절에 있고, 이 문서의 API와 브로커 상태가 그대로 쓴다.
- 결정 기록부는 "연 $100은 1년 동안 최신 버전"이라고 적고 있어 "연 라이선스는 1.x만"과 다르다. 기록부 갱신은 COO 몫이다.

사용자 결정 2026-12-10 17:17(환불)과 17:25를 더한다.

- 30일 체험이 끝난 뒤 iisacc 자체 환불은 없다. Paddle 환불 정책과 법정 의무 환불만 따른다. 고지 문구는 "Refunds are handled in accordance with Paddle's refund policy."이다.
- 키 폐기는 환불이나 지불 거절로 대금이 돌아간 경우에만 한다. 연 라이선스 자동 갱신을 해지하면 폐기가 아니라 만료로 처리한다(COO 답변 2026-12-10 17:51, 결정 기록부 17:25~17:50 절). 결정 기록부 17:19 절의 "환불·해지 웹훅" 표현에 대한 미결은 이 답변으로 닫는다.
- Congregation 1.0은 무료이므로 체험판 대상이 아니다.
- (1) Store 등록은 공개로 하되 검색에서 빼고 직접 링크로만 연다. 실제 차단은 앱 실행 시 라이선스로 판정한다.
- (2) Dreamscapes는 30일 체험판 때문에 라이선스가 없어도 설치를 허용한다(체험판 예외).
- (3) Store판에서 연 라이선스가 만료된 뒤 나온 1.x 빌드는 막는다(11절).
- (4) 시계 되돌림 감지는 엄격하게 한다. 시계가 틀리면 온라인 검증을 마칠 때까지 차단한다(6.4).

사용자 결정 2026-12-10 17:47~17:50과 Dreamscapes 관리자 회신(2026-12-10 오후)을 더한다.

- 17:47: Windows Store판에서 연 라이선스가 만료되면 제한 모드로 바꾸고 갱신을 유도한다. 안 E(릴리스별 보관 사본)와 안 F는 채택되지 않았다(11절).
- 17:48(비즈니스 전략가 해석): 17:47은 Windows Store판에만 적용된다. macOS·Linux·사이트 직접 설치판은 17:07대로 만료 시점 버전을 계속 쓰고, 그 뒤의 새 빌드만 막는다. 플랫폼별 조건 차이는 공개 문구에 밝히며 문구는 웹서비스 경험 관리자 담당이다.
- 17:48(Dreamscapes 관리자 정리, 18:16·18:17 결정으로 대체됨): 직접 설치판은 만료돼도 앱 버전이 `locked_version` 이하이면 전체 기능을 유지하고, 넘는 1.x 빌드는 제한 모드와 갱신 안내로 간다. 허브는 이 판들에서 `locked_version`을 넘는 업데이트를 자동 설치하지 않는다.
- 17:48(Dreamscapes 관리자 전달): 1.0 전에 사용자 작업물을 AppData 밖에 두고 1.x 파일 호환을 약속한다. 담당은 Dreamscapes 관리자이다.
- 17:50 최종: 제한 모드는 기존 프로젝트를 열고 보는 것만 허용하고 생성·편집·내보내기를 모두 막는다. 적용 대상은 7일 재검증 실패, 폐기, 체험판 종료, Windows Store판 연 만료이다. 재검증이나 갱신에 성공하면 즉시 복구된다(6.9).

사용자 결정 2026-12-10 18:16·18:17(COO 전달)을 더한다.

- `expired_version_locked` 상태를 없앤다.
- 연 $100 라이선스가 만료되면 직접 설치판(macOS·Linux·사이트)도 Store판과 똑같이 제한 모드로 판정한다. 17:50의 제한 모드 적용 대상에 "직접 설치판 연 만료"가 더해진다.
- 평생 $200 키는 1.x 빌드에서만 유효하고 2.x에서는 무효이다.
- 이 결정은 17:07의 "만료 시 그 시점 버전 계속 사용"과 17:48의 직접 설치판 `locked_version` 처리를 대체한다.
- 계약 명칭은 웹서비스 경험 관리자에게 제안했고 아직 확정되지 않았다. 웹서비스 경험 관리자가 2026-12-10 18:19에 명칭을 확정했다. 서버 반영은 진행 중인 Rails 운영 배포가 끝난 뒤에 한다. 이 문서에서 이 계약 값 변경은 `확정, 서버 배포 대기`로 표시한다.

결정 기록부의 기존 사실도 전제로 둔다. MSIX는 Store가 다시 서명하므로 코드 서명 인증서가 필요 없다. Store 정책 10.8은 PC 비게임 앱의 Paddle 제3자 결제를 허용하며, Partner Center 신고·결제 시점 공개·목록 메타데이터의 가격 표기가 조건이다. 최초 제출 기한은 12-21이며 늦어도 12-24이다. 라이선스 가격 구조는 연 $100이 최신 버전 1년이고 구독 단독 판매는 금지이며 일시불 $200이 함께 있어야 한다는 결정을 따른다.

## 2. 현재 코드와 서버가 이미 가진 것

설계의 기반은 새로 만들지 않고 아래를 재사용하는 것이다.

### 2.1 앱 허브와 배포 목록

`EnvironmentAppsModel`은 배포 플랫폼(WindowsStore, MacOSArm64, Other)별 목록을 읽는다. `resources/distribution/windows-store.json`에는 Dreamscapes(9NXV9RQDVLQ5)와 Congregation(9N5QVRW92QQT)이 `published: false`로 있다. Society 자신의 항목은 없다. macOS 목록은 pkg 주소, SHA-256, 크기, 최소 시스템 버전을 가지며 `AppsMainApplication`이 이를 직접 설치한다. Store 전용 항목은 현재 "네이티브 Store 설치 제공자가 생길 때까지" 설치 동작을 비활성으로 보인다. 설치된 앱 탐지(`installedPath()`)와 업데이트 대상(`ProductUpdateTargets`)은 macOS의 `.app` 경로 기준이다.

### 2.2 로컬 라이선스 브로커 `local-license-v2`

Society 데몬의 `LocalLicenseBroker`는 유닉스 소켓 `~/.iisacc-society-ipc-v1/broker.sock`으로 앱의 허가 요청을 받는다. 디렉터리 0700, 소켓 0600이며 연결 상대의 UID를 확인한다. 프레임은 4바이트 길이와 JSON(최대 4096바이트)이다. 요청은 productId, appId, requestId(UUIDv4), deviceId, operation이다. deviceId가 Society 계정의 기기 ID와 다르면 `society_account_required`로 거절한다. 응답은 `{requestId, localToken, code}`이며 `localToken`은 서버가 서명한 24시간 이내 허가이다. 소비 앱이 서명을 직접 검증하고, 시작 시 확인한 허가를 그 실행 동안 유지한다. 실행 중 데몬이 끝나거나 토큰이 만료되어도 편집을 끊지 않으며 다음 실행에 유효한 허가가 필요하다. `update` 작업은 서버 `accountUpdates`로 전달된다. 브로커는 Unix 전용이다. Windows에는 이름 있는 파이프 어댑터가 없으며 `App/Shared/WindowsPipePeer.h`(파이프 상대 프로세스 ID와 이미지 경로 확인)와 그 컴파일 시험이 기반으로 있다.

### 2.3 서버의 두 가지 라이선스 산출물

iisacc.com 서버(`docs/ACCOUNT_LICENSES.md`)와 SDK(iiLicenseManager 0.3.1)에는 성격이 다른 두 산출물이 있다.

- 영구 설치 인증서: `POST /api/account/license/activate`가 Ed25519 서명 JWS를 발급한다. 만료·갱신·하트비트·유예가 없고 이후 실행은 로컬 서명 검사만 한다. 키 `IIL1_…`는 계정 권한(entitlement)에 묶이고, 설치 슬롯은 기본 3개(1~20)이다. 계정 모드에서는 인증된 앱 세션과 기기 ID로 키 입력 없이 발급한다. 이메일과 키를 직접 쓰는 수동 모드도 있다. 환불·폐기는 이후 신규 활성화만 막고 이미 발급된 인증서는 지우지 않는 것이 서버의 명시 정책이다.
- 계정 서명 허가 토큰: `accountLicenses`가 계정·기기·제품·만료를 서명한 인벤토리 토큰을 준다. 기본 수명 24시간이며 세션 만료와 제품 만료 중 빠른 것으로 제한된다. 브로커의 `localToken`과 Society의 `ensureLicenses()`가 이 계열이다.

SDK에는 30일 `TrialManager`가 있다. 제품·메이저 버전별로 로컬에서 한 번만 시작하고, OS 보안 저장소(macOS와 Windows 지원)에 기록하며, 시스템 시계가 마지막 관찰 시각보다 뒤로 가면 `clock_rollback`으로 허가를 거절한다. 계정 동기화는 같은 계정·제품·버전에서 이전 만료를 뒤로 늘리지 않는다.

두 산출물 중 Congregation과 Dreamscapes 1.0이 실제로 어느 쪽을 실행 판정에 쓰는지는 이 조사에서 확인하지 못했다. Society 문서는 브로커 토큰을, SDK 문서는 영구 인증서를 기술한다. `[확인 필요: Congregation·Dreamscapes 담당의 현재 실행 판정 경로]` 사용자의 7일 유예 결정(5.1)은 영구 인증서의 "만료·유예 없음" 정책과 맞지 않으므로, 이 문서는 서명된 검증 응답과 데몬 상태(5·6절)를 실행 판정의 근거로 제안한다.

## 3. 비공개 Store 앱 배포가 실제로 가능한가

Microsoft Learn 공개 문서로 확인한 결과이다. 출처는 10절에 있다.

### 3.1 비공개 대상(Private audience) — 가능하나 이 구조에는 맞지 않는다

Partner Center의 "비공개 대상"은 목록과 다운로드를 알려 둔 사용자 그룹에만 보인다. 그룹은 개인 Microsoft 계정의 이메일 주소로 정의하며 최대 10,000개이다. 직장·학교(Microsoft Entra) 계정은 쓸 수 없다. 그룹 구성원이 아닌 사람은 직접 주소를 입력해도 목록을 볼 수 없다. 사용자가 이미 받은 뒤 그룹에서 빠지면 계속 쓸 수 있고 업데이트만 못 받는다. 설계상 문제는 세 가지이다.

- 구매자의 Microsoft 계정 이메일을 우리가 알아야 한다. iisacc 계정 이메일과 다를 수 있다.
- 그룹 편집이 Partner Center 수동 작업이다. 이를 자동화하는 공개 API가 있는지 확인하지 못했다. `[확인 필요: 알려 둔 사용자 그룹을 프로그램으로 갱신하는 Partner Center API]`
- 한 번 공개 대상으로 제출한 제품은 이후 제출에서 비공개 대상으로 바꿀 수 없다. 반대(비공개에서 공개로)는 가능하다.

따라서 구매 즉시 자동 설치라는 흐름에는 쓰기 어렵다. 베타 시험 용도로는 적합하다.

### 3.2 공개 대상 + "Store에서 찾을 수 없음" + 직접 링크만 — 가능

"이 제품은 사용 가능하지만 Store에서 발견되지 않음"을 고르고 취득 방식을 "직접 링크만"으로 하면 검색·둘러보기·추천에 나타나지 않고, 링크를 가진 사람은 Windows 10·11에서 받을 수 있다. 문서는 이것이 접근 통제가 아니라고 명시한다. 링크를 아는 사람은 목록을 보고 설치할 수 있으며 외부 도구가 링크를 찾을 수도 있다. 즉 Store 단계의 설치 차단은 되지 않는다. 이 구조에서 실제 문지기는 앱 실행 시점의 라이선스·체험판 판정이다. 설치만으로는 권리를 얻지 못하므로 위험은 제한된다. 사용자 결정의 "비공개"는 "검색에 나오지 않고 허브로만 안내한다"로 해석하는 것이 현실적이다.

### 3.3 `ms-windows-store://pdp/?ProductId=` 링크 — 가능

Store 앱을 제품 상세 페이지로 여는 URI이며 `Launcher.LaunchUriAsync`로 호출한다. Product ID 방식이 권장이고 PFN·AppId 방식은 폐기 예정이다. `mode=mini`(작은 대화상자)는 2026년 2월부터 지원이 끝나 일반 전체 페이지로 열린다. 이 링크는 상세 페이지를 열 뿐이며 사용자가 직접 받기를 눌러야 한다. 숨김 목록에도 직접 링크로 열린다고 본다. `[확인 필요: 숨김(검색 제외) 제품의 상세 페이지가 이 URI로 열리는 것의 실측]`

### 3.4 StoreContext API — 다른 앱 설치에는 쓸 수 없다

`StoreContext.RequestDownloadAndInstallStorePackagesAsync`는 현재 앱의 DLC 추가 패키지를 받는 메서드이다. 무음 설치(`DownloadAndInstallStorePackagesAsync`)는 제한된 기능(restricted capability)이 필요하다고 문서에 적혀 있다. 별도 앱 Congregation·Dreamscapes를 Society가 설치하는 데 쓸 수 있다는 문서는 찾지 못했다. 설치 대신 Society가 할 수 있는 일은 상세 페이지를 열고 설치 결과를 관찰하는 것이다. `[확인 필요: 제한된 기능 신청으로 타 앱 무음 설치가 허용되는지, 허용되더라도 1.0 일정에 쓸 수 있는지]`

### 3.5 프로모션 코드 — 보조 수단

Partner Center에서 앱별 코드를 주문하면 코드마다 상환 주소가 생긴다. "취득 중지" 설정에서도 코드로는 받을 수 있다. 다만 비게임 앱은 6개월에 단일 사용 코드 1,600개로 제한되고, 공개된 REST API가 없어 수동 주문이다. 자동 발급·허브 연동에는 쓸 수 없고 고객 지원 용도로만 적합하다.

### 3.6 App Installer와 winget — 채택하지 않는다

App Installer(`.appinstaller`)는 Store 밖 배포용 MSIX 사이드로드이며 우리가 서명 인증서를 가져야 한다. 결정 기록부의 "Store 재서명으로 코드 서명 인증서 불필요" 전제에 어긋나고 비용이 든다. `winget install <Store ID> -s msstore`는 Store ID로 설치하지만 숨김 제품에 동작하는지, 모든 PC에 winget이 있는지는 확인하지 못했다. `[확인 필요: 숨김 제품에 대한 winget msstore 설치]`

### 3.7 결론

- Store 안에서 "라이선스 보유자에게만 설치"를 강제하는 방법은 없다. 비공개 대상은 Microsoft 계정 이메일 목록 관리가 필요해 맞지 않는다.
- 현실적인 구성은 공개 대상 + 검색 제외 + 직접 링크이다. 허브가 링크를 열고 라이선스·체험판 판정은 앱과 서버가 한다.
- 허브는 서버가 라이선스 보유를 확인한 뒤에만 설치 버튼을 활성화하고 상세 페이지를 연다. 이것은 편의 장치이며 보안 경계가 아니다.
- 2026-12-10 17:25 사용자 결정 (1)로 공개 대상 + 검색 제외 + 직접 링크가 확정되었다. 공개로 제출하면 나중에 비공개 대상으로 바꿀 수 없다는 제약은 이 결정과 충돌하지 않는다.
- Store 정책이 외부 라이선스가 필요한 숨김 무료 앱을 어떻게 심사하는지는 정책 문서로 확인하지 못했다. 심사 메모에 심사용 키·계정과 라이선스 구조를 쓰는 것이 일반 요령이다. `[확인 필요: 인증 심사 결과, Store 정책 10.8 조건]`

## 4. 앱 허브 설치 흐름(Windows)과 macOS와의 차이

### 4.1 Windows 흐름 제안

1. 사용자가 Society에 로그인한다. Society는 계정 기기 ID를 갖는다.
2. 허브가 제품 상태를 서버에 묻는다(5.3의 `accountAppAccess`). 응답은 5.3의 검증 결과(`decision`)에 `installAllowed`와 Store 정보를 더한 것이다.
3. `installAllowed`가 참이면 "설치" 동작이 켜진다. 거짓이면 사이트 구매 페이지를 연다. 체험판이 앱 안에 있는 Dreamscapes는 라이선스가 없어도 설치할 수 있다(17:25 결정 (2), 체험판 예외). 따라서 Dreamscapes의 `installAllowed`는 라이선스가 없어도 참이다.
4. 설치 동작은 서버 응답의 Store 상세 링크(`ms-windows-store://pdp/?ProductId=…`)를 `LaunchUriAsync`로 연다. Store ID는 `windows-store.json`에 싣지 않고 서버 응답으로 받는 것을 제안한다. 목록에 두면 링크가 빌드에 노출된다. 다만 3.2의 이유로 보안 효과는 작다.
5. 사용자가 Store에서 받기를 누른다. Society는 설치된 패키지를 패키지 패밀리 이름(PFN)으로 관찰해 "설치됨"과 "열기"로 바꾼다. `[확인 필요: Society 실행 환경에서 다른 앱의 설치 여부를 PFN으로 조회하는 Win32 API(GetPackagesByPackageFamily)의 권한]`
6. 업데이트는 Store가 한다. Society는 상세 페이지나 "다운로드 및 업데이트" 페이지(`ms-windows-store://downloadsandupdates`)를 여는 것까지만 한다.

### 4.2 macOS와의 차이

- 설치 주체: macOS는 Society가 `downloads.iisacc.com`의 pkg를 받아 SHA-256과 크기를 검증하고 직접 설치한다. Windows는 Store가 설치하고 Society는 안내·관찰만 한다.
- 증분 업데이트: macOS는 `iiudlt1`/`iiapp1` 델타를 Society가 적용한다. Windows는 Store 업데이트이며 델타 제공자가 없다. [계획 4항](Society-1.0-Plan.md#4-windows-스토어-배포와-앱-내-설치-제공자)의 "앱 내 관리 완료 조건"은 Store 구조에서는 적용되지 않는다. 사용자 결정으로 구조가 정해졌으므로 계획 문서에 이 경계를 적는다.
- 허가 전달: macOS는 `accountUpdates`의 `grant`로 설치 허가와 델타를 받는다. Windows는 허가를 받아도 내려받을 파일이 우리 서버에 없으므로 `check` 응답만 쓴다.
- 설치 탐지: macOS는 `.app` 경로, Windows는 PFN이다. `ProductUpdateTargets`의 번들 ID 계열은 Windows용 PFN 항목을 따로 가진다.
- 차단 강도: macOS는 서버가 파일 자체를 준다(허가 없으면 못 받음). Windows는 3.2의 이유로 설치 자체는 못 막고 실행에서 막는다.

### 4.3 목록 데이터

`windows-store.json`에 Society 자신의 공개 항목을 더하고, 비공개 앱은 `productId`를 서버 응답으로 옮기며 `packageFamilyName`과 `published` 표시만 남기는 것을 제안한다. 스키마 변경은 구현 단계의 일이다.

## 5. 라이선스 검증 흐름과 서버 API 계약 초안

### 5.1 원칙(2026-12-10 17:17~17:19 사용자 결정 반영)

- 권리의 원천은 iisacc.com 서버의 계정 권한(entitlement)이고 Paddle은 결제·갱신·환불 이벤트의 원천이다.
- 검증은 Society 데몬이 iisacc.com과 비동기로 한다. 앱 실행과 생성 작업은 검증 응답을 기다리며 막히지 않는다. 앱은 브로커에서 캐시된 상태를 즉시(네트워크 호출 없이) 받는다.
- 오프라인 유예는 7일이다. 마지막 검증 성공 뒤 7일 동안 재검증이 없으면 키가 동작하지 않는다. 환불·폐기는 다음 검증 때 반영한다.
- 체험판의 시작·만료 판정은 앱 안에서 한다. Society와는 라이선스 상태만 주고받는다(7절).
- 거부·허가 판정은 서버가 서명한 데이터만 근거로 한다. 서명 없는 응답이나 네트워크 오류로 키를 무효화하지 않는다.
- 이 결정은 서버 문서(`ACCOUNT_LICENSES.md`)와 SDK의 "영구 인증서: 만료·유예·하트비트 없음, 환불·폐기는 이후 신규 활성화만 막음" 정책과 충돌한다. 사용자 결정이 우선하므로 영구 인증서는 실행 판정의 근거가 될 수 없고, 서명된 검증 응답(5.3)이 근거이다. 서버 문서와 SDK 정책 개정이 필요하다. `[확인 필요: 인프라·웹서비스 담당과 SDK 담당의 개정, 영구 인증서를 Society 없는 실행에 남길지]`
- 문구 지침: "인터넷이 필요 없다"고 말하지 않는다. 검증·동기화에 네트워크가 쓰이며 최대 7일 오프라인 동작을 보장한다고 쓴다.

### 5.2 구매에서 사용까지

1. 사용자가 사이트에서 Paddle로 구매한다(일시불 $200 또는 연 $100 자동 갱신). Paddle 상품·가격의 `custom_data`는 영업 담당의 `2026-12-10_Dreamscapes_Paddle_카탈로그_결제설정_계획.md` 10절에 있다.
2. 결제 완료 이벤트(`transaction.completed`)에서 가격 ID가 `pri_01m9fgg39k922bwxbasn3f248j`(일시불) 또는 `pri_01m9fgg4ec6mb3rghrn08p3ar7`(연)이고 origin이 `web`이나 `api`이면 서버가 권한 행을 1개 만든다. 가격의 `custom_data`(`license_type`, `license_scope`, `after_expiry`, `platforms`)를 `license` 객체에 복사한다. `subscription.created`는 이중 발급을 막기 위해 발급에 쓰지 않고 `subscription_id` 연결에만 쓴다. 갱신은 origin이 `subscription_recurring`인 `transaction.completed`로 `paid_through`를 `billing_period.ends_at`까지 연장한다. 웹훅 수신과 재검증 API 구현은 웹서비스 경험 관리자 단독 담당이다.
3. 사용자가 Society에 로그인한다. 데몬이 최초 검증을 시작하고 상태가 `verified`가 된다.
4. Store에서 앱을 설치하고 연다. 앱은 브로커에서 라이선스 상태를 받는다. "같은 키를 Store판에서도 쓴다"는 결정은 키가 계정 권한에 묶여 있으므로 로그인한 계정으로 충족된다. 키를 직접 입력하는 경로는 키를 계정에 연결하는 일회성 호출 뒤 같은 검증으로 합류한다. `[확인 필요: 키 직접 입력 경로의 필요 여부]`

Paddle 웹훅과 폐기·만료의 관계(COO 답변 2026-12-10 17:51)는 다음과 같다.

- 환불이나 지불 거절로 대금이 돌아간 경우에만 키를 폐기(`revoked`)한다.
- 연 라이선스 자동 갱신 해지(`subscription.canceled`)는 폐기가 아니라 만료이다. 만료되면 직접 설치판과 Store판 모두 제한 모드(`annual_expired`, 확정, 서버 배포 대기)이다(사용자 결정 2026-12-10 18:16·18:17).
- 웹훅 수신과 권한 반영은 웹서비스 경험 관리자 단독 담당이다.

### 5.3 재검증 API(웹서비스 경험 관리자 계약 정본)

재검증 API는 웹서비스 경험 관리자가 2026-12-10 18:03 KST에 확정하고 구현한 계약(커밋 `9c1528d`, Amplify 배포 대기)을 정본으로 삼는다. 이 계약은 웹서비스 계약 문서 `/Volumes/Workspace/Journal/WebUX/2026-12-10-dreamscapes-checkout-design.md` 7절과 영업 및 거래 관리자 사양(`/Volumes/Workspace/Docs/Sales/2026-12-10_Dreamscapes_라이선스_Paddle웹훅_재검증_사양.md` 8절)을 하나로 합친 것이다. 아래는 그 계약을 데몬 쪽에서 요약한 것이며, 구현 근거는 `backend/app/services/dreamscapes/verify_service.rb`와 `src/lib/server/http/license-verify.ts`이다.

#### 5.3.1 경로와 인증

- 경로: `POST https://iisacc.com/api/account/license/verify`. 기존 `activate`·`validate`와 같은 이름 공간이다.
- 인증: 기존 `activate`와 같은 앱 세션 방식이다(세션 쿠키, 본문 `sessionId`, `device{id, type, appId}`). 검증 요청에 라이선스 키를 싣지 않는다. 키를 직접 입력하는 경로는 키를 계정에 연결하는 별도 일회성 호출로 처리하고, 검증은 이 엔드포인트 하나로 합친다.
- 호출 주체는 Society 데몬이다. 앱은 서버를 직접 부르지 않고 브로커(6.7)로 데몬 상태를 읽는다.
- 요청 본문 상한은 4096바이트이다.
- Windows 설치 시 검증도 같은 API를 쓴다. 허브가 설치를 누를 때 데몬이 이 경로를 호출하고 응답의 `accountAppAccess.installAllowed`를 읽는다. 설치 전용 API는 따로 만들지 않는다.

#### 5.3.2 요청과 응답

요청:

```text
{ "productId": "dreamscapes",
  "device": { "id": "<device id>", "type": "<device type>", "appId": "society" },
  "sessionId": "<앱 세션 ID>",
  "installationId": "<32 base64url, 선택>",
  "platform": "macos" | "windows" | "linux",
  "edition": "store" | "direct",
  "appVersion": "1.0.0",
  "nonce": "<base64url 16~128자>" }
```

- 필수: `productId`(`dreamscapes`), `device{id, type, appId}`, `sessionId`, `platform`(`macos`, `windows`, `linux`), `edition`(`store`, `direct`), `appVersion`(주.부.수), `nonce`(base64url 16~128자).
- 선택: `installationId`.
- `edition: store`는 `platform: windows`일 때만 받는다. 그 밖의 조합은 400이다.
- 앞 판의 `platform: store`는 `platform: windows`와 `edition: store`로 나뉘었다. `appVersion`은 선택에서 필수로 바뀌었다.
- `sessionId`는 8~128자 base64url, `installationId`는 32자 base64url 형식이다(서버 검증 규칙).

응답 봉투(HTTP 본문):

```text
{ "verification": "<compact JWS>",
  "decision": "licensed" | "expired" | "revoked" | "not_owned" | "platform_not_covered" }
```

JWS 헤더는 `{ "alg": "EdDSA", "kid": "<ACCOUNT_LICENSE_SIGNING_KEY_ID>", "typ": "IISACC-LICENSE-VERIFY" }`이다. 활성화 증서와 같은 Ed25519 키를 쓰고 `typ`만 달리해 증서와 검증 응답을 바꿔 쓰지 못하게 한다. JWS 페이로드:

```text
{ "v": 2, "iss": "https://iisacc.com", "aud": "society",
  "productId": "dreamscapes", "deviceId": "…", "installationId": "…" | null,
  "sessionId": "…", "nonce": "<요청 nonce 그대로>",
  "edition": "store" | "direct", "appVersion": "1.0.0",
  "decision": "licensed" | "expired" | "revoked" | "not_owned" | "platform_not_covered",
  "restrictedReason": "none" | "annual_expired" | "major_not_covered" | "revoked" | "not_owned",
  "license": {
    "status": "active" | "expired" | "revoked" | null,
    "status_reason": "refund" | "chargeback" | "subscription_canceled" | "paid_through_elapsed" | null,
    "license_type": "one_time" | "annual" | null,
    "license_scope": "1.x",
    "paid_through": "<RFC 3339>" | null },
  "accountAppAccess": { "installAllowed": true,
    "store": { "productId": "9NXV9RQDVLQ5", "packageFamilyName": "<PFN>" } | null },
  "serverTime": "<RFC 3339>", "verifiedAt": "<RFC 3339>",
  "refreshAfter": "<verifiedAt + 24h>", "validUntil": "<verifiedAt + 7d>" }
```

- 판정 근거는 서명된 JWS뿐이다. 봉투의 평문 `decision`은 요약이며 데몬은 이를 판정에 쓰지 않는다(웹서비스 경험 관리자 확인). 데몬은 JWS 서명, `kid`, `typ`, `iss`, `aud`, `productId`, `deviceId`, `sessionId`, 요청 `nonce`를 확인한 뒤에만 응답을 받아들인다. 응답의 `edition`과 `appVersion`이 요청과 같은지도 확인한다.
- 확정, 서버 배포 대기(웹서비스 경험 관리자 2026-12-10 18:19): 위 봉투와 페이로드는 18:19에 확정된 값이다. `decision`의 `expired_version_locked`는 `expired`로 바뀌고, `store_annual_expired`·`version_above_locked`는 없어진다. `license`에서 `locked_version`, `locked_version_released_at`, `platform_locked_version`, `version_cutoff`와 `after_expiry`의 `keep_version_at_expiry` 값이 빠진다. 요청의 `edition`과 `appVersion`은 그대로 둔다. 서명, `refreshAfter`(+24시간), `validUntil`(+7일), 오류 코드, 폐기 기준은 바뀌지 않는다.
- `decision` 값: `licensed`(사용 가능, 범위는 `license_scope` 안), `expired`(연 라이선스 만료, 판과 관계없이 제한 모드), `revoked`(환불·차지백으로 완전 폐기), `not_owned`(권한 없음), `platform_not_covered`(요청 플랫폼이 라이선스 `platforms`에 없음).
- `restrictedReason` 매핑(서버가 서명 페이로드에 넣는다, 확정, 서버 배포 대기):
  - `none`: 제한 없음. `licensed`이고 앱 주 버전이 `license_scope` 안일 때이다.
  - `annual_expired`: 연 라이선스 만료(`decision: expired`). `edition`과 무관하게 붙는다.
  - `major_not_covered`: `appVersion`의 주 버전이 `license_scope` 밖일 때이다. 예로 평생 $200 키(`license_scope: "1.x"`)로 2.x 빌드를 쓰는 경우이다.
  - `revoked`: 환불·지불 거절로 폐기.
  - `not_owned`: `not_owned`와 `platform_not_covered`는 둘 다 `not_owned`이다.
  - `grace_exhausted`와 `clock_suspect`는 서버가 만들지 않고 데몬이 판정한다(6.7, 6.9).
  - 알 수 없는 `decision`이나 `restrictedReason` 값은 앱과 데몬이 제한하는 쪽으로 다룬다.
- 버전·범위 필드(확정, 서버 배포 대기):
  - `license_scope`는 주 버전 범위를 나타내는 값으로 남긴다(예: `"1.x"`). 2.x 차단(`major_not_covered`)은 `license_scope`와 `appVersion`의 주 버전을 비교해 판정한다(Dreamscapes 관리자와 명칭 일치).
  - 응답에서 빠지는 필드: `license.locked_version`, `locked_version_released_at`, `platform_locked_version`, `version_cutoff`, `after_expiry`의 `keep_version_at_expiry` 값. 이 필드들은 판정에서 빠진다.
  - `DREAMSCAPES_RELEASED_AT_POLICY`는 판정에서 제거된다. `released_at`은 다운로드 목록 표시용으로만 남긴다.
- `validUntil = verifiedAt + 7일`은 유예 한도이고 서버가 서명한다. 7일 유예는 마지막으로 성공한 검증의 `serverTime`·`verifiedAt`부터 센다.
- `refreshAfter = verifiedAt + 24시간`은 다음 정기 검증 권고 시각이다.
- `accountAppAccess.installAllowed`는 체험판 예외로 항상 참이다(사용자 17:25 결정 (2)).
- 호출 한도는 기기·제품별로 분당 6회, 시간당 30회이며 고정 창 방식이다. 하루 한 번 정기 검증과 5분~6시간 재시도, "지금 재검증"(6.11)은 이 안에 들어간다.
- 계약 반영: 커밋 `9c1528d`의 계약에는 `locked_version` 필수와 서명 페이로드의 `restrictedReason`이 들어갔다. 18:16·18:17 사용자 결정과 18:19 명칭 확정으로 `locked_version` 계열 필드는 응답에서 빠지고, 사유 값은 `annual_expired`·`major_not_covered`로 바뀐다.
- 응답 크기는 최대 형태에서 JWS 약 1,429바이트, HTTP 본문 약 1,484바이트로 브로커 프레임 상한 4096바이트 안에 들어간다(웹서비스 계약 7.5의 측정).

#### 5.3.3 영업 사양·앞 판과의 차이

- 영업 사양의 `status`는 `decision`으로, `next_check_by`는 `validUntil`로, `revalidate_after_seconds`(초 간격)는 절대 시각 `refreshAfter`로, `period_end`는 `paid_through`로 합쳤다. 영업 사양의 `version_cutoff`는 커밋 `9c1528d` 계약에서 만료 시각(`paid_through`)을 담는 안내 필드였으나, 18:19 확정으로 응답에서 빠진다.
- 영업 사양의 요청 `license_key`는 검증 요청에서 빠졌다. 키는 계정 연결 호출에서만 쓴다.
- 이 문서 앞 판의 snake_case 통합안(`status`, `next_check_by`)은 이 정본으로 대체한다.
- `license`에는 Paddle `custom_data`의 `platforms`가 없다. `platform_not_covered` 판정은 서버가 하고 결과만 `decision`으로 준다. 데몬은 `platforms`를 따로 알 필요가 없다.
- `clock_suspect`와 `grace_exhausted`는 서버 API가 만들지 않는다. 데몬이 로컬에서 계산하며 브로커 응답(6.7)의 `status`에만 실린다.
- 앞 판 요청의 `platform: "store"`는 확정 계약에서 `platform`과 `edition`으로 나뉘었다.
- 18:19 확정: `decision`의 `expired_version_locked`는 `expired`, `restrictedReason`의 `store_annual_expired`·`version_above_locked`는 `annual_expired`·`major_not_covered`로 바뀐다(서버 배포 대기).

#### 5.3.4 상태 코드

- 400 `INVALID_REQUEST`: 본문 형식 오류, 본문 4096바이트 초과, 허용되지 않은 `Origin`(네이티브 데몬은 `Origin`을 보내지 않는다). 데몬 결함으로 기록하고 재시도하지 않는다.
- 401 `unauthenticated`: 앱 세션 없음·만료. `lastFailure: "session"`으로 표시하고 7일 유예 시계는 계속 흐른다. 사용자에게 재로그인을 안내한다(5.3.5).
- 409 `device_mismatch`: 기기 또는 세션 불일치. 기기 재등록 안내이며 폐기가 아니다.
- 429 `RATE_LIMITED`: `Retry-After`는 60 또는 3600(초)이다. 분 창을 넘으면 60, 시간 창을 넘으면 3600이다. 데몬은 이 값을 따른다.
- 503 `LICENSE_VERIFY_UNAVAILABLE`: 서버·저장소 장애. `Retry-After`는 300(초)이다. 네트워크 오류로 보고 재시도한다.
- 403은 쓰지 않는다. 명시적 거부는 HTTP 200과 서명된 `decision`으로만 온다. 판정 응답 다섯 가지(`licensed`, `expired`, `revoked`, `not_owned`, `platform_not_covered`)는 모두 200이며 서명된다.

#### 5.3.5 세션·키 교체·슬롯에 대한 서버 답과 설계 반영

- 앱 세션: 세션 수명은 30일 고정이다(`backend/app/services/accounts/login_session_service.rb` 9·47행). 쓸 때 `last_seen_at`만 바뀌고 만료는 늘지 않는다. Cognito refresh는 ID 토큰만 갱신한다. 그래서 데몬은 사용자 없이 세션을 연장할 수 없다.
- 재로그인 안내(설계 반영): 세션 만료가 다가오면, 즉 만료 3일 전부터 Society가 재로그인을 안내한다. 401이 오면 Society는 다시 로그인하도록 안내한다. 401 상태에서도 7일 유예 시계는 계속 흐른다. 세션 30일이 유예 7일보다 길므로, 미리 안내를 받고 다시 로그인한 사용자는 유예가 끝나기 전에 재검증할 수 있다.
- 봉투의 평문 `decision`: 서명되지 않은 값이므로 데몬은 무시한다. 서버가 평문 값을 JWS 안의 값과 다르게 보낼 수는 없지만, 중간자가 평문만 바꿀 수 있으므로 규칙으로 못박는다.
- 설치 슬롯: 슬롯 3개 제한은 `activate`에서만 검사한다. `verify`는 슬롯을 검사하지도 세지도 않는다.
- 서명 키 교체: `/Volumes/Workspace/Service/iisacc.com/docs/ACCOUNT_LICENSES.md` 228~243행 절차를 따른다. 새 공개키를 먼저 배포하고 나서 서버의 `kid`를 바꾼다. 데몬은 `kid`별 공개키 집합을 들고 있어야 하며, 모르는 `kid`의 응답은 받아들이지 않고 네트워크 오류처럼 다룬다.
- `locked_version` 계열 필드는 18:19 확정으로 응답에서 빠지므로, 앞 판의 "`null`일 때 문자열 비교" 대비책과 출시 시각 관련 대비책은 쓰지 않는다.

#### 5.3.6 폐기·만료 기준(확정 계약)

- `revoked`는 승인된 전액 환불과 지불 거절(차지백)에만 쓴다. 부분 환불은 기록만 하고 권한을 바꾸지 않는다.
- 즉시 해지와 던닝 뒤 해지는 만료로 처리한다. 해지했더라도 `paid_through`까지는 `licensed`이고, 그 뒤 `expired`가 된다. 검증 응답의 `decision`은 `paid_through`와 현재 시각을 비교해 정한다(지연 만료).
- 던닝(`past_due`) 중에는 `licensed`이다.
- 갱신 거래만 전액 환불되면 `paid_through`를 앞 기간 끝으로 되돌린다.

### 5.4 라이선스 범위와 연 라이선스 만료 규칙

사용자 결정 2026-12-10 18:16·18:17과 명칭 확정(웹서비스 경험 관리자 18:19, 서버 배포 대기)을 반영한다.

- 평생(일시불) $200: `license_scope`가 주 버전 범위(예: `"1.x"`)이다. 앱 `appVersion`의 주 버전이 `license_scope` 안이면 만료 없이 전체 기능이다. 주 버전이 범위 밖이면(예: 2.x) 무효이며 제한 모드(`major_not_covered`)이다.
- 연 $100: 구독이 유효한 동안(`decision: licensed`) 라이선스 범위 안의 빌드를 전체 기능으로 쓴다. 만료되면(`decision: expired`) 직접 설치판(macOS·Linux·사이트)과 Store판 모두 앱 버전과 관계없이 제한 모드(`annual_expired`)로 바꾸고 갱신(Paddle 갱신 링크)을 유도한다.
- 앞 판의 직접 설치판 `locked_version` 비교(17:07, 17:48)는 18:16·18:17 결정으로 대체되었다. `locked_version` 계열 필드는 판정에 쓰지 않는다.
- 판 구분(`edition`: `store`, `direct`)은 요청에 그대로 싣지만, 연 만료 판정에는 쓰지 않는다.
- 알 수 없는 `decision`이나 `restrictedReason` 값은 제한하는 쪽으로 다룬다.
- 2.x는 별도 `major`의 새 상품이다.

### 5.5 `local-license-v2` 브로커와 앱의 연결

macOS 현재 구조는 앱이 데몬 소켓에 요청하고 `localToken`을 받는다. Windows는 같은 프로토콜을 이름 있는 파이프로 옮긴다.

- 파이프 이름: 사용자 SID를 포함한 이름(예: `\\.\pipe\iisacc-society-ipc-v1-<사용자 SID>`). 현재 사용자 SID에만 접근을 허용하는 DACL을 만들고 `PIPE_REJECT_REMOTE_CLIENTS`로 원격 연결을 막는다.
- 상대 확인: `WindowsPipePeer.h`로 클라이언트 프로세스 ID와 이미지 경로를 얻고 같은 사용자인지 확인한다. 패키지 앱이면 호출 프로세스의 패키지 패밀리 이름을 얻어 `appId`와 대조한다. macOS의 `appId`는 요청 문자열이지만 Windows는 PFN으로 더 강하게 묶을 수 있다. `[확인 필요: 두 Store 앱 사이의 이름 있는 파이프 접근 허용 여부(풀 트러스트 데스크톱 앱이면 가능하다고 보지만 실측 필요)]`
- 프레임, 4096바이트 제한, 연결 수 16개, 10초 소켓 제한, 750 ms 시한은 유지한다. 응답에 서명된 검증 응답과 상태를 담으므로 4096바이트 안에 들어가는지 확인한다. `[확인 필요: 응답 크기 실측]`
- 파이프 허용 목록: Windows 브로커는 허용된 패키지 패밀리 이름의 클라이언트만 받는다. 목록에는 Store판 패밀리 이름 하나만 둔다(이름 미정). 보관판은 채택되지 않았으므로 넣지 않는다(11절).
- `LocalLicenseBroker`의 appId 표에 PFN을 추가하고 `ProductUpdateTargets`에 Windows 대상을 추가한다. 코드 변경은 구현 단계의 일이다.
- 응답 필드는 6.7에 정한다.

### 5.6 앱 시작 시 판정 순서

Dreamscapes 관리자가 이 순서를 수용했다. 자세한 앱 측 판정 규칙은 6.8에 있다.

1. 브로커 허가: 앱은 브로커에 상태를 요청한다. 응답은 즉시 온다(6.7). 앱이 서명된 `localToken`을 검증하고 5.4의 빌드 규칙을 적용한다. 허가가 있으면 전체 기능으로 실행한다.
2. 앱 내 체험: 브로커 허가가 없으면 앱 안의 30일 체험판 상태를 앱이 판정한다. 유효하면 남은 일수와 함께 실행한다.
3. 안내: 둘 다 아니면 제한 모드(6.9)와 구매·로그인·갱신 안내를 보인다. 앱은 검증 응답을 기다리며 시작 화면을 막지 않는다.

## 6. Society 데몬의 검증 설계

### 6.1 저장하는 것

제품·계정·기기별로 OS 보안 저장소(기존 iiAccountManager 보안 저장소)에 다음을 둔다. 로그아웃은 이를 지운다(기존 정책과 같다).

- 마지막 성공 응답 원문(서명된 JWS)과 서버가 적은 `verifiedAt`.
- 받은 시점의 로컬 벽시계(`receivedWall`)와 슬립을 포함하는 단조 시계(`receivedMono`)와 부팅 식별자.
- 데몬이 본 벽시계 최고값(`highWater`). 실행 중 최대 5분마다, 정상 종료 때 갱신한다.
- 실패 연속 횟수, 마지막 시도 시각, `suspect` 표시.

### 6.2 상태

- `unverified`: 성공한 검증이 없다. 허가하지 않는다. 최초 요청에는 즉시 응답하고 검증을 시작한다.
- `verified`: 마지막 성공 뒤 24시간 미만이다. 허가한다.
- `grace`: 24시간 이상 7일 미만이며 재검증이 없었다. 허가한다. 남은 시간을 응답에 싣는다.
- `expired`: 7일 이상 재검증이 없었다. 허가하지 않는다. 같은 응답 코드로 재검증 중임을 알린다.
- `revoked`: 서버가 서명으로 거부했다(6.5). 허가하지 않는다.
- `clock_suspect`: 시계 되돌림이 감지되었다(6.4). 허가하지 않는다.

서버 `decision`은 데몬 상태와 별개이다. `expired`는 검증 성공이므로 검증 시각 기준 상태는 `verified`·`grace`이지만, 판과 앱 버전에 관계없이 제한 모드(`annual_expired`)이다(사용자 결정 2026-12-10 18:16·18:17, 5.4, 6.9). 앱 주 버전이 `license_scope` 밖이면 `major_not_covered`로 제한 모드이다. `not_owned`와 `platform_not_covered`는 서명된 거부이므로 데몬 상태를 `revoked`처럼 허가하지 않는 쪽으로 둔다.

앱이 허가로 읽는 상태는 `verified`와 `grace`뿐이다. 계정 세션이 무효가 된 경우(`session_required`)는 상태가 아니라 `lastFailure: "session"` 표시이며, 유예는 마지막 성공 기준으로 계속 흐르고 허가 여부도 그 상태를 따른다. 사용자에게 로그인을 안내한다.

### 6.3 검증 주기와 실패 처리

- 시작: 데몬 시작과 로그인 직후 0~60초의 임의 지연 뒤 한 번 검증한다. 응답을 기다리는 것은 데몬 내부 작업이고 브로커 요청과 분리된다.
- 정기: 마지막 성공 뒤 24시간(`refreshAfter`)에 맞추고 ±1시간 임의 편차를 둔다. `refreshAfter`는 서버 시각 기준 절대 시각이므로 데몬은 받은 시점부터의 경과(단조 경과)로 센다. 서버가 다른 값을 주면 그 값을 따르되, 간격이 1시간보다 짧으면 1시간으로, 6일보다 길면 6일로 제한한다. 서버 호출 한도(기기·제품당 1분 6회, 1시간 30회)를 넘지 않게 하기 위해서이다.
- 사건: 계정 세션이 바뀌거나 갱신될 때, 네트워크가 복구될 때(상태가 24시간을 넘긴 경우), 사용자가 허브에서 새로 고침을 누를 때 즉시 시도한다. 앱의 요청은 검증을 유발하지 않고 상태만 읽는다. 단, 상태가 `unverified`이거나 `refreshAfter`를 넘긴 상태이면 백그라운드 검증을 한 번 예약한다.
- 재시도: 실패하면 5분, 15분, 1시간, 6시간으로 늘리고 6시간을 상한으로 둔다. 각 간격에 ±20%의 임의 편차를 둔다. 유예 마지막 48시간에는 상한을 1시간으로 줄인다. `Retry-After`가 있으면 그것을 따른다.
- 동시 실행 방지: 제품별로 검증 한 건만 진행한다.

실패 종류를 구분한다. 검증 실패 자체는 앱 실행과 생성 작업을 검증 응답을 기다리느라 막지 않는다. 다만 유예가 끝나 `expired`가 되면 제한 모드(6.9)이다.

- 네트워크 오류: DNS·연결·시간 초과, TLS 검증 실패, HTTP 5xx, 429, 503, 서명 없는 응답, 응답 형식 오류. 상태를 바꾸지 않고 유예가 계속 흐르며 재시도한다. TLS 검증 실패와 서명 불일치는 가로채기 가능성이 있으므로 응답을 쓰지 않고 로그에 남긴다. 이 경우에도 키를 무효화하지 않는다.
- 서버의 명시적 거부: HTTP 200이고 서버 서명이 검증된 `decision`이 `revoked`·`not_owned`·`platform_not_covered`인 응답만이다. 계약상 403은 쓰지 않으며, 서명 없는 403·404 응답이 오더라도 명시적 거부가 아니라 네트워크 오류로 본다. 포털이나 프록시가 키를 무효로 만들 수 없게 하기 위해서이다.
- 인증 실패(401 `unauthenticated`): `lastFailure: "session"`으로 표시한다. 폐기가 아니고 유예 계산도 바뀌지 않는다.
- 기기 불일치(409 `device_mismatch`): 기기 재등록을 안내하고 폐기로 보지 않는다.
- 요청 오류(400): 데몬 결함으로 보고 로그에 남기며 재시도하지 않는다. 폐기하지 않는다.
- 429: `Retry-After`를 따르고 유예는 계속 흐른다. 503: 네트워크 오류로 보고 재시도한다.

### 6.4 유예 카운트와 시계 되돌리기

유예는 마지막 성공 검증의 `verifiedAt`에서 `validUntil`(7일)까지이다. 경과는 로컬 시계를 믿지 않고 다음 중 가장 큰 값으로 계산한다. 경과는 줄어들지 않는다.

- 벽시계 경과: 지금의 벽시계에서 `receivedWall`을 뺀 값.
- 단조 경과: 같은 부팅 안에서 슬립을 포함하는 단조 시계의 경과.
- 최고값 경과: `highWater`에서 `receivedWall`을 뺀 값.

시계 되돌림은 지금의 벽시계가 `highWater`보다 5분보다 크게 작을 때 감지한다. 감지하면 상태를 `clock_suspect`로 표시하고 허가하지 않는다. 다음 성공 검증이 서버 시각으로 기준을 다시 세울 때까지 유지한다. 이렇게 하면 시계를 과거로 돌려 유예를 늘릴 수 없다. 앞으로 돌리면 유예가 더 빨리 줄 뿐이다.

한계와 부작용:

- 배터리가 없는 기기처럼 재부팅 때 시계가 크게 틀리는 정당한 경우도 온라인이 되어 검증이 성공할 때까지 허가하지 않는다. 사용자 안내 문구가 필요하다. 2026-12-10 17:25 사용자 결정 (4)로 시계 되돌림 감지는 엄격하게 하기로 정해졌다. 시계가 틀리면 온라인 검증을 마칠 때까지 차단한다.
- 보안 저장소를 지우면 상태가 사라져 `unverified`가 된다. 이는 실패 쪽으로 안전하다(다시 온라인 검증이 필요).
- 보안 저장소의 변조나 데몬 자체의 변조는 막지 못한다. 사용자 공간만으로 완전한 방지는 불가능하다.
- 서버 시각을 기준으로 기기 시계의 오차를 보정할지는 구현 단계에서 정한다. `[확인 필요: 슬립 포함 단조 시계 API(macOS mach_continuous_time, Windows QueryInterruptTime)의 동작 실측]`

### 6.5 폐기 반영

- 환불(승인된 `adjustment`)과 폐기는 서버가 권한을 바꾸고 다음 검증 응답에서 `decision: "revoked"`로 알린다. 데몬은 서명을 확인한 뒤 즉시 `revoked`로 바꾸고 캐시한 허가를 지운다.
- 데몬이 폐기를 아는 시점은 다음 검증이다. 서명된 `revoked`를 받으면 남은 유예와 상관없이 즉시 `revoked`로 반영한다(영업 사양 8.3 권고). 온라인이면 최대 약 24시간 뒤, 오프라인이면 7일 유예 안에서는 반영되지 않고 유예가 끝나면 `expired`로 멈춘다. 즉시 폐기 푸시는 만들지 않는다.
- 이미 실행 중인 앱의 프로세스는 끝내지 않는다. 브로커는 상태 변경을 구독 중인 앱에 즉시 알리고(6.11), 앱은 알림을 받아 제한 모드로 바꾸거나 복구한다(사용자 최종 결정 2026-12-10 17:50). 앞 판의 "다음 실행에 유효한 허가가 필요"는 프로세스 종료가 없다는 뜻으로만 남는다.
- 환불 정책은 사용자 결정(17:17)으로 정해졌다. 30일 체험이 끝난 뒤 iisacc 자체 환불은 없고, Paddle 환불 정책과 법정 의무 환불만 따른다. 고지 문구는 "Refunds are handled in accordance with Paddle's refund policy."이다. 그래도 환불은 생길 수 있으므로 폐기된 키를 다음 재검증 때 무효로 처리하는 경로는 유지한다.
- 서버의 폐기 규칙(확정 계약, 5.3.6): 승인된 전액 `refund`와 `chargeback`은 `revoked`이다. `pending_approval`·`rejected`는 바꾸지 않는다. 부분 환불은 기록만 한다. 갱신 거래만 전액 환불되면 `paid_through`를 앞 기간 끝으로 되돌린다.
- 구독 해지(`subscription.canceled`)는 폐기하지 않고 만료로 둔다(COO 답변 2026-12-10 17:51). 만료되면 판과 관계없이 제한 모드(`annual_expired`, 확정, 서버 배포 대기)이다. 해지했더라도 `paid_through`까지는 `licensed`이다(확정 계약). `past_due`는 기록만 하고 폐기하지 않으며, `paid_through`가 지났으면 `expired`로 본다(권고). 폐기는 환불이나 지불 거절로 대금이 돌아간 경우에만 한다(1절).

### 6.6 허브와의 관계

연 라이선스가 만료되면 판과 관계없이 제한 모드이므로(사용자 결정 2026-12-10 18:16·18:17), 앞 판의 "직접 설치판에서 허브가 `locked_version`을 넘는 업데이트를 자동 설치하지 않는다"는 규칙은 삭제한다.

허브의 보유 표시와 앱의 허가는 같은 데몬 상태를 읽는다. 설치 동작은 상태가 아니라 실시간 `accountAppAccess` 조회 결과를 쓴다(Store 설치가 어차피 온라인을 요구한다). 이 조회도 비동기이며 UI를 막지 않는다. 앞 판의 "허브 표시 7일"은 이 유예 7일로 통일한다.

### 6.7 브로커 응답이 상태를 앱에 알리는 방식

기존 `local-license-v2` 응답은 `{requestId, localToken, code}`이다. 호환을 위해 필드를 더하는 방식으로 확장한다. 기존 Dreamscapes·Congregation 클라이언트가 모르는 필드를 무시하는지는 미확인이라 호환 시험이 필요하며, 담당은 Society 관리자이다.

- `localToken`: 서버가 서명한 최신 성공 검증 응답(5.3). 앱이 직접 서명·제품·기기·`kid`를 검증한다. 허가 판정과 라이선스 종류·범위(`license_scope`)는 이 서명된 값에서만 읽는다.
- `status`(데몬이 계산, 서명 없음): 시계 되돌림을 포함한 판정을 알린다.

```text
{ "requestId": "<uuid>", "code": "local_token" | "license_revoked" | "license_expired"
              | "society_account_required" | "session_required" | "clock_suspect"
              | "verification_pending" | "verification_unavailable",
  "localToken": "<JWS>" | null,
  "status": { "state": "verified" | "grace" | "expired" | "revoked" | "unverified"
                       | "clock_suspect",
              "decision": "licensed" | "expired" | "revoked" | "not_owned"
                          | "platform_not_covered" | null,
              "lastVerifiedAt": "<ISO>" | null,
              "graceEndsAt": "<ISO>" | null,
              "graceRemainingSeconds": 0,
              "verification": "idle" | "refreshing" | "retrying",
              "lastFailure": "none" | "network" | "session" | "device" | "server_denied" | "clock",
              "nextAttemptAt": "<ISO>" | null,
              "restrictedReason": "none" | "annual_expired" | "major_not_covered"
                                  | "revoked" | "not_owned" | "grace_exhausted"
                                  | "clock_suspect" } }
```

- `restrictedReason`(사용자 최종 결정 2026-12-10 17:50): 제한 모드의 사유를 구분하는 값이다. `none`은 제한 없음이다. `grace_exhausted`는 7일 재검증 실패, `revoked`는 환불·지불 거절 폐기, `annual_expired`는 판과 무관한 연 라이선스 만료, `major_not_covered`는 앱 주 버전이 `license_scope` 밖인 경우(예: 평생 $200 키로 2.x), `clock_suspect`는 시계 되돌림, `not_owned`는 권한 없음이다(명칭 확정, 서버 배포 대기). 알 수 없는 사유 값은 제한하는 쪽으로 다룬다. 체험판 종료(`trial_ended`)는 앱이 판정하므로 앱 쪽 사유이며 브로커에는 싣지 않는다.

- 즉시 응답: 데몬은 캐시된 상태로 답하고 네트워크를 기다리지 않는다. 최초 요청처럼 상태가 없으면 `verification_pending`을 즉시 보내고 검증을 시작한다. 기존 750 ms 시한의 `verification_unavailable`은 데몬 내부 오류 때만 쓴다.
- 허가 판정: 앱의 최종 판정은 서명된 `localToken`으로 한다(6.8). `status.state`는 서명되지 않은 데몬 계산값이므로 허가를 줄이는 방향으로만 읽는다.
- 알림 표시: `graceRemainingSeconds`와 `lastFailure`로 앱이 "n일 안에 인터넷 연결이 필요하다"를 보일 수 있다. 앱은 오프라인 사용 자체를 막지 않는다.
- 폐기 통지: 데몬이 서명된 `revoked`를 받으면 구독 중인 앱에 즉시 알린다(6.11). 구독하지 않은 앱은 다음 상태 조회로 안다. 이 알림은 로컬 브로커와 앱 사이의 것이며 서버에서 데몬으로 오는 폐기 푸시는 없다.
- 데몬이 없는 경우: 앱은 마지막으로 받은 `localToken`을 자체 보관해 `validUntil`까지 쓴다(6.8.4). 데몬 자동 시작 규칙은 6.10에 있다.
- `decision`은 서명된 검증 응답에서 복사한 평문 참고 값이다. 앱은 이 값을 판정에 쓰지 않는다(Dreamscapes 관리자 확정). 앞 판의 평문 `lockedVersion`은 `locked_version` 계열 필드가 응답에서 빠지면서 함께 뺀다.
- 브로커 요청 확장: 기존 상태 조회 요청에 두 작업을 더한다. `subscribe`는 상태 변경 알림(push)을 구독하고, `reverify`는 "지금 재검증"을 요청한다(6.11).
- 서명된 사유: 확정 계약(커밋 `9c1528d`)으로 서버가 서명 페이로드에 `restrictedReason`을 넣는다(5.3.2의 매핑). `localToken`은 이 서명된 검증 응답이므로 앱은 서버 사유(`none`, `annual_expired`, `major_not_covered`, `revoked`, `not_owned`)를 토큰에서 읽는다. `grace_exhausted`와 `clock_suspect`는 데몬·앱이 로컬에서 계산하는 값이라 서버 서명에 없다. 이 둘은 브로커 `status.restrictedReason`에 실리지만, 앱은 서명된 `validUntil`과 자기 시계·최고 시각으로 직접 판정한다(6.8.4). 데몬이 따로 서명하는 로컬 토큰은 키 관리 부담 때문에 두지 않는다.
- 버전 변경 때의 사유 재계산(Dreamscapes 관리자 합의 2026-12-10 18:06을 사용자 결정 18:16·18:17과 명칭 확정 18:19에 맞춰 단순화): 토큰을 캐시해 쓰는 사이 앱이 업데이트되면 토큰의 `restrictedReason`이 현재 앱 버전과 맞지 않을 수 있다. 규칙은 다음과 같다.
  - 앱은 서명된 `decision`·`license_scope`와 자기 현재 버전의 주 버전으로 `restrictedReason`을 다시 계산한다. `decision`이 `expired`이면 판과 관계없이 제한한다(`annual_expired`). 앱 주 버전이 `license_scope` 밖이면 제한한다(`major_not_covered`).
  - 계산 결과가 토큰 값과 다르면 더 엄격한 쪽을 따른다. 제한 사유가 있는 쪽이 제한 없음(`none`)보다 엄격하다. 알 수 없는 `decision`이나 `restrictedReason` 값도 제한하는 쪽으로 다룬다.
  - `locked_version` 계열 필드와 `edition`은 이 재계산에 쓰지 않는다. 앞 판의 "앱이 판정한 `edition`이 토큰의 `edition`과 다르면 엄격한 쪽" 규칙은 연 만료가 판과 무관해지면서 필요 없어졌다.
  - 재계산 결과가 더 엄격해도 앱은 검증을 기다리며 시작을 막지 않고 바로 제한 모드로 연다. `reverify`가 성공하면 즉시 복구한다.
  - 데몬은 앱이 새 버전으로 처음 연결하면 즉시 `reverify`한다(6.11).
  - 데몬은 앱이 알려 준 `edition`과 `appVersion`을 verify 요청에 그대로 싣는다. 이를 위해 브로커 요청에 앱의 `edition`과 `appVersion`을 싣는다.
- 응답 크기: `restrictedReason`을 더해도 6.7 응답은 4096바이트 상한 안에 들어간다고 보지만 실측한다. `[확인 필요: 응답 크기 실측]`
- 기존 `update` 작업과 구형 응답(`allowed`, `licenseToken`)은 바꾸지 않는다.

### 6.8 앱 측 판정(Dreamscapes 관리자 회신 반영)

#### 6.8.1 허가 근거

- 실행 허가의 근거는 브로커의 서명된 `localToken`뿐이다. 영구 인증서(iiLicenseManager)는 쓰지 않는다.
- 앱이 최종 판정자이다. 앱은 `localToken`의 서명, `kid`, 발급자, 제품, 기기, 계정, `validUntil`(자기 시계로 이중 확인), 빌드 규칙(5.4)을 검증한다.
- `status.state`(`verified`, `grace`, `expired`, `revoked`, `unverified`, `clock_suspect`)는 무시하지 않되 허가를 줄이는 방향으로만 읽는다. 평문 `status`가 없는 허가를 만들 수는 없다.
- `status.verification`, `lastFailure`, `nextAttemptAt`은 판정에 쓰지 않아도 된다. `graceRemainingSeconds`는 안내에 쓴다.
- `status.decision` 같은 평문 참고 값은 판정에 쓰지 않는다.
- 지금 Dreamscapes는 SDK `SocietySession` 스냅샷(`connected`, `licensed`, `code`, `subject`)만 본다. 앱이 `status`와 `localToken`을 받으려면 iiSDK가 스냅샷에 두 값을 노출하도록 바꿔야 한다. 이 변경과 구 Dreamscapes·Congregation 클라이언트의 호환 시험은 Society 관리자 담당이다.

#### 6.8.2 판정 순서와 상태별 동작

순서는 브로커 허가, 앱 내 체험, 안내 순이다(5.6).

- `verification_pending`(상태 없음): 모달 없이 "라이선스 확인 중" 한 줄을 보이고 전체 기능을 연다. 앱은 5초 간격으로 다시 묻고, 2분 뒤에도 상태가 없으면 체험 경로로 간다.
- `verified`: 전체 기능이고 안내가 없다.
- `grace`: 전체 기능이다. 남은 시간이 48시간 미만일 때만 상태 줄에 안내한다.
- `expired`(7일 재검증 실패), `revoked`, `clock_suspect`, 그리고 제한 사유(`annual_expired`, `major_not_covered`): 제한 모드(6.9)이다. `expired`는 "Society를 온라인에서 열어 확인" 단추, `revoked`는 영수증 확인 안내, `clock_suspect`는 시계 수정 안내를 함께 보인다. 남은 체험이 있으면 체험을 먼저 쓴다.
- 어떤 상태에서도 시작 화면, 기존 프로젝트 열기, 열람은 막지 않고 네트워크를 기다리지 않는다.
- 앞 판의 "생성 작업을 검증 응답을 기다리며 막지 않는다"는 검증을 기다리느라 막지 않는다는 뜻이다. `expired`·`revoked`에서도 생성을 허용한다는 뜻이 아니다. 제한 모드에서는 생성을 막는다.

#### 6.8.3 버전 판정

- 주 버전 판정: 앱은 서명된 `license_scope`(주 버전 범위, 예: `"1.x"`)와 자기 현재 버전의 주 버전을 비교한다. 범위 밖이면 제한 모드(`major_not_covered`)이다. 평생 $200 키는 1.x 빌드에서만 유효하다(사용자 결정 2026-12-10 18:16·18:17).
- 연 만료 판정: 서명된 `decision`이 `expired`이면 판과 앱 버전과 관계없이 제한 모드(`annual_expired`)이다.
- `locked_version`, `locked_version_released_at`, `version_cutoff`, `platform_locked_version`은 판정에서 빠진다. `released_at`은 다운로드 목록 표시용으로만 남긴다.
- 판정 규칙은 5.4와 11.2를 따른다.

#### 6.8.4 데몬이 없거나 응답하지 않을 때

- 앱은 마지막으로 받은 `localToken`과 수신 시각을 보관해 `validUntil`까지 쓴다. 쓸 때마다 서명, 기기, 제품, 계정을 다시 검증한다.
- 경과는 벽시계 경과, 단조 시계 경과, 앱이 본 최고 시각 기준 경과 중 가장 큰 값으로 센다(6.4와 같은 규칙).
- 시계가 최고값보다 5분 넘게 과거이면 `clock_suspect`로 보고 제한 모드로 간다.
- 데몬 응답이 있으면 데몬 상태가 앞선다. 데몬이 `revoked`를 주면 앱은 캐시를 지운다.
- 캐시도 데몬도 없으면 체험이 남았을 때 체험, 아니면 제한 모드이다.
- 앱은 데몬을 직접 띄우거나 기다리지 않는다. 데몬 자동 시작은 Society가 맡는다(6.10).

#### 6.8.5 체험판 동기화와 설치

- `trialSync`는 쓴다. 로그인 세션이 있을 때 비차단·최선 노력으로 동기화한다(7절).
- Dreamscapes의 `installAllowed`는 라이선스 없이도 참이다(사용자 17:25 결정 (2)).

### 6.9 제한 모드

사용자 최종 결정 2026-12-10 17:50이다.

- 범위: 기존 프로젝트를 열고 보는 것만 허용한다. 생성, 편집, 내보내기는 모두 막는다. 시작 화면은 막지 않는다.
- 적용 대상: 7일 재검증 실패(`grace_exhausted`), 폐기(`revoked`), 체험판 종료(`trial_ended`, 앱 판정), 연 라이선스 만료(`annual_expired`, 직접 설치판과 Store판 모두)이다. 앱 주 버전이 `license_scope` 밖인 경우(`major_not_covered`, 예: 평생 $200 키로 2.x)와 시계 되돌림(`clock_suspect`)도 제한 모드이다. 연 만료를 모든 판으로 넓힌 것은 사용자 결정 2026-12-10 18:16·18:17이다.
- 알 수 없는 사유 값: 앱과 데몬이 제한하는 쪽으로 다룬다.
- 복구: 재검증이나 갱신에 성공하면 즉시 복구된다. 복구 전달은 6.11의 알림과 "지금 재검증" 요청으로 한다.
- 사유 전달: 데몬은 서명된 응답의 만료·폐기 상태(`expired`, `revoked`, `restrictedReason`)를 `localToken`과 `status.state`, `status.restrictedReason`으로 앱에 전달하는 역할만 한다. 제한 모드를 켜는 판정은 앱이 한다.

### 6.10 데몬 자동 시작 규칙

Dreamscapes 관리자가 데몬 자동 시작 규칙을 정해 알려 달라고 요청해 다음으로 정한다(Society 관리자 제안).

- Society 설치 시 로그인 항목에 데몬을 등록한다. macOS는 LaunchAgent, Windows Store판은 `startupTask`이다.
- 사용자가 Society 앱을 실행하면 그때도 데몬을 기동한다.
- 다른 앱(Dreamscapes·Congregation)은 데몬을 띄우거나 기다리지 않는다. 데몬이 없으면 "Society 열기" 딥링크(`iisacc-society://open`)만 보이고, 그 사이에는 6.8.4의 캐시 규칙을 따른다.

### 6.11 상태 변경 알림과 "지금 재검증"

사용자 최종 결정 2026-12-10 17:50의 데몬 요구 사항이다.

- 알림(push): 데몬 상태가 바뀌면 브로커가 구독 중인 앱에 즉시 알린다. 앱은 다음 조회를 기다리지 않고 바로 복구하거나 제한한다. 알림에는 6.7과 같은 응답 본문을 싣고, 앱은 알림에서도 `localToken`을 검증한다. 앞 판의 "푸시 채널은 두지 않는다"는 이 규칙으로 대체한다. 여기서 알림은 로컬 브로커와 앱 사이의 것이며, 서버가 데몬에 폐기를 즉시 밀어 주는 채널은 여전히 없다(6.5).
- "지금 재검증": 브로커에 `reverify` 요청을 둔다. 앱의 갱신 안내 단추가 이 요청을 호출한다. 데몬은 서버 호출 한도(기기·제품당 1분 6회, 1시간 30회) 안에서 처리하고, 한도를 넘으면 진행 중인 검증이나 다음 허용 시각을 응답에 싣는다. 결과가 오면 알림으로 앱에 전달한다.
- 갱신 반영: 사용자가 Paddle에서 갱신한 뒤 앱의 갱신 안내 단추를 누르면 `reverify`로 즉시 확인하고, 성공하면 제한 모드가 풀린다.
- 새 버전 첫 연결: 데몬은 앱이 새 버전으로 처음 연결하면 즉시 `reverify`한다. 서버 호출 한도 안에서 처리한다. 앱이 알려 준 `edition`과 `appVersion`을 verify 요청에 쓴다(Dreamscapes 관리자 합의 2026-12-10 18:06, 6.7).

## 7. 체험판(Dreamscapes, 앱 안)과 Society의 경계

- 30일 체험판은 Dreamscapes 앱이 판정한다. 시작·만료·남은 일수는 앱 안의 로컬 기록(SDK `TrialManager`, 제품·메이저별, 한 번만 시작, OS 보안 저장소, 시계 되돌림 거부)이 정한다. Paddle에는 체험 기간이 없다. Society는 체험판 상태를 저장·판정·전달하지 않는다.
- Society가 앱에 주는 것은 라이선스 상태뿐이다(6.7). 체험판과 라이선스의 우선순위는 5.6의 앱 판정 순서가 정한다. 라이선스가 유효하면 체험판 상태와 무관하게 실행하고, 아니면 앱이 체험판을 판정한다.
- 체험판의 계정 동기화(`appAccess.trialSync`)는 앱과 서버 사이의 일이며 데몬이 중개하지 않는다. Dreamscapes 관리자는 로그인 세션이 있을 때 비차단·최선 노력으로 `trialSync`를 쓴다고 답했다.
- 체험판 기간 동안 Store 설치가 라이선스 없이 가능해야 하므로 5.3의 `installAllowed`가 필요하다.
- 체험판이 끝나면 제한 모드(기존 프로젝트 열기·보기만 허용, 생성·편집·내보내기 차단)이다(사용자 최종 결정 2026-12-10 17:50, 6.9). 사유 `trial_ended`는 앱이 판정한다. 구매 안내와 가격·구매 유형 표기는 사이트(Paddle)에서만 결제한다는 전제를 따른다.
- 체험판은 한 계정·한 메이저에 한 번이라는 계정 수준의 강제는 동기화를 켤 때만 가능하다. 오프라인에서는 기기마다 따로 시작할 수 있고 OS 저장소를 지우면 재시작이 가능하다(SDK 문서의 한계). 앱 안 체험판이라는 결정으로 받아들이는 한계이다.
- Store 목록에는 "무료 앱, 30일 체험, 라이선스는 iisacc.com에서 구매(Paddle)"를 적는다.
- Congregation 1.0은 무료이므로 체험판 대상이 아니다(사용자 결정 17:17). 이 절의 체험판은 Dreamscapes에만 해당한다.

## 8. 구현 영향(이 문서는 코드를 바꾸지 않았다)

- Society 데몬: 검증 스케줄러와 상태 저장(6.1~6.4), 폐기 반영(6.5), 브로커 응답 확장과 `restrictedReason`(6.7), 상태 변경 알림과 `reverify`(6.11), 로그인 항목 등록(6.10), Windows 이름 있는 파이프 브로커(DACL, PFN 허용 목록). 데몬 쪽 일이 가장 크다.
- Society 허브: Windows 설치 제공자(상세 링크 열기, PFN 설치 관찰), `accountAppAccess` 클라이언트, `windows-store.json`과 Society 항목, 데몬 상태 표시 문구.
- 서버(웹서비스 경험 관리자 단독 담당): `POST /api/account/license/verify`, Paddle 웹훅(`transaction.completed`, 구독, `adjustment`)의 권한 반영, 주 버전 범위(`license_scope`) 판정, 서명 키 체계 재사용.
- SDK(Society 관리자 담당): 검증 응답 모델, `SocietySession` 스냅샷의 `status`·`localToken` 노출, 구 Dreamscapes·Congregation 클라이언트 호환 시험, 체험판의 Windows 저장소 시험.
- 앱(Dreamscapes·Congregation): 서명된 `localToken` 검증과 앱 측 판정(6.8), 제한 모드(6.9), 알림 구독과 `reverify` 호출(6.11), 앱 안 체험판 판정, 작업물을 AppData 밖에 두기와 1.x 파일 호환(Dreamscapes 관리자).
- 사용자 환경 검증: 사용자의 x64 랩탑(계획 4항)에서 Store 설치와 파이프 접근을 실측한다.

순서 제안: 5.3 계약과 6.7 응답 확정, 데몬 상태기계와 macOS 브로커 확장, Windows 파이프 브로커와 허브 상세 링크, Store 제출(12-21, 늦어도 12-24)과 인증, `published` 전환 순이다.

## 9. 확인 필요와 사용자 결정 필요

사용자 결정이 필요한 항목:

- 없음. 앞 판의 Store판 보유 버전 구현안(안 E·F)은 사용자 결정 2026-12-10 17:47로 채택되지 않아 닫았다.

2026-12-10 17:17~17:51 결정과 답변으로 닫힌 항목:

- 첫 제출 대상 설정(공개 + 검색 제외 + 직접 링크), Dreamscapes 설치 조건(체험판 예외로 라이선스 없이 설치 허용), Store판 만료 뒤 새 빌드 차단, 시계 되돌림 감지 엄격, 환불 정책, Congregation 체험판 없음(17:17, 17:25).
- Store판 연 만료 뒤 처리(17:47 제한 모드와 갱신 유도)와 직접 설치판의 만료 처리(17:48, 17:07 유지). 이 판별 차이는 사용자 결정 2026-12-10 18:16·18:17로 없어졌다. 연 만료는 모든 판에서 제한 모드이다(11.2).
- 제한 모드의 범위와 내보내기(17:50 최종: 열기·보기만 허용, 생성·편집·내보내기 차단).
- Society가 없을 때(데몬 미실행) 앱의 동작(6.8.4 캐시 규칙, 6.10 자동 시작).
- 체험판 동기화 `trialSync` 사용 여부(로그인 세션이 있을 때 비차단·최선 노력으로 사용).
- 결정 기록부 17:19 절 "환불·해지 웹훅"의 해지 의미(COO 답변 17:51: 해지는 만료, 폐기는 대금이 돌아간 경우만).
- 만료 상태의 서명된 응답과 `localToken`에 `locked_version` 필수, 서명 페이로드에 `restrictedReason` 추가(웹서비스 경험 관리자 확정 계약 12-10 18:03, 커밋 `9c1528d`, 5.3.2).
- 앱 세션 수명과 데몬의 세션 갱신(웹서비스 경험 관리자 답 18:03: 세션 30일 고정, 데몬 연장 불가, 만료 3일 전부터 Society가 재로그인 안내, 5.3.5).
- 설치 슬롯 한도의 재검증 적용 여부(verify는 슬롯을 세지 않음, 5.3.5).
- 캐시된 `localToken`의 `restrictedReason`이 업데이트된 앱 버전과 맞지 않을 때의 재계산 규칙(Dreamscapes 관리자 합의 2026-12-10 18:06, 18:16·18:17 결정에 맞춰 단순화: `expired`이면 판과 관계없이 제한, 앱 주 버전이 `license_scope` 밖이면 제한, 6.7·6.11).
- 서버 문서의 영구 인증서 정책 개정은 웹서비스 경험 관리자가 자기 저장소에서 직접 한다.
- 연 만료 뒤 전 판 제한 모드, `expired_version_locked` 폐지, 평생 $200 키의 1.x 한정(사용자 결정 2026-12-10 18:16·18:17). 계약 명칭(`expired`, `annual_expired`, `major_not_covered`)은 웹서비스 경험 관리자가 18:19에 확정했다.

확인 필요 항목은 본문에 표시했다. 핵심은 다음이다.

- 18:19 확정 계약 값의 서버 반영(확정, 서버 배포 대기). 웹서비스 경험 관리자가 운영 배포 뒤 커밋 SHA와 함께 알린다.

- iiSDK `SocietySession` 스냅샷의 `status`·`localToken` 노출과 구 Dreamscapes·Congregation 클라이언트의 추가 필드 호환 시험(Society 관리자 담당, 6.8.1).
- Windows 파이프 허용 목록의 Store판 패키지 패밀리 이름(미정, 5.5).
- 숨김 제품의 `ms-windows-store` 링크와 winget 동작 실측.
- Store 앱 사이 파이프 접근과 PFN 조회 권한.
- 브로커 응답 크기 실측(6.7). 계약 필드가 여러 차례 바뀌었으므로 앞 판의 측정값(약 1,484바이트)은 다시 재야 한다. 18:19 확정으로 `locked_version` 계열 필드는 응답에서 빠진다.
- 슬립을 포함하는 단조 시계 API의 동작.
- 외부 라이선스가 필요한 숨김 무료 앱의 Store 인증 결과.
- 알려 둔 사용자 그룹의 프로그램 갱신 API 존재 여부(비공개 대상을 선택할 때만).

## 11. 연 라이선스 만료 뒤 처리(전 판 동일)

### 11.1 문제

앞선 사용자 결정은 판마다 달랐다. 17:07은 "연 라이선스가 만료되면 그 시점 버전을 계속 쓴다"이고, 17:25 (3)은 "Store판에서 연 라이선스 만료 뒤 나온 1.x 빌드는 막는다"이다. 17:47은 Store판 만료를 제한 모드로 정했고, 17:48 해석은 직접 설치판에 17:07을 유지했다. Store는 설치된 앱을 자동으로 최신 빌드로 바꾸므로, 판마다 다른 규칙은 사용자가 쓸 수 있는 버전을 예측하기 어렵게 했다.

### 11.2 결정(사용자 2026-12-10 18:16·18:17)

- 연 $100 라이선스가 만료되면 macOS·Linux·사이트 직접 설치판과 Windows Store판 모두 17:50 제한 모드로 판정한다(`decision: expired`, `restrictedReason: annual_expired`, 명칭 확정, 서버 배포 대기). 앱은 제한 모드와 함께 갱신 안내(Paddle 갱신 링크)를 보인다.
- 이 결정은 17:07의 "만료 시 그 시점 버전 계속 사용"과 17:48의 직접 설치판 `locked_version` 처리를 대체한다. `expired_version_locked` 상태는 없앤다.
- 평생 $200 키는 1.x 빌드에서만 유효하고 2.x에서는 무효이다. 2.x 차단은 `license_scope`(예: `"1.x"`)와 `appVersion`의 주 버전으로 판정하며 사유는 `major_not_covered`이다.
- `locked_version`, `locked_version_released_at`, `version_cutoff`, `platform_locked_version`은 판정에서 빠지고 응답에서도 빠진다. `released_at`은 다운로드 목록 표시용으로만 남긴다.
- 연 라이선스 자동 갱신 해지는 폐기가 아니라 만료이다. 폐기는 환불이나 지불 거절로 대금이 돌아간 경우에만 한다(COO 답변 2026-12-10 17:51).
- 데몬의 역할: 서명된 응답의 만료·폐기 상태(`expired`, `revoked`, `restrictedReason`)를 `localToken`과 `status.state`, `status.restrictedReason`으로 앱에 전달한다. 제한 모드 판정과 안내는 앱이 한다(6.9).
- 제한 모드의 범위: 기존 프로젝트를 열고 보는 것만 허용하고 생성·편집·내보내기를 모두 막는다. 재검증이나 갱신에 성공하면 즉시 복구된다(6.9, 6.11).
- 앞 판의 "플랫폼별 조건 차이는 공개 문구에 밝힌다"(웹서비스 경험 관리자 담당)는 판별 차이가 없어져 필요 없다.
- 사용자 작업물은 1.0 전에 AppData 밖에 두고 1.x 파일 호환을 약속한다(Dreamscapes 관리자 담당).

### 11.3 검토했으나 채택되지 않은 안

- 안 A(Store 자동 업데이트 끄기·연기), 안 B(StoreContext 롤백), 안 C(같은 패밀리 이전 버전 재설치), 안 D(앱 안 이전 버전 모드)는 앞 판에서 채택하지 않았다.
- 안 E(릴리스별 보관 사본을 별도 패키지 패밀리로 만들어 Society가 재설치)와 안 F(Store판은 보유 버전을 보장하지 않음)는 앞 판에서 검토했으나 사용자 결정 2026-12-10 17:47로 채택되지 않았다. 보관 사본 작업은 하지 않는다.

## 10. 출처

- 가시성 옵션(비공개 대상, 검색 제외, 직접 링크, 취득 중지): https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/visibility-options
- 알려 둔 사용자 그룹(최대 10,000, 개인 Microsoft 계정 이메일): https://learn.microsoft.com/en-us/windows/apps/publish/create-customer-groups
- 패키지 플라이트: https://learn.microsoft.com/en-us/windows/apps/publish/package-flights
- 프로모션 코드(비게임 6개월 1,600개, 수동 주문): https://learn.microsoft.com/en-us/windows/apps/publish/generate-promotional-codes
- 프로모션 코드 REST API 부재(Microsoft Q&A, 2020): https://learn.microsoft.com/en-us/answers/questions/43485/generating-promo-codes-from-partner-center-rest-ap
- `ms-windows-store:` URI(Product ID 권장, `mode=mini` 2026-02 종료): https://learn.microsoft.com/en-us/windows/apps/develop/launch/launch-store-app
- StoreContext 설치 메서드(현재 앱의 DLC 한정, 무음은 제한된 기능): https://learn.microsoft.com/en-us/uwp/api/windows.services.store.storecontext.requestdownloadandinstallstorepackagesasync
- App Installer: https://learn.microsoft.com/en-us/windows/msix/app-installer/app-installer-file-overview
- winget install(msstore 소스의 Store ID 설치): https://learn.microsoft.com/en-us/windows/package-manager/winget/install
- Microsoft Store 정책: https://learn.microsoft.com/en-us/windows/apps/publish/store-policies
- Paddle 상품·가격 `custom_data`: `/Volumes/Workspace/Docs/Sales/2026-12-10_Dreamscapes_Paddle_카탈로그_결제설정_계획.md` 10절
- 영업 재검증 사양: `/Volumes/Workspace/Docs/Sales/2026-12-10_Dreamscapes_라이선스_Paddle웹훅_재검증_사양.md` 4·8절
- 웹서비스 재검증 계약(정본): `/Volumes/Workspace/Journal/WebUX/2026-12-10-dreamscapes-checkout-design.md` 7절
- MSIX 업데이트 제약(Store 앱의 이전 버전 강제 설치 뒤 자동 업데이트): https://learn.microsoft.com/en-us/windows/msix/app-package-updates
- MSIX 이전 버전 설치: https://learn.microsoft.com/en-us/windows/msix/desktop/managing-your-msix-deployment-downgrading
- Store 패키지 서명과 사이드로드 서명: https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/app-package-requirements , https://learn.microsoft.com/en-us/windows/msix/package/create-certificate-package-signing
- 패키지 ID: https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/package-identity-overview
- StoreContext 업데이트: https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/package-updates-from-store
- 내부 근거: `docs/AccountLicenses.md`, `docs/AppsMainWindow.md`, `App/Society/Account/LocalLicenseBroker.cpp`, `App/Society/Native/AppsMainApplication.cpp`, `resources/distribution/windows-store.json`, `/Volumes/Workspace/Service/iisacc.com/docs/ACCOUNT_LICENSES.md`, `/Volumes/Workspace/SDK/iiLicenseManager/README.md`·`docs/NATIVE.md`, `/Volumes/Workspace/Docs/Company/iisacc-decision-register.md`.

## 작성·변경 기록

- 작성: Grok Bot (Society 관리자) | 2026-12-10T17:19:00+09:00 | 2026-12-10 17:12 사용자 결정 기반 Windows 배포·라이선스 설계 작성, 공개 문서로 Store 비공개 배포 방식 확인
- 변경: Grok Bot (Society 관리자) | 2026-12-10T17:23:00+09:00 | 17:17~17:19 사용자 결정(데몬 비동기 검증, 7일 유예, 다음 검증 때 폐기, 앱 안 체험판)과 Dreamscapes 담당 정보 반영, 데몬 검증 설계(6절) 추가
- 변경: Grok Bot (Society 관리자) | 2026-12-10T17:31:00+09:00 | 사용자 17:17 환불·Congregation 무료, 17:25 결정 4건, 영업 답변, 웹서비스 재검증 계약 정본 반영, 통합 API(5.3) 재작성, Store판 보유 버전 구현안(11절) 추가
- 변경: Grok Bot (Society 관리자) | 2026-12-10T17:54:00+09:00 | Dreamscapes 관리자 질문 1~5 회신(앱 측 판정 6.8, 데몬 자동 시작 6.10), 사용자 17:47 Store판 만료 제한 모드·안 E·F 미채택(11절 재작성), 17:48 판별 처리·AppData 밖 저장 약속, 17:50 제한 모드 최종 범위와 restrictedReason·상태 변경 알림·지금 재검증(6.9, 6.11), COO 17:51 폐기·해지 구분 반영, 9절 미결 정리
- 변경: Grok Bot (Society 관리자) | 2026-12-10T18:05:00+09:00 | 웹서비스 경험 관리자 확정 재검증 계약(12-10 18:03, 커밋 9c1528d) 반영: 5.3 요청 edition 추가·appVersion 필수, 페이로드 restrictedReason·version_cutoff·platform_locked_version, 상태 코드, 폐기·만료 기준(5.3.6), 세션 30일·키 교체·슬롯 답과 재로그인 안내(5.3.5), 5.4 판 구분 edition, 6.5·6.7·9절 정리
- 변경: Grok Bot (Society 관리자) | 2026-12-10T18:07:00+09:00 | Dreamscapes 관리자 합의(12-10 18:06) 반영: 6.7 주의 항목을 버전·판 변경 때 restrictedReason 재계산·엄격한 쪽 채택·비차단 제한 모드·새 버전 첫 연결 즉시 reverify·앱이 판정한 edition 규칙으로 확정, 6.11에 새 버전 첫 연결 추가, 9절 재계산 규칙 항목 닫음
- 변경: Grok Bot (Society 관리자) | 2026-12-10T18:21:00+09:00 | 사용자 결정 12-10 18:16·18:17(expired_version_locked 폐지, 연 만료 전 판 제한 모드, 평생 $200 키 1.x 한정)과 웹서비스 경험 관리자 명칭 확정 18:19(expired, annual_expired, major_not_covered, locked_version 계열 필드 응답에서 제거) 반영: 1절, 5.2, 5.3.2·5.3.3·5.3.5·5.3.6, 5.4, 6.2, 6.5, 6.6(허브 locked_version 업데이트 제한 삭제), 6.7(재계산 규칙 단순화), 6.8, 6.9, 11절(전 판 동일 처리로 재작성), 9절

---
수정: Codex (GPT-6) · 2026-12-14 13:25 KST · 실제 Partner Center 초안 상태와 Store·직접 관리 경로 정정

## 작성·변경 기록

- 변경: Codex | 2026-12-14T13:25:04+09:00 | 확인된 패키지 식별자, 무료·공개·수동 게시 초안과 Windows 직접 제공자의 미완료 상태 기록.


---
수정: Codex (GPT-6) · 2026-12-14 13:54 KST · 확인된 Dreamscapes PFN과 Windows 검증 경계 반영

## 작성·변경 기록

- 변경: Codex | 2026-12-14T13:54:05+09:00 | 확인된 Dreamscapes PFN과 Windows 검증 경계 반영.
