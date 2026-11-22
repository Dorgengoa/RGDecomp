# SPDX-License-Identifier: CC0-1.0
# The game pad (docs/PADMC.md, docs/NATIVE-IOP.md section 6; lane emurt dev):
#   rg_gamepad.c  one typed record per port (include/port/rg_pad.h) that the game's pad code reads and
#                 changes; requests apply in the call; input latched once per field (E4)
#   rg_pad_io.c   host input: the input source (live / replay), latched reports, rumble hook, scripted
#                 replay; shared with the oracle's pad HLE (src/ps2/padmc padman.c)
add_library(rg_native_input STATIC rg_pad_io.h rg_pad_io.c rg_gamepad.h rg_gamepad.c)
target_include_directories(rg_native_input PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rg_native_input PRIVATE rg_flags)
if(WIN32)
  target_compile_definitions(rg_native_input PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_native_input PRIVATE -Wall -Wextra)
endif()
