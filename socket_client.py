import json
import socket


def send_result(connection, reader, label):
    message = json.dumps({"label": label}, ensure_ascii=False) + "\n"
    connection.sendall(message.encode("utf-8"))
    reply = reader.readline(4097)
    if not reply.endswith("\n"):
        raise ConnectionError("응답이 끊겼거나 크기를 초과했습니다.")
    return json.loads(reply)


def main():
    with socket.create_connection(("127.0.0.1", 45873), timeout=5) as connection:
        with connection.makefile("r", encoding="utf-8") as reader:
            while True:
                label = input("전송할 자모 (q: 종료): ")
                if label == "q":
                    break
                print("C++ 응답:", send_result(connection, reader, label))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(f"소켓 통신 실패: {error}")
    except (EOFError, KeyboardInterrupt):
        pass
