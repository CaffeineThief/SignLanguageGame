from collections import deque
from pathlib import Path
import argparse
import signal
import time

from socket_client import SocketClient

ACTIONS = [
    'ㄱ', 'ㄴ', 'ㄷ', 'ㄹ', 'ㅁ', 'ㅂ', 'ㅅ', 'ㅇ', 'ㅈ', 'ㅊ', 'ㅋ', 'ㅌ', 'ㅍ', 'ㅎ',
    'ㅏ', 'ㅑ', 'ㅓ', 'ㅕ', 'ㅗ', 'ㅛ', 'ㅜ', 'ㅠ', 'ㅡ', 'ㅣ',
    'ㅐ', 'ㅒ', 'ㅔ', 'ㅖ', 'ㅢ', 'ㅚ', 'ㅟ'
]


def sensor_time_ms(sensor_ns, boot_ns, mono_ns):
    return (sensor_ns - boot_ns + mono_ns) // 1_000_000


def adjust_brightness(mean, current_ev):
    error = 120 - mean
    if abs(error) < 10:
        return current_ev
    return min(4.0, max(-2.0, current_ev + min(0.1, max(-0.1, error / 100))))


def main():
    def stop_camera(signum, frame):
        raise KeyboardInterrupt

    base = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description='터미널 수어 인식 클라이언트 (Ctrl+C: 종료)')
    parser.add_argument('--model', type=Path,
                        default=base.parent / 'models/multi_hand_gesture_classifier.tflite')
    parser.add_argument('--preview', action='store_true', help='SSH로 보는 브라우저 미리보기 (8080번)')
    args = parser.parse_args()

    import cv2
    import numpy as np
    from picamera2 import Picamera2
    import mediapipe as mp
    from mediapipe.tasks import python as mp_python
    from mediapipe.tasks.python import vision
    from ai_edge_litert.interpreter import Interpreter
    from modules.utils import Vector_Normalization

    interpreter = Interpreter(model_path=str(args.model))
    interpreter.allocate_tensors()
    inputs = interpreter.get_input_details()[0]
    outputs = interpreter.get_output_details()[0]
    if inputs['dtype'] != np.float32 or outputs['shape'][-1] != len(ACTIONS):
        raise ValueError('float32 입력과 31개 자모 출력 모델이 필요합니다.')

    signal.signal(signal.SIGTERM, stop_camera)
    client = SocketClient(timeout=1.0)
    picam2 = None
    landmarker = None
    preview_server = None
    try:
        if args.preview:
            from preview import start_preview
            preview_server, preview_handler = start_preview(8080)
            print('[Camera] 미리보기: 127.0.0.1:8080 (SSH 터널)', flush=True)
        options = vision.HandLandmarkerOptions(
            base_options=mp_python.BaseOptions(model_asset_path=str(base.parent / 'models/hand_landmarker.task')),
            running_mode=vision.RunningMode.VIDEO, num_hands=1,
            min_hand_detection_confidence=0.3)
        landmarker = vision.HandLandmarker.create_from_options(options)
        picam2 = Picamera2()
        picam2.configure(picam2.create_preview_configuration(
            main={'format': 'RGB888', 'size': (640, 480)}))
        picam2.start()
        ev_value = 1.0
        picam2.set_controls({'AeEnable': True, 'ExposureValue': ev_value})
        seq = deque(maxlen=10)
        action_seq = deque(maxlen=3)
        context = None
        timestamp_ms = -1
        frame_count = 0
        hand_detected = False
        print('[Camera] 시작: 자동 밝기 ON / Ctrl+C로 종료', flush=True)
        client.connect(retry=True)
        while True:
            state = client.poll_state(hand_detected)
            if state is None:
                seq.clear()
                action_seq.clear()
                hand_detected = False
                time.sleep(0.5)
                continue
            new_context = (state['turn_id'], state['player'], state['active'])
            if new_context != context:
                seq.clear()
                action_seq.clear()
                client.reset_state()
                hand_detected = False
                context = new_context
                if state['active']:
                    print(f"[Camera] {state['player'] + 1}P / 턴 {state['turn_id']} / 인식 중",
                          flush=True)
                else:
                    print("[Camera] 인식 대기", flush=True)

            request = picam2.capture_request()
            try:
                frame = request.make_array('main')
                sensor_ns = request.get_metadata()['SensorTimestamp']
            finally:
                request.release()
            boot_ns = time.clock_gettime_ns(time.CLOCK_BOOTTIME)
            mono_ns = time.clock_gettime_ns(time.CLOCK_MONOTONIC)
            captured_ms = sensor_time_ms(sensor_ns, boot_ns, mono_ns)
            img = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            frame_count += 1
            if frame_count % 5 == 0:
                mean = float(np.mean(cv2.cvtColor(img, cv2.COLOR_RGB2GRAY)))
                new_ev = adjust_brightness(mean, ev_value)
                if new_ev != ev_value:
                    ev_value = new_ev
                    picam2.set_controls({'ExposureValue': ev_value})
            can_answer = state['active'] and state['start_ms'] <= captured_ms < state['deadline_ms']
            show_frame = preview_server is not None and frame_count % 4 == 0
            if not can_answer and not show_frame:
                hand_detected = False
                continue

            timestamp_ms = max(timestamp_ms + 1, captured_ms)
            result = landmarker.detect_for_video(
                mp.Image(image_format=mp.ImageFormat.SRGB, data=img), timestamp_ms)
            if show_frame:
                preview_frame = frame.copy()
                height, width = preview_frame.shape[:2]
                for hand in result.hand_landmarks:
                    for lm in hand:
                        point = (int(lm.x * width), int(lm.y * height))
                        cv2.circle(preview_frame, point, 4, (0, 255, 0), -1)
                ok, jpeg = cv2.imencode('.jpg', preview_frame)
                if ok:
                    preview_handler.frame = jpeg.tobytes()
            if not can_answer:
                hand_detected = False
                continue
            hand_detected = bool(result.hand_landmarks)
            if not result.hand_landmarks:
                seq.clear()
                action_seq.clear()
                client.reset_state()
                continue
            joint = np.zeros((42, 2))
            for j, lm in enumerate(result.hand_landmarks[0]):
                joint[j] = [lm.x, lm.y]
            vector, angle_label = Vector_Normalization(joint)
            seq.append((np.concatenate([vector.flatten(), angle_label.flatten()]), captured_ms))
            if len(seq) < 10:
                continue
            input_data = np.expand_dims(np.array([item[0] for item in seq], dtype=np.float32), 0)
            if tuple(input_data.shape) != tuple(inputs['shape']):
                raise ValueError(f"모델 입력 크기 불일치: {input_data.shape} / {inputs['shape']}")
            interpreter.set_tensor(inputs['index'], input_data)
            interpreter.invoke()
            prediction = interpreter.get_tensor(outputs['index'])[0]
            index = int(np.argmax(prediction))
            confidence = float(prediction[index])
            if confidence < 0.9:
                action_seq.clear()
                continue
            action_seq.append((ACTIONS[index], seq[0][1]))
            if len(action_seq) == 3 and len({item[0] for item in action_seq}) == 1:
                label = ACTIONS[index]
                reply = client.send_label(label, state['turn_id'], captured_ms, action_seq[0][1])
                if reply is not None:
                    print(f"[Camera] {state['player'] + 1}P 인식: {label} ({confidence:.1%}) / "
                          f"서버 {'접수' if reply['ok'] else '거절'}", flush=True)
    except KeyboardInterrupt:
        print('\n[Camera] 종료', flush=True)
    finally:
        if preview_server is not None:
            preview_server.shutdown()
            preview_server.server_close()
        client.close()
        if picam2 is not None:
            picam2.close()
        if landmarker is not None:
            landmarker.close()


if __name__ == '__main__':
    main()
