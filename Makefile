CC = cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O2 -pthread
COMM = communication
GAME_SOURCES = main.c hardware/GameHardware.c hardware/AudioController.c $(COMM)/AIClient.c $(COMM)/SocketManager.c

.PHONY: all test clean
all: sign-game

sign-game: $(GAME_SOURCES) hardware/GameHardware.h hardware/AudioController.h $(COMM)/AIClient.h $(COMM)/SocketManager.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(GAME_SOURCES) $(LDFLAGS) -ljson-c -lwiringPi -llgpio -o $@

test:
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_game.c -o /tmp/sign-game-test
	/tmp/sign-game-test
	python3 tests/test_communication.py
	python3 tests/test_camera.py
	python3 tests/test_audio.py
	python3 tests/test_launcher.py

clean:
	rm -f sign-game
