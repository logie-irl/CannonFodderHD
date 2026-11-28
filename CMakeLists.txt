cmake_minimum_required(VERSION 3.16)
project(CannonFodderHD C)
set(CMAKE_C_STANDARD 11)

# ---- Musashi 68000 core (MIT): m68kmake generates the opcode tables
set(MUSASHI ${CMAKE_SOURCE_DIR}/third_party/musashi)
add_executable(m68kmake ${MUSASHI}/m68kmake.c)
set(GEN ${CMAKE_BINARY_DIR}/musashi)
file(MAKE_DIRECTORY ${GEN})
add_custom_command(
  OUTPUT ${GEN}/m68kops.c ${GEN}/m68kops.h
  COMMAND m68kmake ${GEN} ${MUSASHI}/m68k_in.c
  DEPENDS m68kmake ${MUSASHI}/m68k_in.c)
add_library(musashi STATIC ${MUSASHI}/m68kcpu.c ${MUSASHI}/m68kdasm.c ${GEN}/m68kops.c
            ${MUSASHI}/softfloat/softfloat.c)
target_include_directories(musashi PUBLIC ${MUSASHI} ${GEN})
target_compile_options(musashi PRIVATE -w)
find_library(MATH m)
if(MATH)
  target_link_libraries(musashi PUBLIC ${MATH})
endif()

# ---- the game
find_package(SDL3 REQUIRED CONFIG)
add_executable(cannonfodder src/main.c src/mem.c src/chips.c src/cia.c src/disk.c src/launcher.c src/trainer.c src/translate.c)
target_link_libraries(cannonfodder PRIVATE musashi SDL3::SDL3)
target_compile_options(cannonfodder PRIVATE -Wall -Wextra -O2)
