import json
import socket
import time
from typing import Optional


class SocketClient:
    def __init__(self, host="127.0.0.1", port=45873, timeout=5.0,
                 resend_interval=0.5):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.resend_interval = resend_interval
        self.sock: Optional[socket.socket] = None
        self.reader = None
        self.last_label: Optional[str] = None
        self.last_sent_time = 0.0
        self.last_turn_id = None

    def connect(self, retry=True, retry_delay=1.0) -> bool:
        self.close()
        while True:
            try:
                self.sock = socket.create_connection(
                    (self.host, self.port), timeout=self.timeout
                )
                self.reader = self.sock.makefile("r", encoding="utf-8")
                print(f"[SocketClient] C 서버 연결: {self.host}:{self.port}")
                return True
            except OSError as error:
                self.close()
                if not retry:
                    print(f"[SocketClient] 연결 실패: {error}")
                    return False
                print(f"[SocketClient] 서버 대기: {retry_delay}초 후 재시도")
                time.sleep(retry_delay)

    def _exchange(self, message) -> Optional[dict]:
        if self.sock is None or self.reader is None:
            return None
        try:
            wire = json.dumps(message, ensure_ascii=False) + "\n"
            self.sock.sendall(wire.encode("utf-8"))
            reply = self.reader.readline(4097)
            if not reply.endswith("\n"):
                raise ConnectionError("서버 응답이 끊겼거나 크기를 초과했습니다.")
            result = json.loads(reply)
            if (not isinstance(result, dict)
                    or type(result.get("ok")) is not bool
                    or type(result.get("active")) is not bool
                    or type(result.get("player")) is not int
                    or result["player"] not in (0, 1)
                    or any(type(result.get(key)) is not int or result[key] < 0
                           for key in ("turn_id", "start_ms", "deadline_ms"))):
                raise ValueError("유효하지 않은 게임 상태 응답입니다.")
            return result
        except (OSError, ValueError) as error:
            print(f"[SocketClient] 전송 오류: {error}")
            self.close()
            return None

    def poll_state(self, hand_detected=False) -> Optional[dict]:
        if type(hand_detected) is not bool:
            raise ValueError("hand_detected는 bool이어야 합니다.")
        if self.sock is None and not self.connect(retry=False):
            return None
        return self._exchange({"type": "poll", "hand_detected": hand_detected})

    def send_label(self, label: str, turn_id=None, captured_ms=None,
                   sequence_start_ms=None) -> Optional[dict]:
        if not isinstance(label, str) or not label:
            return None
        if len(label.encode("utf-8")) > 31 or any(ord(ch) < 32 for ch in label):
            raise ValueError("label은 제어문자 없는 UTF-8 문자열(최대 31바이트)이어야 합니다.")
        if turn_id is None:
            state = self.poll_state()
            if state is None or not state["active"]:
                return None
            turn_id = state["turn_id"]
        now = time.monotonic()
        if (label == self.last_label and turn_id == self.last_turn_id
                and now - self.last_sent_time < self.resend_interval):
            return None
        if captured_ms is None:
            captured_ms = time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1_000_000
        if sequence_start_ms is None:
            sequence_start_ms = captured_ms
        result = self._exchange({"label": label, "turn_id": turn_id,
                                 "captured_ms": captured_ms,
                                 "sequence_start_ms": sequence_start_ms})
        if result is not None and result["ok"]:
            self.last_label = label
            self.last_turn_id = turn_id
            self.last_sent_time = time.monotonic()
        return result

    def reset_state(self) -> None:
        self.last_label = None
        self.last_sent_time = 0.0
        self.last_turn_id = None

    def close(self) -> None:
        if self.reader is not None:
            try:
                self.reader.close()
            except OSError:
                pass
            self.reader = None
        if self.sock is not None:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None
        self.reset_state()

    def __enter__(self):
        self.connect(retry=True)
        return self

    def __exit__(self, exc_type, exc_val, exc_tb):
        self.close()


def main():
    try:
        with SocketClient() as client:
            while True:
                label = input("전송할 자모 (q: 종료): ")
                if label == "q":
                    break
                print("C 응답:", client.send_label(label))
    except (EOFError, KeyboardInterrupt):
        pass


if __name__ == "__main__":
    main()
