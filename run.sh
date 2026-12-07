#!/bin/sh
# 실행 위치와 관계없이 모델·음원 경로를 프로젝트 루트에 맞춘다.
cd "$(dirname "$0")" || exit 1

make || exit 1
if [ -x .venv/bin/python3 ]; then
    python=.venv/bin/python3
else
    python=python3
fi

game_pid=
camera_pid=
cleanup() {
    trap '' INT TERM
    for pid in "$game_pid" "$camera_pid"; do
        [ -z "$pid" ] || kill -TERM "$pid" 2>/dev/null || :
    done
    for pid in "$game_pid" "$camera_pid"; do
        [ -z "$pid" ] || wait "$pid" 2>/dev/null || :
    done
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# 카드 번호는 USB 장치 연결 순서에 따라 달라질 수 있다.
export SIGN_GAME_AUDIO_DEVICE="${SIGN_GAME_AUDIO_DEVICE:-plughw:CARD=Device,DEV=0}"
./sign-game &
game_pid=$!
"$python" -u camera/webcam_picam.py "$@" &
camera_pid=$!

# 어느 한쪽이 종료되면 다른 프로세스도 정리한다.
while kill -0 "$game_pid" 2>/dev/null && kill -0 "$camera_pid" 2>/dev/null; do
    sleep 0.2
done
if ! kill -0 "$game_pid" 2>/dev/null; then
    wait "$game_pid"
else
    wait "$camera_pid"
fi
exit $?
