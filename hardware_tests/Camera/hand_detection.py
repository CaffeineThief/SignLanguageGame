
import time
import cv2
from picamera2 import Picamera2
from pathlib import Path

import mediapipe as mp
from mediapipe.tasks import python
from mediapipe.tasks.python import vision


# =========================
# 1. 설정
# =========================

MODEL_PATH = str(
    Path(__file__).resolve().parents[2] / "models/hand_landmarker.task"
)

WIDTH = 640
HEIGHT = 480

# =========================
# 2. MediaPipe 설정
# =========================

BaseOptions = python.BaseOptions
HandLandmarker = vision.HandLandmarker
HandLandmarkerOptions = vision.HandLandmarkerOptions
RunningMode = vision.RunningMode

options = HandLandmarkerOptions(
    base_options=BaseOptions(
        model_asset_path=MODEL_PATH
    ),
    running_mode=RunningMode.VIDEO,
    num_hands=2,
    min_hand_detection_confidence=0.5,
    min_hand_presence_confidence=0.5,
    min_tracking_confidence=0.5
)

# =========================
# 3. 카메라 설정
# =========================

picam2 = Picamera2()

config = picam2.create_video_configuration(
    main={
        "size": (WIDTH, HEIGHT),
        "format": "RGB888"
    }
)

picam2.configure(config)


# =========================
# 4. 실시간 검출
# =========================

def main():

    frame_count = 0
    start_time = time.time()

    picam2.start()

    print("Camera started.")
    print("Hand detection started.")

    try:
        with HandLandmarker.create_from_options(options) as detector:

            while True:

                # 카메라 영상 입력
                frame = picam2.capture_array()

                # MediaPipe 입력 데이터 생성
                mp_image = mp.Image(
                    image_format=mp.ImageFormat.SRGB,
                    data=frame
                )

                # 영상 프레임 시간
                timestamp_ms = time.monotonic_ns() // 1_000_000

                # 손 검출
                result = detector.detect_for_video(
                    mp_image,
                    timestamp_ms
                )

                # 검출 결과 처리
                if result.hand_landmarks:

                    for hand_index, landmarks in enumerate(
                        result.hand_landmarks
                    ):

                        print(
                            f"Hand {hand_index + 1} detected"
                        )

                        # 21개 손 랜드마크 좌표
                        for landmark_index, point in enumerate(landmarks):

                            x = point.x
                            y = point.y
                            z = point.z

                            # 추후 AI 수어 모델에 전달
                            # (x, y, z)

                frame_count += 1

                # 1초마다 FPS 출력
                elapsed = time.time() - start_time

                if elapsed >= 1.0:
                    fps = frame_count / elapsed

                    print(f"FPS: {fps:.2f}")

                    frame_count = 0
                    start_time = time.time()

    except KeyboardInterrupt:
        print("\nDetection stopped.")

    finally:
        picam2.stop()
        print("Camera stopped.")


if __name__ == "__main__":
    main()
