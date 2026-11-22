# SPDX-License-Identifier: CC0-1.0
# x86-64 macOS toolchain (M1 in docs/MACOS.md: strategy A as on Linux x64, docs/X64-PLAN.md 0.13).
# NOT YET USED ON A MAC (2026-11-13): the Mach-O compile probe (tools/macos/macho_probe.py) and an
# SDK-less ld64.lld link probe are all that ran.  Runs on Intel Macs and, through Rosetta 2, on
# Apple Silicon.
#
# The game keeps every pointer it stores in 4 bytes (the derived tree, tools/x64/derive.py +
# tools/macos/macho_stage.py), so every address game code can see must be below 2 GB:
#   * the image: non-PIE (-no_pie) with a SMALL __PAGEZERO.  The default __PAGEZERO is 4 GB and
#     would put the image above it; -pagezero_size 0x400000 puts __TEXT at 0x400000, the
#     Windows / Linux x64 image base (ld64.lld ignores -image_base and places __TEXT right after
#     __PAGEZERO).  The data layer's `.long sym` words are X86_64_RELOC_UNSIGNED length 2;
#     ld64.lld resolves them in a non-PIE image but links them SILENTLY into a PIE too (no
#     rebase for a 4-byte word): tools/macos/machocheck.py (link gate) checks MH_PIE is clear;
#   * game RAM, fiber stacks, the port's malloc / operator new: src/runtime/crt0.c,
#     fiber_ucontext.c, src/x64/lowmem_macos.c (cmake/x64.cmake);
#   * everything else (SDL, MoltenVK, system frameworks) may live high.
#
#  * Native on a Mac (Xcode command-line tools for the SDK; LLVM >= 20 with lld for the game
#    flags, e.g. Homebrew `llvm` + `lld`; Apple clang lacks -fwrapv-pointer):
#      cmake -S . -B build/macos-x64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-macos-x64.cmake \
#            -DRG_X64_SRC=<derived tree after macho_stage.py> [-DRG_CLANG_ROOT=<llvm bin>]
#  * Cross from Windows / Linux: -DRG_MACOS_SDK=<MacOSX.sdk> (the SDK's licence ties it to Apple
#    hardware: docs/MACOS.md "Decisions").

set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_OSX_ARCHITECTURES x86_64 CACHE STRING "" FORCE)
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  # macOS 11: the oldest release Rosetta 2 shipped with; SDL3 needs >= 10.13
  set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "" FORCE)
endif()

list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES RG_MACOS_SDK RG_CLANG_ROOT)

set(_rg_hints)
if(RG_CLANG_ROOT)
  list(APPEND _rg_hints "${RG_CLANG_ROOT}")
endif()
if(CMAKE_HOST_WIN32)
  list(APPEND _rg_hints "${CMAKE_CURRENT_LIST_DIR}/../../tools/llvm/bin")
endif()
list(APPEND _rg_hints /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin)
find_program(RG_CLANG   NAMES clang   HINTS ${_rg_hints} REQUIRED)
find_program(RG_CLANGXX NAMES clang++ HINTS ${_rg_hints} REQUIRED)
set(CMAKE_C_COMPILER   "${RG_CLANG}")
set(CMAKE_CXX_COMPILER "${RG_CLANGXX}")
set(CMAKE_OBJC_COMPILER "${RG_CLANG}")
get_filename_component(_rg_llvm_bin "${RG_CLANG}" DIRECTORY)
find_program(RG_LLVM_AR     NAMES llvm-ar     HINTS "${_rg_llvm_bin}" NO_DEFAULT_PATH)
find_program(RG_LLVM_RANLIB NAMES llvm-ranlib HINTS "${_rg_llvm_bin}" NO_DEFAULT_PATH)
if(RG_LLVM_AR)
  set(CMAKE_AR "${RG_LLVM_AR}" CACHE FILEPATH "" FORCE)
endif()
if(RG_LLVM_RANLIB)
  set(CMAKE_RANLIB "${RG_LLVM_RANLIB}" CACHE FILEPATH "" FORCE)
endif()

set(RG_TARGET_TRIPLE x86_64-apple-macos${CMAKE_OSX_DEPLOYMENT_TARGET})
set(CMAKE_C_COMPILER_TARGET   ${RG_TARGET_TRIPLE})
set(CMAKE_CXX_COMPILER_TARGET ${RG_TARGET_TRIPLE})

if(RG_MACOS_SDK)
  set(CMAKE_OSX_SYSROOT "${RG_MACOS_SDK}" CACHE PATH "" FORCE)
  set(CMAKE_FIND_ROOT_PATH "${RG_MACOS_SDK}")
  set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
  set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
  set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
  set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
endif()

# -fms-extensions: __ptr32 / __uptr (RG_P32, SCE_P32, CRT_P32).  -mdynamic-no-pic: absolute
# addressing where Darwin allows it (the image is non-PIE); the data layer's `.long sym` words
# need the non-PIE link below, not this flag.
set(CMAKE_C_FLAGS_INIT   "-fms-extensions -mdynamic-no-pic")
set(CMAKE_CXX_FLAGS_INIT "-fms-extensions -mdynamic-no-pic")
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)

find_program(RG_LD64_LLD NAMES ld64.lld HINTS "${_rg_llvm_bin}")
if(RG_LD64_LLD)
  set(_rg_ld "-fuse-ld=lld")
else()
  # Apple's ld: -no_pie is deprecated for x86_64 but still honoured; untested
  set(_rg_ld "")
  message(WARNING "macOS x64: ld64.lld not found; using the system linker (untested, docs/MACOS.md)")
endif()
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "${_rg_ld} -Wl,-no_pie -Wl,-pagezero_size,0x400000")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_rg_ld}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_rg_ld}")
