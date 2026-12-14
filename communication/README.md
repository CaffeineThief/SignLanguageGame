# AI 소켓 통신

같은 라즈베리파이의 `127.0.0.1:45873`에서 Python 클라이언트와 C 서버가 통신한다.
UTF-8 JSON 한 개에 줄바꿈 `\n`을 붙인다. 한 줄 최대 4096바이트다.

## 메시지

Python은 촬영 전에 현재 게임 상태를 조회한다.

```json
{"type":"poll","hand_detected":true}
```

C 응답 예시(시각은 동일 기기의 CLOCK_MONOTONIC 밀리초):

```json
{"ok":true,"turn_id":12,"player":0,"active":true,"start_ms":100000,"deadline_ms":115000}
```

- `player`: 0=1P(영상 왼쪽), 1=2P(영상 오른쪽).
- `active`: 현재 답변을 받는지 여부. 대기·음성 안내·일시정지·종료 시 false.
- `turn_id`: 답변 구간마다 달라진다. 일시정지·재개·리셋도 이전 구간을 무효화한다.
- `hand_detected`: Python이 앞서 분석한 최근 카메라 프레임에서 손 랜드마크를 검출했는지 전달한다. false이면 기존 검출을 즉시 지우지 않고, C는 마지막 true 이후 1초가 지나면 손 검출 상태를 만료한다.

Python은 매 프레임 전 상태 조회에 직전 프레임의 검출 결과를 포함한다. C는 이 상태를 LED 표시용으로만 사용하며, 손이 검출된 경우 답변 턴 동안 초록 LED를 점멸하고 1초 이상 검출이 없으면 대기 노랑으로 전환한다.

Python은 인식 결과에 **촬영 당시의** 턴 정보를 그대로 붙인다.

```json
{"label":"ㄱ","turn_id":12,"captured_ms":101000,"sequence_start_ms":100500}
```

`sequence_start_ms`는 연속 3회 판정에 사용한 입력 영상들 중 가장 오래된 시각이다.
센서의 `SensorTimestamp`는 CLOCK_BOOTTIME이므로 Python에서 CLOCK_MONOTONIC으로 환산한다.
C는 현재 턴과 일치하며 입력 영상 전체가 답변 구간 안에 있고, 결과가 마감 전에 도착했을 때만 보관한다.
응답은 항상 위 상태 객체에 `ok`를 포함한다. false는 형식 오류 또는 비활성/오래된 결과다.
`ok`는 정답 여부가 아니다. 정답 비교는 `main.c`가 수행한다.

## C API

```c
#include "communication/AIClient.h"

if (!ai_client_start(45873)) return 1;
ai_client_set_turn(turnId, currentPlayer, true, turnStart, turnDeadline);

AIResult result;
if (ai_client_pop_result(&result)) {
    // main.c에서 상태·턴 ID·시각을 다시 확인한 뒤 judgeAnswer(result.label).
}
ai_client_stop();
```

- `start/stop`은 게임 메인에서만 호출한다.
- `pop_result()`는 기다리지 않는다. 최신 결과 하나를 꺼내고 비운다.
- `set_turn()`은 보관 중인 결과를 지운다. 중단할 때 active=false로 호출한다.
- `is_connected()`는 연결 여부와 최근 2초 내 유효 요청 여부를 확인한다.
- 종료는 shutdown으로 recv를 깨운 뒤 worker가 fd를 닫는다.
- JSON은 json-c로 검증한다. label은 빈 문자열·제어문자를 허용하지 않으며 최대 31바이트다.
- Python은 같은 턴의 같은 라벨을 기본 0.5초 간격으로 보낸다. 실패 시 다음 poll에서 재접속한다.
- 카메라는 최대 1초 응답 대기를 사용한다. 장애 시 카메라 화면도 그만큼 지연될 수 있다.

## 단독 검사

SignLanguageGame 폴더에서:

```sh
gcc -std=c11 -Wall -Wextra -pthread tests/socket_server.c \
  communication/AIClient.c \
  communication/SocketManager.c \
  -ljson-c -o /tmp/sign-socket-server
/tmp/sign-socket-server
```

다른 터미널:

```sh
python3 camera/socket_client.py
```

단독 서버는 테스트용 1P 답변 구간을 1시간 열어 둔다. 게임 실행 중에는 함께 실행하지 않는다.
현재 클라이언트와 서버는 같은 프로토콜 버전으로 교체해야 한다. 예전 `label`만 보내는 메시지는 거절한다.

자동 검사:

```sh
python3 tests/test_communication.py
```
