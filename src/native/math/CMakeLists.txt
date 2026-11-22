# SPDX-License-Identifier: CC0-1.0
# The game's vector / matrix math (docs/NATIVE-CPU.md section 9, PLAN.md D9; emurt fold):
#   rg_native_math   the 17 functions the game calls under Sony's libvu0 names (vecmat.c) and the
#                    scale-rotate-translate matrix rgv_srt of MatFromSRTVu0 / MatRotateVu0
#                    (mat_srt.c), plain float math with port/vmath.h's float rules.  RG_NATIVE_ONLY
#                    links it in place of rg_sce_vu0 (the oracle's libvu0 transcription on the VU0
#                    register struct, cmake/native_only.cmake).  The protocols' shared values
#                    (vmath_ctx.c) are game state compiled into image main (tools/gamesrcs.py).
#   native_math.vecmat / native_math.srt   bit-exact comparison against the oracle's transcriptions
#                    (src/sce/vu0/libvu0.c, src/sce/vu0/vu0_srt.c in rg_sce_vu0, the same RG_VU0_MODE)
add_library(rg_native_math STATIC vecmat.c mat_srt.c)
target_include_directories(rg_native_math PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(rg_native_math PRIVATE rg_flags)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rg_native_math PRIVATE -Wall -Wextra)
endif()

if(RG_VU0_MODE STREQUAL "native")
  add_library(rg_native_math_cmp OBJECT vecmat.c mat_srt.c)
  target_include_directories(rg_native_math_cmp PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(rg_native_math_cmp PRIVATE RG_MATH_TEST=1)
  target_link_libraries(rg_native_math_cmp PRIVATE rg_flags)
  add_executable(rg-native-math-tests math_tests.c $<TARGET_OBJECTS:rg_native_math_cmp>)
  target_include_directories(rg-native-math-tests PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(rg-native-math-tests PRIVATE rg_sce_vu0 rg_flags)
  add_test(NAME native_math.vecmat COMMAND rg-native-math-tests vecmat)
  add_test(NAME native_math.srt COMMAND rg-native-math-tests srt)
  add_test(NAME native_math.vecmat_control COMMAND rg-native-math-tests vecmat --wrong)
  add_test(NAME native_math.srt_control COMMAND rg-native-math-tests srt --wrong)
  set_tests_properties(native_math.vecmat native_math.srt native_math.vecmat_control native_math.srt_control
    PROPERTIES LABELS "port;vu0native;native_only;native_math" TIMEOUT 120)
  set_tests_properties(native_math.vecmat_control native_math.srt_control PROPERTIES WILL_FAIL TRUE)
endif()
