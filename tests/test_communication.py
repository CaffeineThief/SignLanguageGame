"""카메라/GPIO 없이 C 서버와 Python 클라이언트를 검사한다."""
import ctypes
import importlib.util
import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import unittest

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location(
    "camera_socket_client", HERE.parent / "camera/socket_client.py"
)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class AIResult(ctypes.Structure):
    _fields_ = [("label", ctypes.c_char * 32), ("turn_id", ctypes.c_longlong),
                ("captured_ms", ctypes.c_longlong), ("sequence_start_ms", ctypes.c_longlong)]


class CommunicationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        library = Path(cls.temp.name) / "libcommunication.so"
        command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
                   "-shared", "-fPIC"]
        if sys.platform == "darwin" and Path("/opt/homebrew/include/json-c").exists():
            command += ["-I/opt/homebrew/include", "-L/opt/homebrew/lib"]
        command += [str(HERE.parent / "communication/AIClient.c"), str(HERE.parent / "communication/SocketManager.c"),
                    "-ljson-c", "-o", str(library)]
        subprocess.run(command, check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.ai_client_start.argtypes = [ctypes.c_int]
        cls.lib.ai_client_start.restype = ctypes.c_bool
        cls.lib.ai_client_pop_result.argtypes = [ctypes.POINTER(AIResult)]
        cls.lib.ai_client_pop_result.restype = ctypes.c_bool
        cls.lib.ai_client_set_turn.argtypes = [ctypes.c_longlong, ctypes.c_int, ctypes.c_bool,
                                             ctypes.c_longlong, ctypes.c_longlong]
        cls.lib.ai_client_set_turn.restype = None
        cls.lib.ai_client_is_connected.restype = ctypes.c_bool
        cls.lib.ai_client_is_hand_detected.restype = ctypes.c_bool
        cls.lib.ai_client_stop.restype = None
        cls.lib.ai_client_clear_label.restype = None

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def setUp(self):
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            self.port = probe.getsockname()[1]
        self.assertTrue(self.lib.ai_client_start(self.port))
        self.start = time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1_000_000 - 10
        self.lib.ai_client_set_turn(7, 0, True, self.start, self.start + 10000)
        self.client = module.SocketClient(port=self.port, timeout=1)
        self.assertTrue(self.client.connect(retry=False))

    def tearDown(self):
        self.client.close()
        self.lib.ai_client_stop()

    def pop(self):
        result = AIResult()
        return result.label.decode() if self.lib.ai_client_pop_result(ctypes.byref(result)) else None

    def packet(self, label):
        now = time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1_000_000
        return {"label": label, "turn_id": 7, "captured_ms": now, "sequence_start_ms": now}

    def raw(self, message):
        self.client.sock.sendall(message)
        return json.loads(self.client.reader.readline())["ok"]

    def test_client_throttle_clear_and_reconnect(self):
        self.assertEqual(self.client.send_label("ㄱ")["ok"], True)
        self.assertEqual(self.pop(), "ㄱ")
        self.assertIsNone(self.pop())
        self.assertIsNone(self.client.send_label("ㄱ"))
        self.client.reset_state()
        self.assertEqual(self.client.send_label("ㄱ")["ok"], True)
        self.lib.ai_client_clear_label()
        self.assertIsNone(self.pop())
        self.client.close()
        self.assertTrue(self.client.connect(retry=False))
        self.assertEqual(self.client.send_label("ㄱ")["ok"], True)
        self.assertEqual(self.pop(), "ㄱ")

    def test_json_validation_and_utf8(self):
        self.assertEqual(self.raw((json.dumps(self.packet("ㄱ")) + "\n").encode()), True)
        self.assertEqual(self.pop(), "ㄱ")
        bad = [b'not json', b'{}', b'{"label":1}', b'{"label":""}',
               b'{"label":"x"} garbage', b'{"label":"x",}',
               b'{"label":"\\u0000"}', b'{"label":"\\n"}',
               b'{"label":"\xff"}', b'{"label":"' + b'x' * 32 + b'"}']
        for message in bad:
            with self.subTest(message=message):
                self.assertEqual(self.raw(message + b'\n'), False)
                self.assertIsNone(self.pop())

    def test_framing_and_size_limit(self):
        message = (json.dumps(self.packet("ㅟ"), ensure_ascii=False) + "\n").encode()
        for byte in message:
            self.client.sock.sendall(bytes([byte]))
        self.assertEqual(json.loads(self.client.reader.readline())["ok"], True)
        self.assertEqual(self.pop(), "ㅟ")
        self.client.sock.sendall((json.dumps(self.packet("a")) + "\n" + json.dumps(self.packet("b")) + "\n").encode())
        for _ in range(2):
            self.assertEqual(json.loads(self.client.reader.readline())["ok"], True)
        self.assertEqual(self.pop(), "b")
        self.assertEqual(self.raw(json.dumps(self.packet("x")).encode().ljust(4096) + b'\n'), True)
        self.assertEqual(self.pop(), "x")
        self.client.sock.sendall(b'x' * 4097)
        self.assertEqual(self.client.reader.readline(), "")

    def test_turn_and_capture_validation(self):
        for field, value in [("turn_id", 6), ("captured_ms", self.start - 1),
                             ("sequence_start_ms", self.start - 1),
                             ("captured_ms", self.start + 5000), ("turn_id", True)]:
            message = self.packet("ㄱ")
            message[field] = value
            self.assertFalse(self.raw((json.dumps(message) + "\n").encode()))
            self.assertIsNone(self.pop())
        self.lib.ai_client_set_turn(8, 1, False, 0, 0)
        self.assertIsNone(self.client.send_label("ㄱ"))
        self.lib.ai_client_set_turn(8, 1, True, self.start, self.start + 10000)
        self.assertFalse(self.raw((json.dumps(self.packet("ㄱ")) + "\n").encode()))
        state = self.client.poll_state()
        self.assertEqual((state["turn_id"], state["player"]), (8, 1))
        self.assertTrue(self.client.send_label("ㄱ")["ok"])
        self.assertEqual(self.pop(), "ㄱ")
        self.lib.ai_client_set_turn(9, 0, True, self.start - 1000, self.start)
        self.assertFalse(self.client.poll_state()["active"])
        self.assertIsNone(self.client.send_label("ㄴ"))

    def test_hand_detection_status_and_expiration(self):
        self.assertFalse(self.lib.ai_client_is_hand_detected())
        self.assertTrue(self.client.poll_state(hand_detected=True)["ok"])
        self.assertTrue(self.lib.ai_client_is_hand_detected())
        self.assertTrue(self.client.poll_state(hand_detected=False)["ok"])
        self.assertTrue(self.lib.ai_client_is_hand_detected())
        self.assertFalse(self.raw(b'{"type":"poll","hand_detected":"yes"}\n'))
        time.sleep(1.05)
        self.assertFalse(self.lib.ai_client_is_hand_detected())

    def test_stop_during_partial_message_and_restart(self):
        self.assertEqual(self.client.send_label("ㄴ")["ok"], True)
        self.client.sock.sendall(b'{"label":')
        start = time.monotonic()
        self.lib.ai_client_stop()
        self.assertLess(time.monotonic() - start, 1)
        self.assertFalse(self.lib.ai_client_is_connected())
        self.assertIsNone(self.pop())
        self.client.close()
        self.assertTrue(self.lib.ai_client_start(self.port))
        start = time.monotonic()
        self.lib.ai_client_stop()  # accept 대기 중에도 종료되어야 한다.
        self.assertLess(time.monotonic() - start, 1)


if __name__ == "__main__":
    unittest.main()
