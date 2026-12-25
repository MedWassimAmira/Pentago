# ==============================================================================
# PENTAGO AI — CMake (Visual Studio exclu : le code utilise les builtins GCC/Clang)
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
#   Version console seule :  cmake -B build -DPENTAGO_GUI=OFF
# Raylib 5.5 est téléchargée automatiquement si elle n'est pas installée.
# ==============================================================================
cmake_minimum_required(VERSION 3.16)
project(pentago_ai C)

option(PENTAGO_GUI "Compiler l'interface graphique Raylib" ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# --- Moteur : aucune dépendance -----------------------------------------------
add_library(pentago_core STATIC
  src/timing.c src/bitboard.c src/zobrist.c src/rules.c src/ai_alphabeta.c
  src/ai_mcts.c src/agent.c src/benchmark.c src/puzzles.c src/tests.c)
target_include_directories(pentago_core PUBLIC src)
target_compile_options(pentago_core PRIVATE -Wall -Wextra -Werror -O3)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
  target_compile_options(pentago_core PUBLIC -mpopcnt)
endif()
if(UNIX)
  target_link_libraries(pentago_core PUBLIC m)
endif()

add_executable(pentago_cli src/main.c)
target_compile_definitions(pentago_cli PRIVATE PENTAGO_NO_GUI)
target_link_libraries(pentago_cli PRIVATE pentago_core)

enable_testing()
add_test(NAME moteur COMMAND pentago_cli --test)

# --- Interface graphique ------------------------------------------------------
if(PENTAGO_GUI)
  find_package(raylib 5.5 QUIET)
  if(NOT raylib_FOUND)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
      URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
    FetchContent_MakeAvailable(raylib)
  endif()
  add_executable(pentago src/main.c src/ui.c src/ui_draw.c src/ui_board.c
                         src/ui_panel.c src/ui_audio.c)
  target_link_libraries(pentago PRIVATE pentago_core raylib)
endif()
