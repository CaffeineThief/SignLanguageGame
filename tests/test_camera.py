import importlib.util
from pathlib import Path
import sys
import unittest

CAMERA = Path(__file__).resolve().parents[1] / 'camera'
sys.path.insert(0, str(CAMERA))
spec = importlib.util.spec_from_file_location('webcam_picam', CAMERA / 'webcam_picam.py')
camera = importlib.util.module_from_spec(spec)
spec.loader.exec_module(camera)


class CameraTest(unittest.TestCase):
    def test_auto_brightness_limits_and_deadband(self):
        self.assertEqual(camera.adjust_brightness(125, 0), 0)
        self.assertEqual(camera.adjust_brightness(0, 0), 0.1)
        self.assertEqual(camera.adjust_brightness(255, 0), -0.1)
        self.assertEqual(camera.adjust_brightness(0, 4), 4)
        self.assertEqual(camera.adjust_brightness(255, -2), -2)

    def test_player_regions_do_not_overlap(self):
        for width in (640, 641):
            left = camera.roi_bounds(width, 0)
            right = camera.roi_bounds(width, 1)
            self.assertEqual(left[0], 0)
            self.assertEqual(left[1], right[0])
            self.assertEqual(right[1], width)
        with self.assertRaises(ValueError):
            camera.roi_bounds(640, 2)

    def test_capture_clock_conversion_after_suspend(self):
        # 부팅 시계에는 절전 10초가 포함되고 monotonic에는 포함되지 않는 경우.
        self.assertEqual(camera.sensor_time_ms(25_000_000_000, 30_000_000_000,
                                               20_000_000_000), 15000)
        self.assertEqual(len(camera.ACTIONS), 31)
        self.assertEqual(len(set(camera.ACTIONS)), 31)


if __name__ == '__main__':
    unittest.main()
