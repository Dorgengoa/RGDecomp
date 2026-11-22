cmake_minimum_required(VERSION 3.25)

# Rogue Galaxy PC port.  Configure with a toolchain file from cmake/ (i686
# first, PLAN.md D1); tools/build.ps1 does it on Windows.
project(rgport LANGUAGES C CXX)

# RG_ARCH, from the toolchain: i686 (PLAN.md D1: the default and shipping build,
# cmake/toolchain-i686-*.cmake) or x64 (P7 strategy A, docs/X64-PLAN.md: an x64 exe
# whose whole address space stays below 2 GB; cmake/toolchain-x64-windows-clang.cmake,
# cmake/x64.cmake).  Nothing below changes for i686.
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(RG_ARCH i686)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8 AND (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
  # x64: Windows (cmake/toolchain-x64-windows-clang.cmake) or Linux
  # (cmake/toolchain-linux-x64.cmake, docs/LINUX.md "x64 Linux")
  set(RG_ARCH x64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8 AND APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
  # macOS x86_64 (Intel Macs; Apple Silicon through Rosetta 2): strategy A as on Linux
  # (cmake/toolchain-macos-x64.cmake, docs/MACOS.md).  Native arm64 is not supported: AArch64
  # has no __ptr32 lowering and macOS arm64 reserves the low 4 GB (docs/MACOS.md "M2").
  set(RG_ARCH x64)
else()
  message(FATAL_ERROR "rgport builds i686 (cmake/toolchain-i686-*.cmake) or x64 "
                      "(cmake/toolchain-x64-windows-clang.cmake, cmake/toolchain-linux-x64.cmake, docs/X64-PLAN.md)")
endif()
message(STATUS "RG_ARCH=${RG_ARCH}")
# wrong-CRT guard (docs/TOOLCHAIN.md "Wrong CRT / STL"): Windows builds only inside the vcvars
# environment they were configured with; rg_crtguard_finalize() at the end wires it to every target
include(cmake/crtguard.cmake)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# D9 native-only configuration (docs/NATIVE-ONLY.md): rg-game links native-only clones
# of the SDK layer and runtime (RG_NATIVE_ONLY=1) and none of the IOP / SIF / pad+card
# server / sound / SPU2 / CDVD / EE-kernel HLE oracles nor the VU0 model; tests keep
# linking those directly, and rg-game-oracle (EXCLUDE_FROM_ALL) is the same-tree twin
# with the oracles.  Default ON since 2026-10-18 (docs/NATIVE-CPU.md section 8); an
# existing build dir keeps its cached value.
option(RG_NATIVE_ONLY "rg-game without the IOP/sound/CDVD/kernel HLE oracles (docs/NATIVE-ONLY.md)" ON)
# RG_NATIVE_ONLY rg-game: the overlays as a native module table (src/native/ovl, no
# retail-address arena; docs/OVERLAY.md section 8) instead of the arena manager.  Default
# ON since 2026-10-25 (gates: docs/bringup/BRINGUP-HISTORY.md "D9 residue"); OFF = the arena
# manager in the native-only exe too (A/B)
option(RG_NATIVE_OVL "native-only rg-game: overlays as native modules (docs/OVERLAY.md section 8)" ON)
# (emufinal fold) RG_NATIVE_DEVSVC folded into the defaults (lane L5dev, PLAN.md D9; docs/NATIVE-IOP.md
# section 6): the game's pad / memory-card / boot / disc call sites call the native services by name.  No
# option; the define (every target, the oracle twin included) and the variable stay only until
# tools/native/emufinal_switchgrep.py finds no file testing them (Phase C removes these two lines).


# PLAN.md D2: SSE float (no x87 excess precision), MIPS-like integer and
# aliasing semantics, -O1 (the game sources: RG_GAME_OPT, default -O2 since the
# UB audit, cmake/game.cmake and docs/UB-AUDIT.md).
# (x64: no -m32; SSE2 is the baseline there)
set(RG_ARCH_FLAGS)
if(RG_ARCH STREQUAL "i686")
  set(RG_ARCH_FLAGS -m32)
endif()
set(RG_COMMON_FLAGS
  ${RG_ARCH_FLAGS} -msse2 -mfpmath=sse
  -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks
  -O1)

# The optimisation level is set ONLY by RG_COMMON_FLAGS: strip CMake's
# per-config -O2/-O3 so a Release build does not silently differ.
foreach(lang C CXX)
  foreach(cfg RELEASE RELWITHDEBINFO MINSIZEREL DEBUG)
    string(REGEX REPLACE "(^| )-O[0-9sz]( |$)" " " CMAKE_${lang}_FLAGS_${cfg} "${CMAKE_${lang}_FLAGS_${cfg}}")
  endforeach()
endforeach()

add_library(rg_flags INTERFACE)
target_compile_options(rg_flags INTERFACE ${RG_COMMON_FLAGS})
if(NOT WIN32)
  # libm is separate from libc on Linux (docs/LINUX.md); nearly every target
  # links rg_flags.
  target_link_libraries(rg_flags INTERFACE m)
endif()

# x64: the link-flag gate on every executable and the derived game tree
# (cmake/x64.cmake, docs/X64-PLAN.md step 1); before the first target
if(RG_ARCH STREQUAL "x64")
  include(cmake/x64.cmake)
  rg_x64_setup()
endif()

# ---- smoke test: proves the toolchain produces a running 32-bit exe
add_executable(rg-smoke src/host/smoke.c)
target_link_libraries(rg-smoke PRIVATE rg_flags)

enable_testing()
add_test(NAME smoke COMMAND rg-smoke)
set_tests_properties(smoke PROPERTIES LABELS port)

add_subdirectory(src/ps2/kernel)
add_subdirectory(src/sce/kernel)
add_subdirectory(src/ps2/cdvd)
add_subdirectory(src/sce/cdvd)
add_subdirectory(tests/cdvd)
add_subdirectory(src/native/fs)   # native host file service (docs/NATIVE-FS.md)
add_subdirectory(tests/native_fs)
add_subdirectory(src/native/audio)   # native audio engine (docs/NATIVE-AUDIO.md)
add_subdirectory(tests/native_audio)
add_subdirectory(src/ps2/vu)
add_subdirectory(src/ps2/vif)
add_subdirectory(tests/vu)
add_subdirectory(src/ps2/gs)
add_subdirectory(tests/gs)
add_subdirectory(src/ps2/spin)
add_subdirectory(tests/spin)
add_subdirectory(src/ps2/iop)
add_subdirectory(src/ps2/sif)
add_subdirectory(src/sce/sif)
add_subdirectory(src/ps2/padmc)
add_subdirectory(tests/padmc ${CMAKE_BINARY_DIR}/tests/padmc)   # libpad + libmc: a test fixture (emufinal fold)
add_subdirectory(src/ps2/dmac)
add_subdirectory(src/sce/graphics)
add_subdirectory(tests/dmac)
add_subdirectory(src/ps2/hwbus)   # HW_R*/HW_W* register bus (docs/HWBUS.md)
add_subdirectory(tests/hwbus)
add_subdirectory(src/ps2/overlay)  # overlay manager + generated registry (docs/OVERLAY.md)
add_subdirectory(src/native/ovl)   # native module table for the overlays (docs/OVERLAY.md section 8)
add_subdirectory(tests/overlay)
# sound: SPU2 engine + sdr_driver/SK/pcm_mixer HLE (docs/SOUND.md)
add_subdirectory(src/ps2/spu)
add_subdirectory(src/ps2/iop/sound)
add_subdirectory(tests/sound)

# ---- port headers + VU0 model (docs/PORT-HEADERS.md)
# Game code sees: -include port/prelude.h, then include/ (port replacement
# headers: vu0inline.h, libvu0.h, port/*) AHEAD of game/include.
# RG_GAME_TREE: the generated game tree to build (default game/).  Diagnostic
# builds point it at a scratch ingest, e.g. the stack-guard census
# (docs/PROTOS.md "Stack-block census", RG_PROTOS_SB_GUARD).
set(RG_GAME_TREE "${CMAKE_SOURCE_DIR}/game" CACHE PATH "generated game tree (tools/ingest.py --out)")
add_library(rg_game_headers INTERFACE)
target_include_directories(rg_game_headers INTERFACE
  ${CMAKE_SOURCE_DIR}/include ${RG_GAME_TREE}/include)
if(RG_ARCH STREQUAL "x64")
  # RG_P32 / RG_FPC: the x64 spellings of the ptr32 stage (include/port/x64.h)
  target_compile_options(rg_game_headers INTERFACE "SHELL:-include port/x64.h")
endif()
target_compile_options(rg_game_headers INTERFACE
  "SHELL:-include port/prelude.h")

# VU0 macro code (docs/NATIVE-CPU.md): model = one global register file + VU
# float rules + vcallms on the VU interpreter (the bring-up model, the oracle);
# local = a register file per translation unit (cross-file protocols share a
# named context), the microprogram as native C, VU float rules (bit-identical
# to model); native = local + IEEE single arithmetic (the default, USER 10-18; not
# bit-faithful: the first battle plays out differently, docs/NATIVE-CPU.md).
set(RG_VU0_MODE "native" CACHE STRING "VU0 macro code: model | local | native")
set_property(CACHE RG_VU0_MODE PROPERTY STRINGS model local native)
set(RG_VU0_DEFS)
if(RG_VU0_MODE STREQUAL "local")
  set(RG_VU0_DEFS RG_VU0_LOCAL=1)
elseif(RG_VU0_MODE STREQUAL "native")
  set(RG_VU0_DEFS RG_VU0_LOCAL=1 RG_VU0_IEEE=1)
elseif(NOT RG_VU0_MODE STREQUAL "model")
  message(FATAL_ERROR "RG_VU0_MODE must be model, local or native (got ${RG_VU0_MODE})")
endif()
target_compile_definitions(rg_game_headers INTERFACE ${RG_VU0_DEFS})
message(STATUS "RG_VU0_MODE=${RG_VU0_MODE}")

# rg_vu0: the global register file + vcallms, built in RG_VU0_MODE (local /
# native: vcallms refuses, no interpreter use); rg_vu0_oracle: always the model
# (vcallms on the VU interpreter), for the tests that check the model itself.
foreach(t rg_vu0 rg_vu0_oracle)
  add_library(${t} STATIC src/ps2/vu0.c src/ps2/vu0_micro.c)  # + vcallms (micro mode)
  # (emufinal fold) the model headers: src/sce/vu0/model (oracle / tests only)
  target_include_directories(${t} PUBLIC ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src/sce/vu0/model)
  target_link_libraries(${t} PRIVATE rg_flags rg_ps2_vu)
endforeach()
target_compile_definitions(rg_vu0 PRIVATE ${RG_VU0_DEFS})
target_compile_definitions(rg_vu0_oracle PRIVATE RG_VU0_ORACLE=1)

# ---- tests: u128 substitute, VU0 model + headers, vu0asm stage end to end
find_program(RG_PYTHON NAMES python3 python )
find_program(RG_PYTHON NAMES python3 python)
set(RG_XLAT_OUT ${CMAKE_BINARY_DIR}/xlat)
set(RG_XLAT_SRCS)
foreach(x push_apart lerp_gnu)
  add_custom_command(
    OUTPUT ${RG_XLAT_OUT}/${x}.c
    COMMAND ${CMAKE_COMMAND} -E make_directory ${RG_XLAT_OUT}
    COMMAND ${RG_PYTHON} ${CMAKE_SOURCE_DIR}/tools/portxform.py
            int128,gccvarargs,vu0asm,asmexclude
            ${CMAKE_SOURCE_DIR}/tests/xlat/${x}.c ${RG_XLAT_OUT}/${x}.c
    DEPENDS ${CMAKE_SOURCE_DIR}/tests/xlat/${x}.c ${CMAKE_SOURCE_DIR}/tools/portxform.py
    COMMENT "portxform: tests/xlat/${x}.c")
  list(APPEND RG_XLAT_SRCS ${RG_XLAT_OUT}/${x}.c)
endforeach()

# dialect `bitfield-gcc`: the staged fixture has mwcc's bitfield layout; the raw one
# (clang's MSVC layout) must fail
add_custom_command(
  OUTPUT ${RG_XLAT_OUT}/bitfields.c
  COMMAND ${CMAKE_COMMAND} -E make_directory ${RG_XLAT_OUT}
  COMMAND ${RG_PYTHON} ${CMAKE_SOURCE_DIR}/tools/portxform.py dialect
          ${CMAKE_SOURCE_DIR}/tests/xlat/bitfields.c ${RG_XLAT_OUT}/bitfields.c
  DEPENDS ${CMAKE_SOURCE_DIR}/tests/xlat/bitfields.c ${CMAKE_SOURCE_DIR}/tools/portxform.py
  COMMENT "portxform dialect: tests/xlat/bitfields.c")
add_executable(rg-test-bitfields ${RG_XLAT_OUT}/bitfields.c)
target_link_libraries(rg-test-bitfields PRIVATE rg_flags)
add_test(NAME dialect.bitfields COMMAND rg-test-bitfields)
add_executable(rg-test-bitfields-raw tests/xlat/bitfields.c)
target_link_libraries(rg-test-bitfields-raw PRIVATE rg_flags)
add_test(NAME dialect.bitfields_control COMMAND rg-test-bitfields-raw)
set_tests_properties(dialect.bitfields dialect.bitfields_control PROPERTIES LABELS port)
set_tests_properties(dialect.bitfields_control PROPERTIES WILL_FAIL TRUE)

add_executable(rg-test-u128 tests/test_u128.c tests/test_u128_cpp.cpp)
target_include_directories(rg-test-u128 PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(rg-test-u128 PRIVATE rg_flags)
add_test(NAME u128 COMMAND rg-test-u128)
set_tests_properties(u128 PROPERTIES LABELS port)

add_executable(rg-test-vu0 tests/test_vu0.c tests/test_libvu0.c ${RG_XLAT_SRCS})
target_link_libraries(rg-test-vu0 PRIVATE rg_flags rg_game_headers rg_vu0_oracle)
target_compile_definitions(rg-test-vu0 PRIVATE RG_VU0_ORACLE=1)  # checks the model itself
# (emufinal fold) the model headers (vu0inline.h, libvu0.h: the PORT copies) ahead of game/include
target_include_directories(rg-test-vu0 BEFORE PRIVATE ${CMAKE_SOURCE_DIR}/src/sce/vu0/model)
# the vu0asm stage output calls the model (rg_vu0_*): port/prelude.h no longer includes it
set_source_files_properties(${RG_XLAT_SRCS} PROPERTIES COMPILE_OPTIONS "-include;port/vu0.h")
add_test(NAME vu0 COMMAND rg-test-vu0)
set_tests_properties(vu0 PROPERTIES LABELS port)

# the native renderer's generated overrides still equal their generator's output over game/
if(RG_PYTHON)
endif()

# ---- game/ as OBJECT libraries rg_game_<image> + umbrella rg_game_objs
# (EXCLUDE_FROM_ALL; source list from game/MANIFEST.tsv; cmake/game.cmake)
include(cmake/game.cmake)
if(RG_ARCH STREQUAL "x64")
  rg_x64_game()
endif()
add_subdirectory(tests/devirt)    # devirt stage: layout, real fixtures, retail cross-check
add_subdirectory(tests/protos)    # protos stage: ABI regression fixture + deliberate-fault controls

# ---- excluded-symbol providers (docs/BINDINGS.md): libvu0 on the VU0 model,
# the C/C++ runtime under game names; tests compile overrides with the game
# flags, so this comes after cmake/game.cmake.  ctest -L bindings
add_subdirectory(src/sce/vu0)
add_subdirectory(src/native/math)   # the game's vector math (sceVu0* names, rgv_srt), port/vmath.h rules (docs/NATIVE-CPU.md 9)
add_subdirectory(src/crt)
add_subdirectory(tests/bindings)

# ---- host shell: SDL3 window/input/audio/pacing (docs/HOST.md).  Needs the
# GS model (demo) and RG_PYTHON (tests), so it comes after both.
option(RG_HOST "Build src/host (fetches + builds SDL3, docs/HOST.md)" ON)
# typed settings registry + menu model (docs/SETTINGS.md); pure C, no SDL
add_subdirectory(src/settings)
# exe / window icon from the player's data/ (docs/ICON.md) and Discord Rich Presence over
# the local IPC pipe (docs/DISCORD.md); both self-contained, no game art in the tree
add_subdirectory(src/icon)
add_subdirectory(src/discord)
# online Insectron 2-Player Battle transport (lane insnet, docs/INSECTRON-VERSUS.md); plain sockets
add_subdirectory(src/net)
if(RG_HOST)
  add_subdirectory(src/host)
  add_subdirectory(tests/host)
  # registry + input-action layer tests (docs/SETTINGS.md, docs/INPUT.md)
  add_subdirectory(tests/settings)
endif()

# ---- GPU GS renderer: Direct3D 11, Windows only (docs/GPU.md).  After
# src/host so it can give rg-host-demo its --gpu path.
add_subdirectory(src/gpu)
add_subdirectory(tests/gpu)
add_subdirectory(src/native/render)   # native renderer, scene side (docs/NATIVE-RENDER.md)

# ---- platform runtime: boots every model under the host shell (docs/RUNTIME.md)
if(RG_HOST)
  add_subdirectory(src/runtime)
  add_subdirectory(tests/runtime)
endif()

# ---- movies: CC0 MPEG-2 decoder + movie service replacing the game's movie layer
# (docs/MOVIE.md).  After src/host so rg-movie-play gets its --window path.
add_subdirectory(src/movie)
add_subdirectory(tests/movie)

# ---- state-trace recorder: the port side of the PCSX2 lockstep (docs/TRACE-PORT.md).
# After src/runtime: it hooks rg-runtime-demo and uses rg_runtime when RG_HOST is on.
add_subdirectory(src/trace)
add_subdirectory(tests/trace)

# ---- port save states / test fixtures (docs/TEST-FIXTURES.md): rg-game only.
add_subdirectory(src/savestate)

# ---- the game executable rg-game (EXCLUDE_FROM_ALL; docs/LINK.md).  Last: it
# links the game objects (cmake/game.cmake) with every port library above.
include(cmake/game_link.cmake)
# save-state tests (docs/TEST-FIXTURES.md): need the rg-game target
add_subdirectory(tests/fixtures)
# D9 link gate (docs/NATIVE-ONLY.md): reads the rg-game map
add_subdirectory(tests/native_only)

# Linux and Windows i686: the VU0 libraries get the game objects' float-sqrt mapping
# (port/sqrtf_map.h: rounded to nearest whatever the CRT's sqrtf does; cmake/game.cmake,
# docs/LINUX.md "Float sqrt", docs/TOOLCHAIN.md "MSVC toolset")
if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR WIN32) AND NOT RG_ARCH STREQUAL "x64")
  foreach(d src/native/math src/sce/vu0)
    if(EXISTS ${CMAKE_SOURCE_DIR}/${d}/CMakeLists.txt)
      get_property(_t DIRECTORY ${CMAKE_SOURCE_DIR}/${d} PROPERTY BUILDSYSTEM_TARGETS)
      foreach(t ${_t})
        get_target_property(_ty ${t} TYPE)
        if(NOT _ty STREQUAL "INTERFACE_LIBRARY")
          target_compile_options(${t} PRIVATE "SHELL:-include port/sqrtf_map.h")
        endif()
      endforeach()
    endif()
  endforeach()
endif()

# x64: start-up low-address self-check in every executable + tests/x64 (cmake/x64.cmake)
if(RG_ARCH STREQUAL "x64")
  rg_x64_finalize()
endif()

# wrong-CRT guard: every target waits for rg_crt_env; rg-game / rg-game-oracle get the post-link
# map check (tools/native/crtcheck.py).  Last, so it sees every target.
rg_crtguard_finalize()
