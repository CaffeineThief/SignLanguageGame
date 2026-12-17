"""실제 장치 없이 통합 실행기의 종료 전파를 검사한다."""
from pathlib import Path
import os
import shutil
import signal
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LauncherTest(unittest.TestCase):
    def check_shutdown(self, first, audio_device=None):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / 'SignLanguageGame'
            root.mkdir()
            shutil.copy(ROOT / 'run.sh', root / 'run.sh')
            venv = root / '.venv' if first == 'game' else root.parent / '.venv'
            (venv / 'bin').mkdir(parents=True)
            if first != 'game':
                (venv / 'bin/activate').write_text(f'export VIRTUAL_ENV="{venv}"\n')
            (root / 'make').write_text('#!/bin/sh\nexit 0\n')
            for name, path in [('game', root / 'sign-game'),
                               ('camera', venv / 'bin/python3')]:
                path.write_text('#!/bin/sh\n'
                                f'echo "$VIRTUAL_ENV" > {name}.venv\n'
                                f'printf "%s\\n" "$SIGN_GAME_AUDIO_DEVICE" > {name}.audio\n'
                                f'printf "%s\\n" "$@" > {name}.args\n'
                                f'echo $$ > {name}.pid\n'
                                f"trap 'echo stopped > {name}.stopped; exit 0' TERM\n"
                                'while :; do sleep 0.1; done\n')
                path.chmod(0o755)
            (root / 'make').chmod(0o755)
            mixer = root / 'amixer'
            mixer.write_text('#!/bin/sh\necho "$@" > mixer.args\n')
            mixer.chmod(0o755)
            env = dict(os.environ, PATH=str(root) + os.pathsep + os.environ['PATH'])
            env.pop('VIRTUAL_ENV', None)
            if audio_device is None:
                env.pop('SIGN_GAME_AUDIO_DEVICE', None)
            else:
                env['SIGN_GAME_AUDIO_DEVICE'] = audio_device
            process = subprocess.Popen(['sh', str(root / 'run.sh'), '--preview'], env=env,
                                       start_new_session=True)
            try:
                deadline = time.monotonic() + 5
                while not all((root / f'{name}.pid').exists() for name in ('game', 'camera')):
                    if time.monotonic() > deadline:
                        self.fail('프로세스 시작 시간 초과')
                    time.sleep(0.02)
                if first == 'interrupt':
                    os.kill(process.pid, signal.SIGINT)
                else:
                    os.kill(int((root / f'{first}.pid').read_text()), signal.SIGTERM)
                code = process.wait(timeout=5)
                self.assertEqual(code, 130 if first == 'interrupt' else 0)
                if first != 'game':
                    self.assertEqual((root / 'camera.venv').read_text().strip(), str(venv))
                self.assertEqual((root / 'game.audio').read_text().strip(),
                                 audio_device or 'plughw:CARD=Device,DEV=0')
                if audio_device is None:
                    self.assertEqual((root / 'mixer.args').read_text().strip(),
                                     '-q -c Device sset Speaker 100% unmute')
                else:
                    self.assertFalse((root / 'mixer.args').exists())
                self.assertEqual((root / 'camera.args').read_text().splitlines(),
                                 ['-u', 'camera/webcam_picam.py', '--preview'])
                for name in ('game', 'camera'):
                    self.assertTrue((root / f'{name}.stopped').exists())
            finally:
                if process.poll() is None:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()

    def test_game_exit(self):
        self.check_shutdown('game', audio_device='plughw:2,0')

    def test_camera_exit(self):
        self.check_shutdown('camera')

    def test_ctrl_c(self):
        self.check_shutdown('interrupt')


if __name__ == '__main__':
    unittest.main()
