# SPDX-License-Identifier: CC0-1.0
# The game's memory cards as host files (docs/SAVES.md, docs/NATIVE-IOP.md section 6; lane emurt dev):
#   mccard.c     the card FILE STORE (directory layout, names, bytes, icon.sys, meta lines, crash-safe
#                writes, backups) and the game-visible answers computed from the files
#   rg_save.c    the save calls the game's card steps make (overrides/src/main/file Mc* / Save*): each
#                completes inside the call, its result is held until the game collects it
#   mc_import.c  the PCSX2 card-image reader (a file-format importer) and the saves CLI
#   mc_menu.c    the settings overlay's save manager
# No card timing, no command queue.  The oracle's card server HLE (src/ps2/padmc mcserv.c) uses the
# same file store; its card time model is oracle-only (src/ps2/padmc/mc_cardtime.c).
add_library(rg_native_saves STATIC mccard.h mccard.c mc_import.h mc_import.c
  mc_menu.h mc_menu.c rg_save.h rg_save.c)
target_include_directories(rg_native_saves PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rg_native_saves PRIVATE rg_flags)
# mc_menu.c: the overlay's save manager implements rg_menu.h's rg_menu_saves_ops
target_link_libraries(rg_native_saves PUBLIC rg_settings)
if(WIN32)
  target_compile_definitions(rg_native_saves PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_native_saves PRIVATE -Wall -Wextra)
endif()
