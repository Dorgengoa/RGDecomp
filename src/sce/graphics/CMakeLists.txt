# SPDX-License-Identifier: CC0-1.0
# libdma / libgraph / libpkt SDK surface over the DMAC + GS models
# (docs/DMAC.md "SDK surface").
add_library(rg_sce_graphics STATIC
  libdma.h libgraph.h libpkt.h graphics_internal.h
  libdma.c libgraph.c libpkt.c graphics_game_names.c)
target_include_directories(rg_sce_graphics PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(rg_sce_graphics PUBLIC rg_ps2_dmac rg_ps2_gs rg_ps2_vif rg_ps2_kernel rg_native_threads rg_flags)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_sce_graphics PRIVATE -Wall -Wextra)
endif()

# (emurt gsin 2026-11-20) rg_sce_graphics_native is gone: the native-only rg-game links no libgraph / libpkt / libdma
# (its display and draw environments are src/native/render/nr_display.c, its frame list nr_fx.c); cmake/native_only.cmake
# drops rg_sce_graphics from the native clones.  This library is the oracle twin's (and the DMAC tests').
