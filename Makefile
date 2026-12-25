# ==============================================================================
# PENTAGO AI — Makefile (Linux, macOS, Windows avec MinGW/MSYS2)
#
#   make          interface graphique (nécessite Raylib 5.5)
#   make cli      version console, sans aucune dépendance
#   make test     tests unitaires        make bench N=20 MS=200   tournoi + CSV
#   make clean    supprime build/ et les exécutables
#
# Raylib installée ailleurs ?  make RAYLIB_PATH=/chemin/vers/raylib/src
# ==============================================================================
ifeq ($(origin CC),default)      # « cc » n'existe pas toujours sous Windows
  CC := gcc
endif
CFLAGS  ?= -O3
CFLAGS  += -std=c11 -Wall -Wextra -Werror
LDLIBS  := -lm
N       ?= 20
MS      ?= 200

# Compteur de bits matériel sur x86-64 (présent sur tout processeur depuis 2008)
ifneq (,$(filter x86_64 amd64 AMD64,$(shell uname -m)))
  CFLAGS += -mpopcnt
endif

# --- Raylib et bibliothèques du système --------------------------------------
ifeq ($(OS),Windows_NT)
  EXE     := .exe
  GUILIBS := -lraylib -lopengl32 -lgdi32 -lwinmm
else ifeq ($(shell uname -s),Darwin)
  GUILIBS := -lraylib -framework Cocoa -framework IOKit -framework CoreVideo -framework OpenGL
  RAYLIB_PATH ?= $(shell brew --prefix raylib 2>/dev/null)
else
  GUILIBS := -lraylib -lGL -lX11 -lpthread -ldl
endif
ifneq ($(strip $(RAYLIB_PATH)),)
  GUICFLAGS := -I$(RAYLIB_PATH) -I$(RAYLIB_PATH)/include
  GUILIBS   := -L$(RAYLIB_PATH) -L$(RAYLIB_PATH)/lib $(GUILIBS)
endif

# --- Sources -----------------------------------------------------------------
CORE := timing bitboard zobrist rules ai_alphabeta ai_mcts agent \
        benchmark puzzles tests
UI   := ui ui_draw ui_board ui_panel ui_audio

CORE_OBJ := $(CORE:%=build/%.o)
UI_OBJ   := $(UI:%=build/%.o)
HEADERS  := $(wildcard src/*.h)

.PHONY: all gui cli test bench clean
all: gui
gui: pentago$(EXE)
cli: pentago_cli$(EXE)

pentago$(EXE): $(CORE_OBJ) $(UI_OBJ) build/main.o
	$(CC) $^ -o $@ $(GUILIBS) $(LDLIBS)

pentago_cli$(EXE): $(CORE_OBJ) build/main_cli.o
	$(CC) $^ -o $@ $(LDLIBS)

build/main_cli.o: src/main.c $(HEADERS) | build
	$(CC) $(CFLAGS) -DPENTAGO_NO_GUI -c $< -o $@

$(UI_OBJ): CFLAGS += $(GUICFLAGS)
build/%.o: src/%.c $(HEADERS) | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

test: cli
	./pentago_cli$(EXE) --test

bench: cli
	./pentago_cli$(EXE) --bench $(N) $(MS)

clean:
	rm -rf build pentago pentago.exe pentago_cli pentago_cli.exe
