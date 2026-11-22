# SPDX-License-Identifier: CC0-1.0
# Native IOP lane (docs/NATIVE-IOP.md): RG_IOP mode switch + census counters (oracle builds).
# A leaf library: the HLE layers (src/ps2/sif, src/ps2/iop, src/ps2/padmc) and the
# SDK surface (src/sce/sif, src/sce/padmc) link it to count themselves.
add_library(rg_native_iop STATIC rg_iop.h rg_iop.c rg_iop_fio.h)
target_include_directories(rg_native_iop PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# (emufinal av r4, R15) the fd file table the game's FileSlot type-0 path calls (rg_iop_fio.h: host0: /
# cdrom0: names on host stdio files) is a host file service with no IOP in it: it is compiled into the
# native file service library (rg_native_fs, docs/NATIVE-FS.md), so a native-only rg-game links nothing
# of rg_native_iop (rg_iop.c is oracle-only, RG_IOP_NATIVE_ONLY_CONSTANTS).  Its users keep including
# rg_iop_fio.h from here and get the code through this PUBLIC link.
target_sources(rg_native_fs PRIVATE rg_iop_fio.c)
target_link_libraries(rg_native_iop PUBLIC rg_native_fs PRIVATE rg_flags)
if(WIN32)
  target_compile_definitions(rg_native_iop PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_native_iop PRIVATE -Wall -Wextra)
endif()
