# SPDX-License-Identifier: CC0-1.0
# EE kernel SDK surface (sceKernel / libkernl names) over rg_ps2_kernel.
add_library(rg_sce_kernel STATIC
  eekernel.h
  eekernel.c
  kcensus.h
  kcensus.c)
target_include_directories(rg_sce_kernel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rg_sce_kernel PUBLIC rg_ps2_kernel rg_native_threads rg_flags)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_sce_kernel PRIVATE -Wall -Wextra)
endif()

# rg-game (RG_NATIVE_ONLY) links none of this: the native game loop implements the C2 names
# (src/native/threads/rg_loop.c, rg_native_loop; emurt lane kern)

# native threads (docs/NATIVE-THREADS.md): the game reaches it through this library
add_subdirectory(${PROJECT_SOURCE_DIR}/src/native/threads ${CMAKE_BINARY_DIR}/src/native/threads)

# tests/kernel (CTest)
add_subdirectory(${PROJECT_SOURCE_DIR}/tests/kernel ${CMAKE_BINARY_DIR}/tests/kernel)
