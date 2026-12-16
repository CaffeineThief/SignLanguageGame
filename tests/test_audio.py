import ctypes
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
import unicodedata
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


class AudioTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.directory = Path(cls.temp.name)
        library = cls.directory / 'audio.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared',
                        '-fPIC', str(ROOT / 'hardware/AudioController.c'),
                        '-o', str(library)], check=True)
        player = cls.directory / 'aplay'
        player.write_text('#!' + sys.executable + '\n'
                          'import os,sys,time\n'
                          'from pathlib import Path\n'
                          'Path(os.environ["AUDIO_TEST_LOG"]).write_text("\\n".join(sys.argv[1:]))\n'
                          'mode=os.environ.get("AUDIO_TEST_MODE", "ok")\n'
                          'if mode=="wait":time.sleep(10)\n'
                          'sys.exit(7 if mode=="fail" else 0)\n')
        player.chmod(0o755)
        cls.old_path = os.environ['PATH']
        os.environ['PATH'] = str(cls.directory) + os.pathsep + cls.old_path
        os.environ['AUDIO_TEST_LOG'] = str(cls.directory / 'args')
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.audio_controller_init.argtypes = [ctypes.c_char_p]
        cls.lib.audio_controller_init.restype = ctypes.c_bool
        cls.lib.audio_controller_play.argtypes = [ctypes.c_char_p]
        cls.lib.audio_controller_play.restype = ctypes.c_bool
        cls.lib.audio_controller_play_quiz.argtypes = [ctypes.c_char_p]
        cls.lib.audio_controller_play_quiz.restype = ctypes.c_bool
        cls.lib.audio_controller_status.restype = ctypes.c_int
        cls.lib.audio_controller_stop.restype = None

    @classmethod
    def tearDownClass(cls):
        cls.lib.audio_controller_stop()
        os.environ['PATH'] = cls.old_path
        os.environ.pop('AUDIO_TEST_LOG', None)
        os.environ.pop('AUDIO_TEST_MODE', None)
        cls.temp.cleanup()

    def setUp(self):
        os.environ['AUDIO_TEST_MODE'] = 'ok'
        self.assertTrue(self.lib.audio_controller_init(os.fsencode(ROOT / 'audio')))

    def tearDown(self):
        self.lib.audio_controller_stop()

    def wait_status(self):
        deadline = time.perf_counter() + 3
        while time.perf_counter() < deadline:
            status = self.lib.audio_controller_status()
            if status != 1:
                return status
            time.sleep(0.01)
        self.fail('음원 프로세스 종료 시간 초과')

    def test_quiz_paths_and_completion(self):
        self.assertTrue(self.lib.audio_controller_play_quiz('ㄱ'.encode()))
        self.assertEqual(self.wait_status(), 0)
        args = (self.directory / 'args').read_text().splitlines()
        self.assertEqual(args[:4], ['-q', '-D', os.environ.get('SIGN_GAME_AUDIO_DEVICE') or 'default', '--'])
        self.assertEqual(len(args), 6)
        for filename in args[4:]:
            self.assertTrue(Path(filename).is_file())

    def test_draw_announcement(self):
        self.assertTrue(self.lib.audio_controller_play(b'draw'))
        self.assertEqual(self.wait_status(), 0)
        args = (self.directory / 'args').read_text().splitlines()
        self.assertEqual(unicodedata.normalize('NFC', Path(args[-1]).name), '동점종료.wav')
        self.assertTrue(Path(args[-1]).is_file())

    def test_playback_failure_and_missing_file(self):
        os.environ['AUDIO_TEST_MODE'] = 'fail'
        self.assertTrue(self.lib.audio_controller_play(b'correct'))
        self.assertEqual(self.wait_status(), -1)
        self.assertFalse(self.lib.audio_controller_play(b'unknown'))
        self.assertFalse(self.lib.audio_controller_init(os.fsencode(self.directory)))

    def test_composed_korean_filenames(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for source in (ROOT / 'audio').glob('*.wav'):
                (folder / unicodedata.normalize('NFC', source.name)).touch()
            self.assertTrue(self.lib.audio_controller_init(os.fsencode(folder)))
            self.assertTrue(self.lib.audio_controller_play_quiz('ㄱ'.encode()))
            self.assertEqual(self.wait_status(), 0)
            for filename in (self.directory / 'args').read_text().splitlines()[4:]:
                self.assertTrue(Path(filename).is_file())

    def test_audio_device_override(self):
        with patch.dict(os.environ, {'SIGN_GAME_AUDIO_DEVICE': 'plughw:1,0'}):
            self.assertTrue(self.lib.audio_controller_play(b'game_start'))
            self.assertEqual(self.wait_status(), 0)
        self.assertEqual((self.directory / 'args').read_text().splitlines()[1:3],
                         ['-D', 'plughw:1,0'])

    def test_stop_reaps_child(self):
        os.environ['AUDIO_TEST_MODE'] = 'wait'
        self.assertTrue(self.lib.audio_controller_play(b'game_start'))
        self.assertEqual(self.lib.audio_controller_status(), 1)
        self.lib.audio_controller_stop()
        self.assertEqual(self.lib.audio_controller_status(), 0)


if __name__ == '__main__':
    unittest.main()
