# Society의 LVUI 파일 화면 이관 경계

기존 [Figma Storage 파일 표](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=39-1045)를
네이티브 LVUI `Table`과 C++ 뷰모델로 옮기는 작업이다. 컨테이너 목록은
[데몬 목록 계약](NativeMigrationBackend.md)으로 읽으며 화면이 파일시스템을 직접
열거하거나 수정하지 않는다. Qt GUI, QML 또는 LVRS를 네이티브 뷰에서 사용하지 않는다.


## Society 0.1.0 통합 화면

[Storage 디자인](https://www.figma.com/design/rhV1YUuLdBHiXXv29e7Gag/Society--temp-?node-id=3039-5854)을 `StorageMain.lvui`와 `NativeFilesViewModel`로 구성하고 Apps 창의 `NativeView`에 부착한다. 공통 타이틀바에서 Apps와 Storage를 전환하며 Files 화면에는 아래에 기록한 간소화 이전 리본을 표시한다. Storage가 최초로 선택될 때 기존 인증된 로컬 데몬 연결을 시작하고 재연결을 제공한다. 앱 페이지를 숨기거나 창 크기를 바꿔도 Storage의 현재 폴더와 선택은 유지한다.

왼쪽 아홉 항목의 식별자·이름·아이콘·디렉터리는 기존 `StorageNavigation`의 실제 값에서 공급한다. 알 수 없는 식별자와 상위 경로는 열지 않는다. 검색은 상단 입력에서 현재 폴더에 적용하며 폴더가 바뀌면 화면 입력과 데몬 검색 조건을 함께 비운다. 목록과 그리드, 파일 열기·복제·이동·이름 변경·삭제·복원, 새 폴더, 파일 및 모델 가져오기, 정렬과 페이지 이동은 기존 네이티브 파일 경계에 위임한다. 목록 작업은 문맥 메뉴에 있으며 상태와 페이지 이동은 하단에 표시한다.

[사진 갤러리](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1408-7607)는 Society의 LVUI 구성과 iiPhotoLibrary의 뷰모델·사진 공급자를 사용한다. 인증된 계정에서 Photos가 보일 때만 선택한 컨테이너의 갤러리를 활성화하고 사진 라이브러리 연결·파일 추가·새로고침·미리보기·복제·삭제를 기존 사진 서비스에 위임한다. 원본 열기와 복사는 현재 기기에서 준비할 수 있는 항목에 적용하며, 작업 도중 저장소나 화면이 바뀌면 이전 결과를 버린다. macOS 권한 요청은 네이티브 창 스레드에서 수행하고, 준비한 원본은 iiGUI 클립보드 또는 네이티브 파일 열기 경계에 전달한다. 사진 공유와 다른 기기에만 있는 원본의 요청·자동 다운로드는 이 창에 아직 연결되지 않았다.

[모델 카드](https://www.figma.com/design/rhV1YUuLdBHiXXv29e7Gag/Society--temp-?node-id=3044-2792)는 선택한 컨테이너의 실제 SDK 모델 카탈로그와 분류를 사용한다. 모델 열기, 가져오기, 작업 취소와 기록, 세부 항목 및 재시도를 기존 카탈로그와 데몬 작업에 연결한다. 카드 메뉴의 분류 변경은 현재 카탈로그의 모델과 SDK가 제공한 분류만 허용한다.

[기기 연결 화면](https://www.figma.com/design/rhV1YUuLdBHiXXv29e7Gag/Society--temp-?node-id=3048-2975)은 기존 계정·동기화·서버·주변 기기 및 QR 또는 링크 페어링 경로를 사용한다. 인증된 기기의 폴더를 탐색하고 선택한 파일을 Files로 내려받을 수 있다. 로컬 데몬은 현재 선택된 저장소와 인증된 UI 연결을 검사한다. 전송 크기를 제한하기 위해 기기 목록과 주변 목록은 각각 최대 64개, 원격 폴더는 한 페이지에 최대 256개를 제공한다. Guild와 Organization에는 실제 멤버십과 공유 저장소 공급자가 아직 없으므로 연결 불가 상태로 표시한다.

표와 그리드는 LVUI의 파일 종류별 아이콘을 사용한다. 두 화면의 문맥 메뉴에서 선택한 파일과 폴더를 클립보드에 복사하고 현재 위치에 붙여넣을 수 있다. 데몬은 선택된 컨테이너와 현재 폴더의 세대·리비전 및 목록 소속을 확인한 경로만 반환하며, 붙여넣기는 기존의 파일별 지속 복사 작업으로 제출한다. 선택이나 폴더가 바뀐 뒤 도착한 응답은 무시한다. 한 항목을 선택했을 때 macOS와 Windows에서는 시스템 파일 관리자에서 위치를 표시하며, 다른 플랫폼은 아직 지원되지 않음을 반환한다.

기존 Storage의 모든 기능이 이관된 것은 아니며, 특정 기기를 지정해 보내는 파일 공유, 표의 비연속 다중 선택과 파일 복사·붙여넣기·삭제 단축키는 아직 제공하지 않는다. 표의 문맥 메뉴 Select all은 현재 페이지 전체를 연속 범위로 선택하고, 격자는 Command/Ctrl 클릭·Shift 범위·Command/Ctrl+A 선택을 제공한다. Windows의 시스템 공유는 아직 지원되지 않는다.

2026-12-08 macOS arm64에서 iiSDKBuilder로 Society·Daemon·Uninstaller를 빌드했고 각 번들의 서명 검증과 Society 번들 구성 검사가 통과했다. `Society.NativeFilesViewModel`, `Society.StorageMainView`, `Society.NativeStorageNetwork`와 파일 조회·열기·복사 경로·작업 등 관련 CTest 9건 및 준비·정리가 통과했다. 주입된 가짜 사진 라이브러리를 사용하는 선택 사진 검사 7건도 통과해 원본 준비, 권한 위임, 취소된 공급자의 재생성 및 기존 사진 동작을 검사했다. 실제 앱 창, 사용자 사진과 원격 서비스는 실행하지 않았다.

브로커 연결은 플랫폼별 로컬 채널과 iiJson을 사용한다. 한 프레임은 4바이트
빅엔디언 길이와 최대 1 MiB JSON 객체로 구성하며 분할·연속 프레임, 잘못된 길이,
잘못된 JSON과 전송 한도를 처리한다. Unix는 iiNetwork 연결 상대의 사용자 식별자를
확인한다. Windows는 기존 데몬과 같은 로컬 명명된 파이프를 사용하며 운영체제가
제공한 서버 프로세스의 사용자 토큰을 확인한다. SDK의 비차단 파이프로 읽고 쓰고,
대기 중인 전송량은 최대 프레임 두 개로 제한한다. 상대 확인이 실패하면 연결하지 않는다.

Windows에서 Storage를 열 때 데몬이 없으면 같은 앱 디렉터리의 `SocietyDaemon.exe`를
숨겨진 창으로 시작하고 250 ms 간격으로 최대 60회 연결을 시도한다. 사용자가 빠르게
재시도하더라도 3초 이내에 데몬을 중복 실행하지 않는다. 파이프 사용 중에는 기다리고,
상대 인증이 거부되면 데몬을 새로 실행하지 않는다. 연결 이전의 재시도는 파일 변경
요청을 재전송하지 않는다. `SOCIETY_DISABLE_BACKEND_AUTOSTART` 또는
`SOCIETY_SKIP_DAEMON_AUTOSTART`가 설정된 경우 데몬을 자동으로 시작하지 않는다.

Windows의 파일 열기는 유효한 절대 UTF-8 경로를 Windows 경로로 변환한 뒤 시스템의
기본 연결 프로그램을 사용한다. 위치 표시는 시스템 파일 관리자에 위임한다. 경로가
유효하지 않거나 파일이 없으면 실패를 반환하며, 시스템 공유는 아직 지원하지 않는다.
Windows 네이티브 화면은 Qt GUI 애플리케이션을 만들지 않는다. 따라서 선택 항목의
파일 정보는 유지하되 글꼴 데이터베이스가 필요한 SVG·PDF 미리보기는 표시하지 않는다.
실제 바이트 형식이 확인된 지원 래스터 미리보기만 사용하며, 기존 Qt GUI 호스트의
미리보기 동작은 유지한다.
Windows 저장소 검사는 `SOCIETY_WINDOWS_NATIVE_PIPE_TESTS=ON`으로 구성한 뒤
`ctest -R "^Society.WindowsNative" --output-on-failure`로 실행한다. 실제 Windows 앱
창에서의 조작, Explorer 위치 표시의 성공 경로와 Windows 이외 플랫폼의 회귀 검사는
이 검사에 포함되지 않는다.

네이티브 파일 뷰모델은 새 폴더 요청의 식별자와 서버의 폴더 세대·리비전을 분리한다.
이전 폴더나 이전 리비전의 늦은 응답은 버린다. 항목의 상대 경로는 현재 위치의
선택 키이며 자원의 영구 ID나 내용 해시로 취급하지 않는다. 조회·페이지·선택은
데몬의 작업을 취소하지 않고 명시적인 오류를 표시한다. 화면 크기와 콘텐츠는 LVUI
토큰과 재사용 위젯으로 구성한다.
격자 선택 상태는 앱에서 import한 C++ 연결을 통해 iiGUI의 컬렉션 탐색 구현이
관리하며, LVUI는 탐색 상태와 동작을 화면에 선언적으로 연결한다.

`App/Society/Native/`에는 LVUI AOT 파일 표, C++ 뷰모델, iiNetwork 연결 및
이를 결합하는 별도 이관용 실행 파일이 있다. 파일 표는 한 번에 최대 64개 항목을
보여 주며 Files·Models·Deleted 영역, 하위 폴더, 페이지, 빈 상태와 연결 오류를
다룬다. 목록은 데몬의 선택된 컨테이너에서 오며, 내부 JSON 메타데이터는 컨테이너
모델의 필터를 따른다. 선택한 파일의 이름 변경·휴지통 이동·복원은 컨테이너의
지속 작업에 위임한다. 수락·기록·완료는 각각 표시하며 연결 복원 시 식별자를 받은
작업은 다시 조회한다. 연결이 끊기기 전에 응답을 받지 못한 요청은 결과 확인이
필요함을 표시하고 자동 재전송하지 않는다. 오류를 동반한 완료 통지는 작업 ID와
실제 결과 경로를 유지하며, 이후 조회에서 작업 상태를 확인할 수 있다. 완료 전에
보낸 오래된 상태 조회가 완료 결과를 덮어쓰지는 않는다.

파일 복제, 대상 폴더로의 이동과 현재 위치에 새 폴더를 만드는 동작도 컨테이너 작업으로 위임한다.
이동 대상은 컨테이너 기준 상대 폴더이며, 선택이 변경되면 열린 이동 입력을 취소한다.
Deleted에서 영구 삭제는 선택 항목을 명시적으로 확인한 뒤에만 요청한다. 내부
메타데이터와 미리보기는 독립 항목으로 조작하지 않고 컨테이너의 파일 조작 규칙을
따른다.

현재 페이지에서 연속된 여러 행을 선택하면 각 파일을 별도 지속 작업으로 제출한다.
열기와 이름 변경은 단일 선택에서만 제공하며, 영구 삭제 확인 중 선택이 바뀌면
확인을 취소한다. 각 작업의 거절·실패 및 전송 결과가 불확실한 항목은 나중의 성공에
가려지지 않도록 별도로 남긴다. 이 선택 범위는 현재 페이지의 연속 행이며, 비연속
선택과 페이지를 넘나드는 선택은 표에서 아직 제공하지 않는다. 오류 표시는 최근
128건을 탐색할 수 있으며 오래된 오류가 한도를 초과하면 생략된 건수를 표시한다.

목록과 가상 그리드는 동일한 현재 페이지를 사용하며, 그리드는 여러 항목을
개별 선택할 수 있다. 표시 형식이나 페이지를 바꿀 때 이전 선택은 해제한다.
그리드는 파일 종류 아이콘과 파일명·종류·크기를 표시하고, 이미지 파일은 미리보기로 아이콘을 대신한다.

Models에서는 운영체제 파일 선택기로 여러 safetensors 모델을 고를 수 있다. 선택한
경로는 데몬의 기존 모델 가져오기 작업에 전달하고 원본은 그대로 둔다. 작업 수락과
진행·완료를 구분하며, 선택기나 연결이 열린 동안 대상 드라이브가 바뀌면 제출하지
않는다. Files에서는 운영체제 선택기로 고른 일반 파일을 현재 폴더에 복사하도록
데몬에 요청한다. 파일별로 별도 지속 작업을 만들며 원본과 내부 부속 자료의 처리는
컨테이너가 담당한다. 선택기가 열려 있는 동안 드라이브 또는 폴더가 바뀌면 요청하지
않는다. 지원되는 원본의 정규 경로를 사용하며, 원본을 삭제하거나 이동하지 않는다.

별도 이관용 화면의 현재 폴더 검색은 입력 후 Search로 적용하며, 이름·날짜·종류·크기 버튼을 다시 누르면
정렬 방향이 바뀐다. 필터와 정렬은 데몬의 비동기 디렉터리 모델에 전달되고 페이지
전체에 적용된다. 다른 폴더로 이동하면 검색어는 지운다.

macOS의 Open은 데몬이 선택 파일의 목록 소속과 가용성을 확인한 결과를 운영체제에
전달한다. 원격 원본 준비는 컨테이너 모델의 기존 요청을 사용하며, 사용자가 다른
폴더로 이동한 뒤 도착한 결과는 열지 않는다. 이 요청의 수락은 전문 앱에서의 저장
또는 판본 확정을 뜻하지 않는다. 자동 시험은 OS 파일 열기를 모의 콜백으로 대체한다.

macOS Society 빌드에는 이 실행 파일이 포함되며 기존 앱의 `View > Files (LVUI
preview)`에서 별도 창으로 열 수 있다. 기존 1.0 Storage 진입점의 소스는 유지된다. 데몬을 찾을
때 `SOCIETY_LOCAL_BROKER_DIR`을 사용하고 지정되지 않으면 사용자 홈의 기존
브로커 경로를 사용한다. 연결이 끊기면 Reconnect로 다시 연결할 수 있으며 자동
재접속은 아직 제공하지 않는다.

목록의 비연속 다중 선택·미리보기 등 기존 파일 화면의
나머지 기능은 이관용 화면에 아직 없다. 이 실행 파일은 기존 Society의 기본
진입점이나 설치 대체물이 아니다. 브로커와 뷰모델의 시험은 격리된 소켓과
임시 컨테이너를 사용하며, 운영체제 창을 열거나 사용자의 실제 파일을 조작하지 않는다.

## macOS 이관 구성 빌드

아래 명령은 현재 작업공간의 네이티브 선택기용 LVUI·iiGUI 의존성과 로컬 iiSDK를
사용한다. 실제 제품 설치나 GUI 실행은 포함하지 않는다.

```sh
cmake -S App/Society/Native -B build/native-society \
  -DLVUI_DIR="$PWD/resources/dependencies/lvui-native-model-chooser/lib/cmake/LVUI" \
  -DiiGUI_DIR="$PWD/resources/dependencies/iigui-native-model-chooser/lib/cmake/iiGUI" \
  -DiiSDKCore_DIR="$HOME/.local/SDK/iiSDKCore/lib/cmake/iiSDKCore" \
  -DiiNetwork_DIR="$HOME/.local/SDK/iiNetwork/lib/cmake/iiNetwork" \
  -DiiJson_DIR="$HOME/.local/SDK/iiJson/lib/cmake/iiJson" \
  -DiiSocietyContainer_DIR="$PWD/../../SDK/iiSocietyContainer/build/lvui-app-stage/lib/cmake/iiSocietyContainer" \
  -DiiFileProviderCatalog_DIR="$PWD/resources/dependencies/catalog-compat/lib/cmake/iiFileProviderCatalog" \
  -DQt6_DIR="/Volumes/Storage/Qt/6.8.3/macos/lib/cmake/Qt6" \
  -Dlunasvg_DIR="$PWD/resources/dependencies/iigui-native-model-chooser/lib/cmake/lunasvg" \
  -Dplutovg_DIR="$PWD/resources/dependencies/iigui-native-model-chooser/lib/cmake/plutovg" \
  -DCMAKE_PREFIX_PATH="$HOME/.local/SDK/iiFileProvider;$HOME/.local/SDK/iiJob;$HOME/.local/SDK/Vulkan;$HOME/.local/SDK/iiColorManager"
cmake --build build/native-society
ctest --test-dir build/native-society --output-on-failure
```

위 `iiSocietyContainer_DIR`은 `FileJobService`가 포함되도록 작업공간에서 빌드하고
스테이징한 SDK 패키지를 가리킨다. 이 테스트 구성에서만 데몬 측 Qt Core·Network를
함께 링크한다. LVUI 실행 파일 자체는 해당 Qt 테스트 의존성을 링크하지 않는다.

이 문서에 기술된 단계가 존재하는 것만으로 기존 Society 전체의 전환, 기존 기능과의
동등성, 설치 또는 실제 운영체제의 GUI 검증이 끝난 것은 아니다. 기존 제품 경로는
필요한 화면 및 데이터 경계가 연결되고 검증될 때까지 보존한다.

## 2026-12-09 전체 선택과 단축키 제약

표의 문맥 메뉴에 Select all을 추가했다. 현재 페이지에 행이 있고 아직 모두 선택되지 않았을 때만 활성화하며, 첫 행을 기준점으로 마지막 행까지 표 컨트롤러의 범위를 넓힌 뒤 기존 범위 선택과 같은 경로로 선택 경로를 갱신한다. 따라서 복사·이동·휴지통 이동·복원·영구 삭제는 기존 파일별 작업으로 제출된다. 격자에서는 이 항목을 쓰지 않으며 iiGUI 컬렉션 탐색의 Command/Ctrl+A를 사용한다.

표의 비연속 선택은 LVUI `TableController`의 선택이 기준점과 현재 위치 한 쌍이어서 Society만으로 표현할 수 없다. 파일 복사·붙여넣기·삭제 단축키는 iiGUI가 처리되지 않은 키를 앱에 전달하지 않고, 앱 메뉴 단축키가 입력 초점과 무관하게 실행되므로 연결하지 않았다. 앱 메뉴에 Command+C·V를 걸면 도구 막대 검색창과 이름 변경·이동 입력창의 텍스트 복사·붙여넣기를 가로챈다. 두 기능은 LVUI 표의 추가 선택과 iiGUI의 초점 인식 단축키가 제공된 뒤 연결한다. 요청 내용은 [iiSDK 요청 명세](SDK-Requests-Storage-Selection.md)에 정리했다.

`Society.NativeFilesViewModel`의 전체 선택 검사는 행이 없을 때 무시, 범위의 시작·끝, 단일 항목 동작 비활성화, 표 순서대로 제출, 격자 전환 후 비활성화를 확인한다. 2026-12-09 macOS arm64 `build/`에서 Society 앱 대상과 함께 빌드했고 `Society.NativeFilesViewModel`, `Society.StorageMainView`, `Society.NativeLVUISyntax`가 통과했다. 실제 운영체제 창에서 표의 선택 강조가 즉시 갱신되는지는 확인하지 않았다.

## 2026-12-09 격자 미리보기와 선택 상세 정보

격자가 표시될 때 현재 페이지의 이미지 파일(png, jpg, jpeg, gif, webp, bmp, tif, tiff, heic, 대소문자 무시)만 골라 기존 `directoryResolve` 요청으로 데몬에 절대 경로를 받는다. 응답의 세대·리비전과 항목 수가 요청과 같고 모든 경로가 정규화된 절대 경로일 때만 Apps 호스트의 `onThumbnails`에 행 ID와 경로를 넘긴다. 호스트는 Qt 전역 스레드 풀에서 심벌릭 링크가 아니고 64 MiB 이하이며 한 변이 16384픽셀 이하인 이미지만 축소 해독하고, 결과를 UI 실행기로 돌려 `setGridThumbnail`에 전달한다. 뷰모델은 현재 페이지의 행 ID에만 미리보기를 붙이므로 페이지·폴더·개정이 바뀐 뒤 도착한 결과는 버린다. 표 보기에서는 미리보기를 요청하지 않는다. 진행 중인 해독을 중단하는 취소는 없으며, 화면이 사라지면 남은 항목은 해독하지 않는다.

선택 상세 정보는 하단 상태 줄에 표시하며 별도 높이를 쓰지 않는다. 한 항목을 선택하면 항목 수 대신 이름·종류·크기·수정 시각·컨테이너 기준 경로를 보이고, 여러 항목이면 선택 개수만 보인다. 값은 이미 받은 디렉터리 페이지의 것이며 추가 요청을 하지 않는다. 격자 칸 높이는 미리보기를 위해 180으로 늘렸다.

`Society.NativeFilesViewModel`의 미리보기·상세 정보 검사는 단일·범위 선택의 상세 값, 표에서의 미요청, 이미지 파일만의 해석 요청, 상대 경로 응답 거부, 검증된 경로 전달, 오래된 행 ID와 빈 이미지 무시, 새 페이지 이후의 이전 결과 폐기와 재요청을 확인한다. 실제 이미지 해독과 운영체제 창에서의 표시 모양은 확인하지 않았다.

---
수정: Society 관리자 (Grok Bot) · 2026-12-09 20:30 KST · 표 전체 선택과 단축키 제약 기록
수정: Society 관리자 (Grok Bot) · 2026-12-09 20:50 KST · 격자 미리보기와 선택 상세 정보 기록

## 2026-12-09 파일 공유

표와 격자의 문맥 메뉴에 Share…를 추가했다. 삭제됨 영역이 아닌 곳에서 하나 이상 선택하면 활성화되고, 복사·Finder 표시와 같은 `directoryResolve` 경로로 데몬이 검증한 절대 경로만 받은 뒤 macOS `NSSharingServicePicker`를 포인터 위치에 연다. AirDrop·메일·메시지 등 전송은 운영체제가 맡는다. 응답 전에 선택이 바뀌면 결과를 버린다. macOS 외 플랫폼은 아직 공유를 제공하지 않는다는 오류를 상태 줄에 표시한다.

같은 계정 기기 사이의 파일은 별도 공유 동작 없이 기존 경로로 오간다. 컨테이너의 `Files/`는 iiSocietyHelper `Sync::Controller`·`Replica`가 같은 계정으로 페어링된 기기와 양방향 복제하고, 다른 기기의 Files는 `Sync::RemoteFiles`로 둘러보고 이 컨테이너의 Files로 내려받을 수 있다. 특정 기기를 골라 보내는 밀어넣기는 SDK에 없으며 [계획 3.3](Society-1.0-Plan.md)에 필요한 내용을 적었다.

`Society.NativeFilesViewModel`은 처리기가 없을 때 비활성화, 여러 항목 선택 시 활성화, 데몬 경로 검증 후 전달을 확인한다. 실제 창에서 공유 시트가 열리는지는 확인하지 않았다.

## 2026-12-09 비연속 선택, 편집 단축키, 기기로 보내기

표 컨트롤러를 LVUI `TableSelectionMode::rows`로 바꿨다. Cmd/Ctrl+클릭은 행을 토글하고 Shift+클릭은 기준 행부터 범위를 넓히며, 선택 경로는 컨트롤러의 행 집합을 표 순서로 따른다. Select all과 Cmd/Ctrl+A는 `select_all()`을 쓴다. 범위만 넘겨 호출하는 기존 경로는 기준 행 클릭과 Shift 클릭으로 컨트롤러에 반영한다.

표와 격자에 `onEditCommand: vm.editCommand`를 연결했다. 복사는 기존 Copy, 붙여넣기는 Paste, 삭제는 삭제됨 영역 밖에서 Move to Deleted, 삭제됨 영역에서 Delete permanently… 확인창을 연다. 잘라내기는 파일 동작으로 쓰지 않는다. 입력 필드에 초점이 있으면 iiGUI가 명령을 넘기지 않으므로 텍스트 복사·붙여넣기는 그대로이다. 앱 메뉴 단축키는 걸지 않았다.

표·격자 문맥 메뉴에 Send to device…를 추가했다. 연결된(피어가 있는) 기기가 있고 삭제됨 영역이 아닌 곳에서 선택하면 활성화된다. 시트에서 기기를 고르면 `directoryResolve`로 데몬이 검증한 절대 경로를 받고 `storageNetworkUpload {peer, files}`를 보낸다. 데몬은 기기 연결과 진행 중 전송을 확인하고, `NetworkDriveController::uploadFiles`가 각 파일이 이 컨테이너 Files 안의 심벌릭 링크가 아닌 일반 파일인지 다시 확인한 뒤 iiSocietyHelper `RemoteUpload`로 한 개씩 보낸다. 상대 기기 Files의 최상위에 같은 이름으로 만들며 이미 있으면 실패로 알린다. 호스트 쪽은 `uploadingFilesHandler`로 기존 Files 처리기를 감쌌다(LAN·서버 피어 두 경로).

`Society.NativeFilesViewModel`의 새 검사는 토글한 두 행만 삭제·복사되는지, 잘라내기 무시, 연결 기기 유무에 따른 활성화, 시트 선택 후 경로 해석과 `storageNetworkUpload` 전송을 확인한다. 2026-12-09 macOS arm64 `build/`에서 Society·SocietyDaemon과 관련 시험을 빌드했고 `Society.NativeFilesViewModel`, `Society.StorageMainView`, `Society.NativeLVUISyntax`, `Society.NativeStorageNetwork`, `Society.NetworkDrive`, `Society.Drive`, `Society.NetworkRuntimeAbi`가 통과했다. 실제 두 기기 사이의 전송과 운영체제 창의 키 입력은 확인하지 않았다.

## 2026-12-11 간소화 이전 Files 화면 복원

[간소화 이전 Society Figma의 Storage 화면](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=39-876)을 기준으로 LVUI와 iiGUI로 Files 화면을 다시 구성했다. 기존 Storage 내 다른 영역과 서비스 연결은 유지한다.

- 탐색 영역, 목록·격자 전환, 정렬 메뉴, 즉시 검색, 파일 표, 선택 상세 패널과 하단 상태·위치를 복원했다. 넓은 화면에서는 상세 패널을 표시하고 좁은 화면에서는 목록 공간을 우선한다. 격자는 정사각형 미리보기와 파일명을 사용한다.
- 목록과 격자를 전환할 때 선택과 상세 정보를 유지한다. 정렬·검색 또는 같은 폴더의 새 리비전에서 선택 경로가 새 목록 구간에 실제 존재하면 해당 행이나 격자 키를 다시 선택하고, 사라진 항목과 다른 컨테이너의 선택은 복원하지 않는다. 수정 시각은 호스트가 현지 시간으로 표시한다.
- 행과 격자 항목의 더블 클릭 및 Enter는 기존 데몬의 파일 활성화 경로를 사용한다. 스페이스바는 선택된 로컬 파일의 빠른 미리보기를 열고 닫는다. 입력 필드, 디렉터리와 원격 파일에는 미리보기 단축키를 적용하지 않는다.
- 단일 로컬 파일은 데몬이 정규화된 절대 경로를 확인한 뒤 기존 `DirectoryLocation`과 파일 제공자의 준비 경로에서 생성일, 내용, 미리보기와 제공 가능한 분류·관리 메타데이터를 비동기로 읽는다. 선택·컨테이너·세대·리비전이 바뀌면 늦은 결과를 버린다. 원격 파일을 상세 정보나 미리보기만을 위해 다운로드하지 않는다. 제공되지 않은 정보는 만들어내지 않는다.
- 데몬의 64개 단위 응답은 세대·리비전·순서와 항목 수를 확인한 뒤 조합해 한 목록으로 게시한다. 일반적인 큰 폴더에서도 64개마다 이동할 필요가 없다. iiGUI 표와 LVUI 컬렉션의 최대 65,536행을 넘는 경우에만 Previous·Next로 구간을 이동하며, 선택 복원은 현재 구간에 존재하는 항목으로 한정한다.
- 격자 이미지는 한 번에 최대 64개 경로만 해석한다. 처음에는 최대 64개를 미리 요청할 수 있고, 표시 범위가 바뀌면 필요한 새 항목을 우선 요청한다. 진행 중인 파일 경로 해석도 64개씩 나누며, 전체 응답이 검증되기 전에는 복사·공유 동작을 실행하지 않는다. 파일 변경과 기기 전송은 기존 서비스 한도에 맞춰 선택을 64개 이하로 제한하고 상태 줄에 알린다.

macOS arm64에서 iiSDKBuilder로 Society·Daemon·Uninstaller를 빌드했다. Society 관련 CTest 10건과 준비·정리 2건, LVUI·iiGUI 표와 컬렉션 CTest 10건, 기존 파일 정보 공급자의 지정 테스트가 통과했다. 130개 항목의 연속 표·격자와 미리보기, 대량 복사의 분할·취소, 65,536행 한도와 그 다음 구간도 자동 검사했다. 위젯 검사는 창 없이 합성 입력을 사용했으며 실제 운영체제 창의 모양·입력, 다른 운영체제와 실제 원격 서비스는 확인하지 않았다. 기존 파일 정보 공급자 검사는 프로젝트의 iiSharedCanvas 런타임 경로를 명시해 실행했다.

## 2026-12-11 Files 리본 복원

[원본 Figma의 Files 리본](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1379-10370)을 파일 목록과 선택 상세 패널 위에 배치한다. Home, Share, View, Manage, Add, Search 탭과 원본의 명령 그룹·구분선을 LVUI 탭, 버튼, 구분선으로 구성한다. 좁은 창에서는 탭과 명령 그룹을 각각 가로로 스크롤한다. 사진·모델·원격 기기 화면에서는 Files 리본을 숨기고 해당 화면의 전체 높이를 유지한다. 탭과 명령 아이콘은 기존 Workspace LVUI 아이콘 리소스를 Storage 호스트의 아이콘 공급자에 추가해 사용한다.

원본에서 선택 탭은 녹색 배경을 갖지만 현재 LVUI의 밑줄형 Tab은 선택 배경 없이 기본 파란 밑줄을 사용한다. 앱에서 컴포넌트를 덮어쓰지 않았으므로 이 선택 표시의 시각적 차이는 남아 있다.

- Home의 복사·붙여넣기, 경로 복사, 이동, 이름 변경, 삭제, 새 폴더, 파일 가져오기, 복제, 열기와 선택 명령을 기존 파일 경계에 연결한다. Copy path는 현재 선택을 데몬이 검증한 절대 경로로 해석한 다음 호스트 클립보드에 텍스트로 전달하며, 선택·세대·리비전이 바뀐 뒤의 응답은 버린다.
- 표와 격자의 전체 선택·해제는 실제 선택 컨트롤러와 뷰모델을 함께 갱신한다. 선택 반전은 격자와 최대 256개 행의 표에서 제공한다. 표 컨트롤러의 개별 행 전환 비용을 제한하기 위해 더 큰 표에서는 반전 명령을 비활성화한다.
- Share의 공유는 기존 시스템 공유 경로를 사용하며 Send copy는 연결된 기기로 보내는 기존 시트를 연다. View의 목록·격자, 정렬, 새로고침, 로컬 파일 미리보기와 상위 폴더는 기존 동작을 사용한다. Add의 파일 가져오기와 새 폴더도 같은 파일 서비스를 사용한다.
- Search 입력과 Reset은 파일 도구 막대 및 데몬의 현재 폴더 검색 조건과 동기화한다. 현재 폴더는 공급자의 실제 경로로 표시한다. Cut, Copy to, Open with, Properties, 파일 유형 필터, 링크·접근 권한, 버전 기록, 프로젝트 등 아직 대응 서비스나 동작이 없는 명령은 비활성화한다. 이러한 명령은 기능이 구현된 것으로 표시하지 않는다.

`Society.NativeFilesViewModel`은 탭별 명령과 활성 상태, 표·격자 선택, 검증된 경로 복사와 오래된 응답 폐기, 검색과 폴더 변경을 검사한다. `Society.StorageMainView`는 창 없는 LVUI 위젯 트리에서 리본 배치, 탭 전환, 전체 선택과 선택 해제 버튼을 검사한다. 실제 운영체제 창에서의 시각적 결과와 원격 서비스는 이 검사 범위에 포함되지 않는다.

2026-12-11 macOS arm64에서 최종 변경을 포함한 iiSDKBuilder의 Society·Daemon·Uninstaller 빌드와 패키지 생성이 성공했다. 관련 CTest 13건과 준비·정리 2건이 통과했고 리본에서 참조하는 아이콘 59종이 기존 Workspace 아이콘 리소스에 있는지 확인했다. 생성된 앱을 실행하거나 설치하지 않았다.

## 2026-12-12 Photos와 Generation History 갤러리

[Photos](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1408-7607)와 [Generation History](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1408-8126)를 LVUI의 정사각형 가상 격자로 표시한다. 제목 행의 제목 없는 슬라이더 오른쪽에 더보기 버튼을 배치하고, 셀 사이는 가로·세로 모두 2 px이다. 슬라이더는 56–400 범위의 요청 크기로 열 수를 정하며, 남은 폭을 열에 나누므로 실제 셀의 가로·세로 길이는 요청값과 다를 수 있다. 창 크기와 슬라이더 변화는 실제 표시 영역과 함께 반영한다.

- Photos는 iiPhotoLibrary의 현재 사진·동영상 행과 공급자가 만든 미리보기를 사용한다. 클릭은 기존 미리보기 정보 시트를 열고, 우클릭은 해당 사진 하나를 선택한 뒤 Preview, View original, Copy, Duplicate, Share, Get info와 Move to trash를 표시한다. Preview와 Get info는 이미지와 메타데이터가 있는 같은 정보 시트를 사용한다. 원본 열기·복사는 기존 공급자가 준비한 열람용 파일을 사용하며, 준비할 수 없으면 실제 오류를 표시한다.
- Photos 더보기 메뉴는 기존 사진 라이브러리 연결, 파일 추가와 새로고침을 유지하며 클립보드 파일 붙여넣기를 기존 사진 추가 경계로 보낸다. 현재 사진 공급자의 단일 선택 및 기능 범위에 따라 Open with, Show in folder, Rename, Move to, Select all과 Share는 비활성화한다. 원본의 사전 가용성은 현재 사진 뷰모델이 제공하지 않으므로 원본 준비 실패는 실행 후 상태로 알린다.
- Generation History는 기존 데몬이 확인한 `Generation History/` 바로 아래의 이미지 파일을 표시하고 내부 JSON과 이전 폴더는 제외한다. 썸네일과 선택 파일의 상세 정보는 현재 폴더의 세대·리비전을 확인해 요청하며, 선택이 바뀐 뒤 도착한 결과는 버린다. 우클릭은 대상 하나만 선택하고 기존 열기·위치 표시·복사·복제·이름 변경·이동·휴지통 작업에 연결한다. 더보기의 전체 선택은 현재 표시 구간에 적용하며 파일 변경은 기존 64개 선택 한도를 따른다.
- 생성 정보와 프롬프트는 공급자가 실제로 제공한 비어 있지 않은 메타데이터에서만 활성화한다. Generation History의 Open with와 Paste는 현재 대응 경로가 없어 비활성화한다. 파일 열기와 시스템 파일 관리자의 위치 표시는 macOS 네이티브 경계가 구현되어 있으며, 해당 경계가 없는 플랫폼은 미지원 오류를 반환한다. 갤러리의 로딩·오류·구간 이동이 필요할 때 상태 영역을 표시한다.

2026-12-12 macOS arm64에서 `build/` 전체 빌드와 iiSDKBuilder의 Society·Daemon·Uninstaller 릴리스 빌드 및 패키지 생성이 성공했다. 갤러리, 앱 셸, LVUI 패키지, 파일 데몬·탐색·작업과 사진 연동에 관한 CTest 23건과 가짜 사진 공급자를 사용하는 선택 사례 9건이 통과했다. 헤드리스 위젯 검사는 80개 사진의 스크롤, 실제 공급자 미리보기의 렌더러 전달, 빈 보관함, 슬라이더, 2 px 간격, 우클릭 대상과 늦은 메타데이터 폐기를 확인한다. 실제 Society 앱과 사용자 사진·계정, 다른 운영체제는 실행하거나 검증하지 않았으며 설치본도 갱신하지 않았다.

## 작성·변경 기록

- 변경: Grok Bot (Society 관리자) | 2026-12-09T20:30:00+09:00 | 표 전체 선택, 격자 선택 동작과 SDK 의존 단축키 제약 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-09T20:50:00+09:00 | 격자 이미지 미리보기, 선택 상세 정보와 검증 범위 기록, SDK 요청 명세 연결
- 변경: Grok Bot (Society 관리자) | 2026-12-09T21:10:00+09:00 | 문맥 메뉴 Share…(macOS 공유 시트)와 같은 계정 기기 간 기존 전송 경로 기록
- 변경: Grok Bot (Society 관리자) | 2026-12-09T22:50:00+09:00 | 표 비연속 선택, 표·격자 편집 단축키, Send to device…와 검증 범위 기록
- 변경: Codex | 2026-12-11T09:31:36+09:00 | 간소화 이전 Files 화면과 입력·상세 정보, 검증 범위 기록
- 변경: Codex | 2026-12-11T09:54:06+09:00 | 내부 페이지를 연속 목록으로 조합하고 대량 선택·미리보기 한도 기록
- 변경: Codex | 2026-12-11T10:18:48+09:00 | Figma Files 리본, 명령 연결과 지원 범위 기록
- 변경: Codex | 2026-12-11T10:29:20+09:00 | 선택 탭의 시각 차이와 최종 빌드·회귀 결과 기록
- 변경: Codex | 2026-12-12T10:17:24+09:00 | Photos·Generation History 갤러리, 메뉴 지원 범위와 검증 결과 기록

---
수정: Codex (OpenAI Codex) · 2026-12-11 09:31 KST · 이전 Storage 화면 복원 내용과 검증 범위 추가
수정: Codex (OpenAI Codex) · 2026-12-11 09:54 KST · 연속 목록과 검증된 구간·선택 제한 반영
수정: Codex (OpenAI Codex) · 2026-12-11 10:18 KST · Files 리본의 배치·명령·검사 범위 추가
수정: Codex (OpenAI Codex) · 2026-12-11 10:29 KST · LVUI 탭 표시 차이와 최종 검증 결과 기록
수정: Codex (OpenAI Codex) · 2026-12-12 10:17 KST · 사진과 생성 기록 갤러리 구현 및 검증 기록

Windows에서 데몬이 반환한 파일 경로는 슬래시를 사용할 수 있다. 기본 앱으로 열기와
파일 관리자에 위치 표시를 요청하기 전에 Windows 셸의 기본 경로 구분자로 변환한다.
절대 경로, 유효한 UTF-8, 실제 파일 존재와 기존 장치 경로 거부 검사는 유지한다.
회귀 검사는 한글·공백과 슬래시가 포함된 실제 파일 경로를 셸이 해석하는지 확인한다.

파일 격자의 각 항목은 자체 작업 메뉴를 갖는다. 메뉴를 열 때 현재 페이지와 디렉터리
리비전에 속한 항목을 확인하고, 선택되지 않은 항목이면 그 항목만 선택한다. 이미 선택된
항목이면 여러 항목 선택을 유지한다. 오래된 항목 키는 현재 선택을 바꾸지 못한다.
뷰모델 회귀 검사의 가상 절대 경로는 Windows와 POSIX 환경에 맞게 구성한다.
