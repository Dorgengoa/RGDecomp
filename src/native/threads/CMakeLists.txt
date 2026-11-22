# SPDX-License-Identifier: CC0-1.0
# Native threads and timing (docs/NATIVE-THREADS.md).  Added from src/sce/kernel/CMakeLists.txt
# (the game links it through rg_sce_kernel), so the top-level list stays untouched.
#
#   rg_native_fiber        host coroutines on fixed-address stacks (save states): the flows'
#                          stacks; shared with the HLE (src/ps2/kernel)
#   rg_native_kernel       the native kernel table: the frame-driven implementation of the ps2k
#                          API (kapi/ps2k.h) under rg_nk_* names; a default build's dispatcher
#                          (src/ps2/kernel/kdispatch.c) forwards to it for RG_THREADS=native
#   rg_native_loop         RG_NATIVE_ONLY: the native game loop (rg_loop.c: tasks, steps, sync objects,
#                          logic time, the pump; the game stack src/savestate/ss_stack.c; paced mode
#                          rg_pace.c).  rg-game links it in place of rg_ps2_kernel, rg_ps2_spin,
#                          rg_sce_kernel and rg_native_threads (cmake/native_only.cmake): no kernel
#                          table, no fibers, no spin stage, no libkernl (emurt lane kern)
#   rg_native_threads      RG_THREADS mode, the frame driver (rg_frame.c), paced mode (rg_pace.c),
#                          the game's timer-0 frame clock over logic time (rg_logic_time.c): the
#                          oracle twin, the default build and the tests

# ---- host coroutines --------------------------------------------------------------------
add_library(rg_native_fiber STATIC fiber/fiber.h fiber/fiber_arena.h fiber/fiber_arena.c kapi/ps2k_ss.h)
if(WIN32)
  target_sources(rg_native_fiber PRIVATE fiber/fiber_win32.c)
else()
  target_sources(rg_native_fiber PRIVATE fiber/fiber_ucontext.c)
endif()
target_include_directories(rg_native_fiber PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/fiber ${CMAKE_CURRENT_SOURCE_DIR}/kapi)
target_link_libraries(rg_native_fiber PRIVATE rg_flags)
if(RG_ASAN)   # check build (cmake/game.cmake): fiber switches announced to the sanitizer
  target_compile_definitions(rg_native_fiber PRIVATE RG_ASAN=1)
endif()

# ---- the native kernel table ------------------------------------------------------------
set(_rg_nk_src kapi/ps2k.h kapi/ps2k_ss.h kapi/ps2k_rename.h kapi/ps2k_api.inc
  rg_nk_internal.h rg_nk.c rg_nk_irq.c rg_nk_ss.c)
add_library(rg_native_kernel STATIC ${_rg_nk_src})
target_include_directories(rg_native_kernel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/kapi)
target_link_libraries(rg_native_kernel PUBLIC rg_native_fiber PRIVATE rg_flags)
set(_rg_nt_targets rg_native_fiber rg_native_kernel)
# ---- the native game loop (rg-game) ------------------------------------------------------
if(RG_NATIVE_ONLY)
  add_library(rg_native_loop STATIC rg_loop_host.h rg_loop.c rg_pace.h rg_pace.c
    ${PROJECT_SOURCE_DIR}/src/savestate/ss_stack.h ${PROJECT_SOURCE_DIR}/src/savestate/ss_stack.c)
  target_include_directories(rg_native_loop PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(rg_native_loop PRIVATE rg_flags)
  target_compile_definitions(rg_native_loop PRIVATE RG_NATIVE_ONLY=1)
  if(RG_ASAN)
    target_compile_definitions(rg_native_loop PRIVATE RG_ASAN=1)
  endif()
  list(APPEND _rg_nt_targets rg_native_loop)
  # ctest -L loop (and -L kernel): the loop without the game (rg_loop_tests.c)
  add_executable(rg-loop-tests rg_loop_tests.c)
  target_link_libraries(rg-loop-tests PRIVATE rg_native_loop rg_flags)
  foreach(t ids fields timers steps machine ss t0)
    add_test(NAME loop.${t} COMMAND rg-loop-tests ${t})
    set_tests_properties(loop.${t} PROPERTIES TIMEOUT 60 LABELS "loop;kernel")
  endforeach()
endif()

# ---- RG_THREADS, the frame driver, paced mode -------------------------------------------
add_library(rg_native_threads STATIC rg_threads.h rg_threads.c rg_frame.c rg_pace.h rg_pace.c
  rg_logic_time.c)
target_include_directories(rg_native_threads PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rg_native_threads PUBLIC rg_ps2_kernel PRIVATE rg_flags)
list(APPEND _rg_nt_targets rg_native_threads)

foreach(t ${_rg_nt_targets})
  if(WIN32)
    target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()
  if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(${t} PRIVATE -Wall -Wextra)
  endif()
endforeach()
