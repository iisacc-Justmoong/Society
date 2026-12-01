# 알림 센터 팝오버

상단 알림 버튼은 알림 목록을 열고 닫는다. 알림의 출처와 본문을 표시하며,
각 항목을 닫거나 전체를 지울 수 있다. 긴 본문은 줄바꿈하고 넘치는 목록은
팝오버 내부에서 스크롤한다. 알림을 지워도 활성 오류가 같은 상태로 반복 발행되면
기존 중복 제거 정책을 유지한다.

화면은 `NativeNotificationCenter.lvui`와 `NativeNotificationCenterViewModel`이
구성하고, 기존 셸은 네이티브 표면을 통해 알림 모델의 스냅샷과 삭제 요청만
연결한다. 목록은 실제 본문 높이를 측정하는 LVUI 가상 목록으로, 표시 영역 주변의
행만 생성한다. 접근성 동작으로 화면 밖 항목을 삭제할 때는 해당 항목을 먼저
표시한다. 터치 화면은 닫기 버튼의 입력 영역을 확대한다.
표시 문구는 기존 알림 팝오버의 번역 문맥을 유지해 뷰모델에 주입한다.
현재 Qt 그리기 어댑터에서는 배경 블러 대신 LVUI의 불투명 표면 폴백을 사용한다.

전체 지우기 또는 마지막 항목 닫기 후에도 팝오버는 열린 상태를 유지한다. 제목과
빈 상태 안내는 위쪽에서 순서대로 배치하고 두 항목 사이에 남는 높이를 분배하지
않는다. 새 항목이 생기면 빈 상태 대신 목록과 전체 지우기를 다시 표시한다. 팝오버는
작은 창에서도 사용 가능한 영역 안에 배치한다. Escape와 팝오버 밖을 누르는 동작은
팝오버를 닫고, 바깥쪽 입력은 원래 대상으로 전달한다.

상태 시안은 Society Figma의 [알림이 있는 상태](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1326-8735)와
[빈 상태](https://www.figma.com/design/vzGhdYpJ2GeyNfwXADJeAu/Society?node-id=1326-8776)이다.

`Society.NativeNotificationCenterView`와 `Society.NotificationPopoverIntegration`은
빈 상태 좌표, 삭제 후 재진입, 키보드와 바깥쪽 닫기, 창 크기 변경, 대량 항목의
가상 스크롤 및 화면 밖 접근성 삭제를 검증한다. `Society.TasksNavigation`과
`Society.QuickGenerate`는 기존 도구모음과 모바일 터치 경로를 검사한다. 이 검사는
헤드리스 자동화 결과이며 실제 운영체제 화면에서 수동으로 확인한 결과는 아니다.
