# SPDX-License-Identifier: CC0-1.0
# Pad + memory card tests (top CMakeLists.txt). ctest -L padmc
# (emufinal fold) rg_sce_padmc = libpad + libmc (the EE SDK client of the IOP-HLE pad / card servers,
# src/ps2/padmc) + rg_npad (libpad's former native service): a TEST FIXTURE in sdk/ since RG_NATIVE_DEVSVC was
# folded.  The game calls the game pad / save services directly; no game executable links this library.
add_library(rg_sce_padmc STATIC sdk/libpad.h sdk/libpad.c sdk/libmc.h sdk/libmc.c sdk/rg_npad.h sdk/rg_npad.c)
target_include_directories(rg_sce_padmc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
target_link_libraries(rg_sce_padmc PUBLIC rg_native_input rg_native_saves rg_native_iop
  rg_ps2_padmc rg_sce_sif rg_ps2_sif rg_ps2_kernel PRIVATE rg_flags)
if(WIN32)
  target_compile_definitions(rg_sce_padmc PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_sce_padmc PRIVATE -Wall -Wextra)
endif()

add_executable(rg-padmc-tests padmc_tests.c)
target_link_libraries(rg-padmc-tests PRIVATE rg_sce_padmc rg_ps2_padmc rg_sce_sif rg_sce_kernel
  rg_ps2_sif rg_ps2_iop rg_ps2_kernel rg_native_input rg_native_saves rg_native_iop rg_flags)
if(WIN32)
  target_compile_definitions(rg-padmc-tests PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
endif()


# (emufinal fold) pad_game / mc_game (the game's pad and save code on the SDK fixture) deleted: the game
# calls the game pad / save services directly since RG_NATIVE_DEVSVC was folded
set(RG_PADMC_TESTS pad_stable pad_mapping pad_replay pad_rumble pad_analog_lock mc_files mc_errors mc_async mc_persist
  mc_card_states mc_save_cycle mc_full mc_exact_fit mc_corrupt mc_write_fail mc_backup mc_layout)

foreach(t IN LISTS RG_PADMC_TESTS)
  add_test(NAME padmc.${t} COMMAND rg-padmc-tests ${t})
  set_tests_properties(padmc.${t} PROPERTIES TIMEOUT 120 LABELS padmc
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR};RG_IOP_QUIET=1")
endforeach()


# RG_IOP=native (docs/NATIVE-IOP.md): the same tests with libpad / libmc on the native pad
# and save services (no padman / mcserv / SIF); own card directory.  Controls: the armed
# checks must fail natively too.
set(_rg_padmc_native_dir ${CMAKE_CURRENT_BINARY_DIR}/native)
file(MAKE_DIRECTORY ${_rg_padmc_native_dir})
foreach(t IN LISTS RG_PADMC_TESTS)
  add_test(NAME padmc.native.${t} COMMAND rg-padmc-tests ${t})
  set_tests_properties(padmc.native.${t} PROPERTIES TIMEOUT 120 LABELS "padmc;native_iop"
    ENVIRONMENT "RG_PADMC_TMP=${_rg_padmc_native_dir};RG_IOP=native;RG_IOP_QUIET=1")
endforeach()
foreach(t pad_stable pad_mapping pad_analog_lock mc_files mc_async)
  add_test(NAME padmc.native.${t}_control COMMAND rg-padmc-tests ${t}_control)
  set_tests_properties(padmc.native.${t}_control PROPERTIES WILL_FAIL TRUE TIMEOUT 120 LABELS "padmc;native_iop"
    ENVIRONMENT "RG_PADMC_TMP=${_rg_padmc_native_dir};RG_IOP=native;RG_IOP_QUIET=1")
  set_tests_properties(padmc.native.${t} padmc.native.${t}_control PROPERTIES RESOURCE_LOCK padmc_native_dir_${t})
endforeach()
# (emufinal fold) npad_equiv (libpad's rg_npad vs padman) deleted with rg_npad's place in the game

# (emurt dev) the game pad record and the save calls without device timing (device_tests.c); the
# controls expect the opposite at one point and must fail
add_executable(rg-device-tests device_tests.c)
target_link_libraries(rg-device-tests PRIVATE rg_native_input rg_native_saves rg_flags)
if(WIN32)
  target_compile_definitions(rg-device-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
foreach(t pad_record save_now)
  add_test(NAME padmc.device.${t} COMMAND rg-device-tests ${t})
  add_test(NAME padmc.device.${t}_control COMMAND rg-device-tests ${t}_control)
  set_tests_properties(padmc.device.${t} padmc.device.${t}_control PROPERTIES TIMEOUT 60 LABELS "padmc;native_iop"
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR}" RESOURCE_LOCK padmc_device)
  set_tests_properties(padmc.device.${t}_control PROPERTIES WILL_FAIL TRUE)
endforeach()

# (emurt dev) gamepad_equiv: the game pad record answers every call the game's pad code makes as the
# previous service did at native device timing (sdk/rg_gamepad_ref.c, a frozen TEST reference)
add_executable(rg-gamepad-equiv gamepad_equiv.c sdk/rg_gamepad_ref.h sdk/rg_gamepad_ref.c)
target_include_directories(rg-gamepad-equiv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
target_link_libraries(rg-gamepad-equiv PRIVATE rg_native_input rg_flags)
if(WIN32)
  target_compile_definitions(rg-gamepad-equiv PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME padmc.gamepad_equiv COMMAND rg-gamepad-equiv 300)
set_tests_properties(padmc.gamepad_equiv PROPERTIES TIMEOUT 300 LABELS "padmc;native_iop")

# Persistence across processes: one process writes the card, a second reads it.
add_test(NAME padmc.mc_persist_write COMMAND rg-padmc-tests mc_persist_write)
add_test(NAME padmc.mc_persist_read COMMAND rg-padmc-tests mc_persist_read)
set_tests_properties(padmc.mc_persist_write PROPERTIES FIXTURES_SETUP padmc_card LABELS padmc
  TIMEOUT 60 ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(padmc.mc_persist_read PROPERTIES FIXTURES_REQUIRED padmc_card LABELS padmc
  TIMEOUT 60 ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR}")

# A crash mid-save: one process writes half a save over an old one and exits without
# flush / close / shutdown; a second process must find the old save whole.
add_test(NAME padmc.mc_crash_write COMMAND rg-padmc-tests mc_crash_write)
add_test(NAME padmc.mc_crash_read COMMAND rg-padmc-tests mc_crash_read)
add_test(NAME padmc.mc_crash_read_control COMMAND rg-padmc-tests mc_crash_read_control)
set_tests_properties(padmc.mc_crash_write PROPERTIES FIXTURES_SETUP padmc_crash LABELS padmc
  TIMEOUT 60 ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(padmc.mc_crash_read padmc.mc_crash_read_control PROPERTIES FIXTURES_REQUIRED padmc_crash
  LABELS padmc TIMEOUT 60 ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(padmc.mc_crash_read_control PROPERTIES WILL_FAIL TRUE)
set_tests_properties(padmc.mc_crash_read padmc.mc_crash_read_control PROPERTIES RESOURCE_LOCK padmc_crash_dir)

# Deliberately-wrong controls: each must FAIL, proving its check is armed.
#   pad_stable_control:  expects STABLE one VBlank after open
#   pad_mapping_control: expects active-high button bytes in the DS2 frame
#   pad_replay_control:  replays a script shifted by one frame, expects the same hash
#   pad_analog_lock_control: expects the hardware power cycle (digital) after a replug
#   mc_files_control:    expects free space unchanged after writing a save
#   mc_async_control:    expects the result visible right after issue
#   mc_persist_control:  reads the card back from a different root
#   mc_write_fail_control: expects the half-written save on the host after the host refused its commit
#   mc_corrupt_control:  expects a save left with icon.err (no icon.sys) to scan as valid
#   mc_crash_read_control (above): expects the uncommitted half-write after a crash
foreach(t pad_stable pad_mapping pad_replay pad_analog_lock mc_files mc_async mc_persist mc_write_fail mc_corrupt)
  add_test(NAME padmc.${t}_control COMMAND rg-padmc-tests ${t}_control)
  set_tests_properties(padmc.${t}_control PROPERTIES WILL_FAIL TRUE TIMEOUT 120 LABELS padmc
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR};RG_IOP_QUIET=1")
  # a test and its control use the same card directory
  set_tests_properties(padmc.${t} padmc.${t}_control PROPERTIES RESOURCE_LOCK padmc_dir_${t})
endforeach()

# tools/saves/ps2card.py (PCSX2 card images, folder cards, the port's cards) on synthetic
# cards; it also leaves a card for mc_pyimport, which the C model must read.
if(RG_PYTHON)
  add_test(NAME padmc.ps2card COMMAND ${RG_PYTHON} -I -B ${CMAKE_CURRENT_SOURCE_DIR}/test_ps2card.py
    ${CMAKE_CURRENT_BINARY_DIR})
  set_tests_properties(padmc.ps2card PROPERTIES LABELS padmc TIMEOUT 300 FIXTURES_SETUP padmc_pyimport
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR}")
  add_test(NAME padmc.mc_pyimport COMMAND rg-padmc-tests mc_pyimport)
  set_tests_properties(padmc.mc_pyimport PROPERTIES LABELS padmc TIMEOUT 60 FIXTURES_REQUIRED padmc_pyimport
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR};RG_IOP_QUIET=1")
  # the exe's PCSX2 import, named slots and save metadata (src/native/saves/mc_import.c) on
  # the PCSX2 cards padmc.ps2card leaves
  add_test(NAME padmc.mc_import COMMAND rg-padmc-tests mc_import)
  set_tests_properties(padmc.mc_import PROPERTIES LABELS padmc TIMEOUT 60 FIXTURES_REQUIRED padmc_pyimport
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR};RG_IOP_QUIET=1")
  # the settings overlay's save manager (src/native/saves/mc_menu.c) on the same cards
  add_test(NAME padmc.mc_menu COMMAND rg-padmc-tests mc_menu)
  set_tests_properties(padmc.mc_menu PROPERTIES LABELS "padmc;menu" TIMEOUT 60 FIXTURES_REQUIRED padmc_pyimport
    ENVIRONMENT "RG_PADMC_TMP=${CMAKE_CURRENT_BINARY_DIR};RG_IOP_QUIET=1")
endif()
