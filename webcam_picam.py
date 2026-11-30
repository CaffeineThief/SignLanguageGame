from pathlib import Path
import cv2
import numpy as np
from picamera2 import Picamera2
import mediapipe as mp
from mediapipe.tasks import python as mp_python
from mediapipe.tasks.python import vision
from ai_edge_litert.interpreter import Interpreter
from modules.utils import Vector_Normalization
from PIL import ImageFont, ImageDraw, Image

fontpath = "/usr/share/fonts/truetype/nanum/NanumGothic.ttf"
font = (
    ImageFont.truetype(fontpath, 40)
    if Path(fontpath).exists()
    else ImageFont.load_default()
)

actions = [
    'ㄱ', 'ㄴ', 'ㄷ', 'ㄹ', 'ㅁ', 'ㅂ', 'ㅅ', 'ㅇ', 'ㅈ', 'ㅊ', 'ㅋ', 'ㅌ', 'ㅍ', 'ㅎ',
    'ㅏ', 'ㅑ', 'ㅓ', 'ㅕ', 'ㅗ', 'ㅛ', 'ㅜ', 'ㅠ', 'ㅡ', 'ㅣ',
    'ㅐ', 'ㅒ', 'ㅔ', 'ㅖ', 'ㅢ', 'ㅚ', 'ㅟ'
]

seq_length = 10

options = vision.HandLandmarkerOptions(
    base_options=mp_python.BaseOptions(
        model_asset_path="../models/hand_landmarker.task"
    ),
    running_mode=vision.RunningMode.VIDEO,
    num_hands=1,
    min_hand_detection_confidence=0.3,
)
landmarker = vision.HandLandmarker.create_from_options(options)

interpreter = Interpreter(
    model_path="../models/multi_hand_gesture_classifier.tflite"
)
interpreter.allocate_tensors()
input_details = interpreter.get_input_details()
output_details = interpreter.get_output_details()

picam2 = Picamera2()
picam2.configure(
    picam2.create_preview_configuration(
        main={"format": "RGB888", "size": (640, 480)}
    )
)
picam2.start()

seq = []
action_seq = []
last_action = None
timestamp_ms = 0

while True:
    frame = picam2.capture_array()
    img = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
    mp_image = mp.Image(image_format=mp.ImageFormat.SRGB, data=img)

    timestamp_ms += 33
    result = landmarker.detect_for_video(mp_image, timestamp_ms)
    display = cv2.cvtColor(img, cv2.COLOR_RGB2BGR)

    if result.hand_landmarks:
        hand = result.hand_landmarks[0]
        joint = np.zeros((42, 2))
        height, width = display.shape[:2]

        for j, lm in enumerate(hand):
            joint[j] = [lm.x, lm.y]

            x = int(lm.x * width)
            y = int(lm.y * height)
            cv2.circle(display, (x, y), 4, (0, 255, 0), -1)

        vector, angle_label = Vector_Normalization(joint)
        d = np.concatenate([vector.flatten(), angle_label.flatten()])
        seq.append(d)

        if len(seq) >= seq_length:
            input_data = np.expand_dims(
                np.array(seq[-seq_length:], dtype=np.float32),
                axis=0
            )
            interpreter.set_tensor(input_details[0]['index'], input_data)
            interpreter.invoke()

            y_pred = interpreter.get_tensor(output_details[0]['index'])
            i_pred = int(np.argmax(y_pred[0]))
            conf = float(y_pred[0][i_pred])

            if conf >= 0.9:
                action = actions[i_pred]
                action_seq.append(action)

                if (
                    len(action_seq) >= 3
                    and action_seq[-1] == action_seq[-2] == action_seq[-3]
                ):
                    last_action = action

            if last_action:
                pil = Image.fromarray(display[:, :, ::-1])
                draw = ImageDraw.Draw(pil)
                draw.text(
                    (10, 30),
                    last_action,
                    font=font,
                    fill=(255, 255, 255)
                )
                display = np.array(pil)[:, :, ::-1]

    cv2.imshow('img', display)

    if cv2.waitKey(1) & 0xFF == 27:
        break

picam2.stop()
cv2.destroyAllWindows()