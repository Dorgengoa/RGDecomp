# SPDX-License-Identifier: CC0-1.0
# The Vulkan backend of the native device (docs/NATIVE-VULKAN.md): nr_vulkan.cpp + the vendored
# volk loader and Vulkan Memory Allocator (third_party/), the HLSL shaders of src/gpu/shaders
# compiled to SPIR-V by DXC (-spirv) into byte-array headers.  Included by
# src/native/render/CMakeLists.txt inside its native-device block; adds sources to
# rg_native_render and defines RG_HAVE_VULKAN=1 for it.  The exe loads the Vulkan loader at run
# time (volk), so it still starts without Vulkan; D3D11 stays the default backend
# (RG_GPU_API / display.backend select).
#   -DRG_GPU_VULKAN=OFF   leave the backend out
#   -DRG_DXC=<dxc>        a SPIR-V capable dxc (tools/native/fetch_dxc.py; the Windows SDK's dxc
#                         has no SPIR-V code generation)
option(RG_GPU_VULKAN "build the Vulkan backend of the native renderer (needs a SPIR-V dxc)" ON)
if(NOT RG_GPU_VULKAN)
  return()
endif()
set(_rg_dxc_hints "${PROJECT_SOURCE_DIR}/../tools/dxc/bin/x64" "${PROJECT_SOURCE_DIR}/../tools/dxc/bin")   # bin/: the linux archive (fetch_dxc.py --linux)
if(DEFINED ENV{RG_TOOLS})   # builds from a source copy (build/<lane>-src): <source>/../tools is not the tools dir (integ3)
  list(APPEND _rg_dxc_hints "$ENV{RG_TOOLS}/dxc/bin/x64" "$ENV{RG_TOOLS}/dxc/bin")
endif()
if(DEFINED ENV{VULKAN_SDK})
  list(APPEND _rg_dxc_hints "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
endif()
if(NOT RG_DXC)
  # a dxc that can emit SPIR-V: probe every candidate (the Windows SDK's one cannot)
  find_program(_rg_dxc_first NAMES dxc dxc.exe HINTS ${_rg_dxc_hints} NO_CACHE)
  foreach(c ${_rg_dxc_hints})
    foreach(n dxc dxc.exe)
      if(NOT RG_DXC AND EXISTS "${c}/${n}" AND NOT IS_DIRECTORY "${c}/${n}")
        set(RG_DXC "${c}/${n}")
      endif()
    endforeach()
  endforeach()
  if(NOT RG_DXC AND _rg_dxc_first)
    set(RG_DXC "${_rg_dxc_first}")
  endif()
  if(RG_DXC)
    execute_process(COMMAND "${RG_DXC}" -spirv -T vs_6_0 -E VS_quad -Fo "${CMAKE_CURRENT_BINARY_DIR}/dxc_probe.spv"
                            "${PROJECT_SOURCE_DIR}/src/gpu/shaders/gs_util.hlsl"
                    RESULT_VARIABLE _rg_dxc_rc OUTPUT_QUIET ERROR_QUIET)
    if(NOT _rg_dxc_rc EQUAL 0)
      message(WARNING "src/native/render: ${RG_DXC} cannot emit SPIR-V; Vulkan backend not built "
                      "(python tools/native/fetch_dxc.py, then -DRG_DXC=...)")
      set(RG_DXC "")
    endif()
  endif()
  set(RG_DXC "${RG_DXC}" CACHE FILEPATH "SPIR-V capable dxc for the Vulkan backend's shaders")
endif()
if(NOT RG_DXC)
  message(WARNING "src/native/render: no SPIR-V capable dxc; Vulkan backend not built "
                  "(python tools/native/fetch_dxc.py)")
  return()
endif()
message(STATUS "src/native/render: Vulkan backend, dxc = ${RG_DXC}")

set(_rg_vk_src ${PROJECT_SOURCE_DIR}/src/gpu/shaders)
set(_rg_vk_gen ${CMAKE_CURRENT_BINARY_DIR}/spv)
file(MAKE_DIRECTORY ${_rg_vk_gen})
# entry  stage  source  extra-defines  [name]   (the native device's shader set of nr_d3d11.cpp)
set(_rg_vk_entries
  "VS_quad|vs|gs_util.hlsl"
  "PS_copy_depth|ps|gs_util.hlsl"
  "PS_copy_color|ps|gs_util.hlsl"   # (emufinal tex) target copies as draws (nr_vulkan.cpp copy_draw)
  # (gsm stage B) the native device's store (gs_store.hlsli); no GS local-memory image shaders (CS_xfer, CS_wb_*, ...)
  "PS_load_color|ps|gs_util.hlsl|GS_STORE=1|PS_store_load_color"
  "PS_load_depth|ps|gs_util.hlsl|GS_STORE=1|PS_store_load_depth"
  "PS_load_depth|ps|gs_util.hlsl|GS_DEPTH_RT=1 GS_STORE=1|PS_store_load_depth_rt"
  "PS_display|ps|gs_util.hlsl|GS_STORE=1|PS_store_display"
  "CS_decode|cs|gs_draw.hlsl|GS_DECODE=1 GS_STORE=1|CS_store_decode"
  "CS_clut|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1|CS_store_pal"
  "CS_store_wb_color|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1"
  "CS_store_wb_depth|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1"
  "CS_store_copy|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1"
  "CS_store_compose|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1"
  "CS_store_read|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1"
  "CS_store_scatter|cs|gs_util.hlsl|GS_MEM_RW_PASS=1 GS_STORE=1"
  "PS_resample|ps|gs_post.hlsl"
  "PS_fxaa|ps|gs_post.hlsl"
  "PS_sharpen|ps|gs_post.hlsl"
  "PS_final|ps|gs_post.hlsl"
  "VS_nr|vs|nr_draw.hlsl"
  "VS_im|vs|nr_draw.hlsl"
  "GS_nr|gs|nr_draw.hlsl"
  "PS_nr|ps|nr_draw.hlsl"
  "PS_nr|ps|nr_draw.hlsl|NR_ZROV=1|PS_nr_z"
  "PS_nr|ps|nr_draw.hlsl|NR_CROV=1|PS_nr_c"
  "PS_nr|ps|nr_draw.hlsl|NR_CROV=1 NR_ZROV=1|PS_nr_cz"
  # (gfxperf9) $RG_VK_CLR: the ordered-view back end reading the colour as an input attachment (local read)
  "PS_nr|ps|nr_draw.hlsl|NR_CROV=1 NR_CLR=1|PS_nr_cl"
  "PS_nr|ps|nr_draw.hlsl|NR_CROV=1 NR_ZROV=1 NR_CLR=1|PS_nr_czl"
  # (lane vkdirect 2026-11-14) graphics.pipeline = direct: depth through a D32 attachment (NR_ZDSV, as
  # nr_d3d11.cpp's PS_nr_zd) and the direct immediates (NR_DIRECT, PS_nr_d / PS_nr_dzd)
  "PS_nr|ps|nr_draw.hlsl|NR_ZDSV=1|PS_nr_zd"
  "PS_nr|ps|nr_draw.hlsl|NR_DIRECT=1|PS_nr_d"
  "PS_nr|ps|nr_draw.hlsl|NR_DIRECT=1 NR_ZDSV=1|PS_nr_dzd"
  # (lane imclear 2026-11-26) RG_NR_ZCULL bit 1 (immediates on the depth attachment without a depth output) and
  # RG_NR_IMLEAN (lane imovd: PS_nr with the PS_FLAGS bits NR_IMOFF compiled out; [mask][kind] as nr_d3d11.cpp)
  "PS_nr|ps|nr_draw.hlsl|NR_ZEARLY=1|PS_nr_ze"
  "PS_nr|ps|nr_draw.hlsl|NR_DIRECT=1 NR_ZEARLY=1|PS_nr_dze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D901|PS_nri_n"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D901 NR_ZDSV=1|PS_nri_nzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D901 NR_DIRECT=1|PS_nri_nd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D901 NR_DIRECT=1 NR_ZDSV=1|PS_nri_ndzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D901 NR_ZEARLY=1|PS_nri_nze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D901 NR_DIRECT=1 NR_ZEARLY=1|PS_nri_ndze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D900|PS_nri_s"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D900 NR_ZDSV=1|PS_nri_szd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D900 NR_DIRECT=1|PS_nri_sd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D900 NR_DIRECT=1 NR_ZDSV=1|PS_nri_sdzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D900 NR_ZEARLY=1|PS_nri_sze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00D900 NR_DIRECT=1 NR_ZEARLY=1|PS_nri_sdze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C009900|PS_nri_g"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C009900 NR_ZDSV=1|PS_nri_gzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C009900 NR_DIRECT=1|PS_nri_gd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C009900 NR_DIRECT=1 NR_ZDSV=1|PS_nri_gdzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C009900 NR_ZEARLY=1|PS_nri_gze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C009900 NR_DIRECT=1 NR_ZEARLY=1|PS_nri_gdze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00C100|PS_nri_t"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00C100 NR_ZDSV=1|PS_nri_tzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00C100 NR_DIRECT=1|PS_nri_td"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00C100 NR_DIRECT=1 NR_ZDSV=1|PS_nri_tdzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00C100 NR_ZEARLY=1|PS_nri_tze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1C00C100 NR_DIRECT=1 NR_ZEARLY=1|PS_nri_tdze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1800D900|PS_nri_b"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1800D900 NR_ZDSV=1|PS_nri_bzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1800D900 NR_DIRECT=1|PS_nri_bd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1800D900 NR_DIRECT=1 NR_ZDSV=1|PS_nri_bdzd"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1800D900 NR_ZEARLY=1|PS_nri_bze"
  "PS_nr|ps|nr_draw.hlsl|NR_IMOFF=0x1800D900 NR_DIRECT=1 NR_ZEARLY=1|PS_nri_bdze"
  # ray tracing (docs/RAYTRACING.md): the mesh pipeline with a world position and a ray-query shadow
  # term (SM 6.5, SPV_KHR_ray_query); used only with graphics.raytracing on a capable device
  "VS_nr|vs|nr_draw.hlsl|NR_RT=1|VS_nr_rt"
  "GS_nr|gs|nr_draw.hlsl|NR_RT=1|GS_nr_rt"
  "PS_nr|ps|nr_draw.hlsl|NR_RT=1|PS_nr_rt"
  "PS_nr|ps|nr_draw.hlsl|NR_RT=1 NR_ZROV=1|PS_nr_zrt"
  # (rtperf) the receivers with early depth tests: $RG_RT_ZPRE's shading pass (the measurement switch RG_RT_EZ was stripped, rtint)
  "PS_nr|ps|nr_draw.hlsl|NR_RT=1 NR_RTEZ=1|PS_nr_rtez"
  # (rtperf, $RG_RT_ZPRE) a receiver's depth-only pass before its shading pass (depth EQUAL, early tests: PS_nr_rtez)
  "PS_nr|ps|nr_draw.hlsl|NR_RT=1 NR_RTZP=1|PS_nr_rtzp"
  # (rtnext) the half-resolution GI pass (docs/RAYTRACING.md "RT12")
  "CS_rtgi|cs|nr_draw.hlsl|NR_RT=1|CS_rtgi"
  # (rt13c) the GI history's a-trous pass after a camera cut (docs/RAYTRACING.md "RT13b")
  "CS_rtgif|cs|nr_draw.hlsl|NR_RT=1|CS_rtgif")
set(_rg_vk_headers)
foreach(e IN LISTS _rg_vk_entries)
  string(REPLACE "|" ";" _l "${e}")
  list(GET _l 0 _entry)
  list(GET _l 1 _stage)
  list(GET _l 2 _src)
  list(LENGTH _l _n)
  set(_defs)
  if(_n GREATER 3)
    list(GET _l 3 _d)
    separate_arguments(_d UNIX_COMMAND "${_d}")
    foreach(x ${_d})
      list(APPEND _defs "-D${x}")
    endforeach()
  endif()
  set(_name ${_entry})
  if(_n GREATER 4)
    list(GET _l 4 _name)
  endif()
  # one descriptor set; binding = register + 0 (b), 16 (t), 32 (s), 48 (u) (nr_vulkan.cpp
  # "Bindings"); vertex shaders flip Y so the framebuffer matches D3D's (SV_Position y down)
  set(_extra)
  if(_stage STREQUAL "vs" OR _stage STREQUAL "gs")
    set(_extra -fvk-invert-y)
  endif()
  set(_sm 6_0)
  if(_defs MATCHES "NR_RT")
    set(_sm 6_5)   # RayQuery
  endif()
  set(_out ${_rg_vk_gen}/vk_${_name}.h)
  add_custom_command(
    OUTPUT ${_out}
    COMMAND ${RG_DXC} -nologo -spirv -fspv-target-env=vulkan1.3 -fvk-use-dx-layout
            -fvk-b-shift 0 all -fvk-t-shift 16 all -fvk-s-shift 32 all -fvk-u-shift 48 all
            -Wno-ambig-lit-shift ${_extra} -O3 -T ${_stage}_${_sm} -E ${_entry} ${_defs} -Vn g_spv_${_name} -Fh ${_out}
            ${_rg_vk_src}/${_src}
    DEPENDS ${_rg_vk_src}/${_src} ${_rg_vk_src}/gs_common.hlsli ${_rg_vk_src}/gs_store.hlsli ${_rg_vk_src}/nr_mesh.hlsli
    COMMENT "dxc -spirv ${_name}"
    VERBATIM)
  list(APPEND _rg_vk_headers ${_out})
endforeach()
add_custom_target(rg_vk_shaders DEPENDS ${_rg_vk_headers})

set(_rg_tp ${PROJECT_SOURCE_DIR}/third_party)
target_sources(rg_native_render PRIVATE nr_vulkan.cpp nr_vk_vma.cpp ${_rg_tp}/volk/volk.c)
target_include_directories(rg_native_render PRIVATE ${_rg_vk_gen} ${_rg_tp}/volk ${_rg_tp}/vulkan/include ${_rg_tp}/vma)
target_compile_definitions(rg_native_render PRIVATE RG_HAVE_VULKAN=1)
add_dependencies(rg_native_render rg_vk_shaders)
set_source_files_properties(nr_vulkan.cpp nr_vk_vma.cpp ${_rg_tp}/volk/volk.c PROPERTIES COMPILE_OPTIONS "-O2;-w")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  set_source_files_properties(nr_vulkan.cpp PROPERTIES COMPILE_OPTIONS "-O2;-Wno-unused-parameter;-Wno-missing-field-initializers")
endif()
if(UNIX)
  target_link_libraries(rg_native_render PUBLIC ${CMAKE_DL_LIBS})
endif()
