# Makefile do Snake
#
# Alvos:
#   make          compila o jogo (mesmo que "make build")
#   make test     compila e roda o teste automatico da logica
#   make run      compila (se precisar) e abre o jogo
#   make clean    apaga os executaveis gerados
#
# So recompila o que mudou: se nenhum .c/.h foi alterado desde a ultima
# compilacao, "make" nao faz nada.
#
# Para trocar o compilador ou as flags: make CC=clang CFLAGS="-std=c11 -O2"

# O make define CC=cc por padrao; so troca para gcc se ninguem escolheu outro.
ifeq ($(origin CC),default)
CC = gcc
endif
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -pedantic

ifeq ($(OS),Windows_NT)
EXE = .exe
# waveOut (som) vem da winmm, que faz parte do Windows.
LDLIBS = -lwinmm
else
EXE =
LDLIBS =
endif

GAME     = snake$(EXE)
TEST     = tests/fuzz$(EXE)

GAME_SRC = main.c snake.c platform.c storage.c audio.c
TEST_SRC = tests/fuzz.c snake.c
HEADERS  = snake.h platform.h storage.h audio.h

.PHONY: all build test run clean

all: build

build: $(GAME)

$(GAME): $(GAME_SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(GAME_SRC) -o $@ $(LDLIBS)

$(TEST): $(TEST_SRC) snake.h
	$(CC) $(CFLAGS) -I. $(TEST_SRC) -o $@

test: $(TEST)
	./$(TEST)

run: $(GAME)
	./$(GAME)

ifeq ($(OS),Windows_NT)
# No Windows o make pode usar cmd.exe ou sh como shell; o PowerShell funciona
# igual nos dois casos.
clean:
	powershell -NoProfile -Command "Remove-Item -ErrorAction SilentlyContinue $(GAME), $(TEST)"
else
clean:
	rm -f $(GAME) $(TEST)
endif
