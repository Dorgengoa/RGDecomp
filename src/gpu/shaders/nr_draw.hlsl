// SPDX-License-Identifier: CC0-1.0
// Native model pipeline (docs/NATIVE-RENDER.md): the dominant VU1 model
// program's per-vertex math (src/native/render/nr_meshvs.c is the CPU twin)
// as a vertex shader over the mesh's raw quantised attributes, and a pixel
// shader with a hardware-sampled decoded texture, the GS texture function,
// fog and alpha test.  Blending, depth and culling are fixed-function state.

cbuffer NrCB : register(b0)
{
    float4 R[26];       // rows 24-25: the VU clipper's clip space (GS_nr; nr_scene.c nr_clip_cb)
};
cbuffer NrBones : register(b1)  // bound for skinned meshes only
{
    float4 B[256];      // VU1 qwords 688..943 (nr_const.h NR_BONE_ROW0, cut3d5): bone matrix rows
};
#ifdef NR_RT
// Ray-traced shadows (docs/RAYTRACING.md; Vulkan only, entries *_rt of nr_vulkan.cmake, SM 6.5):
// the receiver's world position (VS) and a shadow ray to light 0 against the scene's TLAS (PS)
cbuffer NrRT : register(b2)
{
    float4 RTW[4];      // object matrix columns (VU qw60-63): world = RTW0 x + RTW1 y + RTW2 z + RTW3
    float4 RTL;         // xyz light 0 direction (world, normalised, towards the light); w > 0: on
    float4 RTC;         // rgb: the colour multiplier of a shadowed pixel; w (rt14q) > 1.5: the characters-only ray's shadow has its own
                        // multiplier w - 2 (graphics.rt_char_shadows = drop in a faded / enclosed place: the game's shadow is gone,
                        // so the characters keep a ray-traced one there), else 1 (the characters' shadow is the map's, RTC.rgb)
    float4 RTP;         // x ray length, y origin offset, z origin offset per unit of eye distance, w debug colours
    float4 RTE;         // xyz camera position (world)
    float4 RTM;         // xy (as uint) the material table's device address (RT2b), z rays per pixel, w the light's radius (tangent)
    float4 RTS;         // x the enclosure counters' slot (-1 none), y 1: alpha-tested candidates never hit (RG_RT_ALPHA=3, a control), zw foliage fade near / far
    float4 RTX;         // x the opaque casters' instance mask, y the cut-out casters' (RT2c: map 1 / 2, characters 4 / 8), z a reflection ray's (rt5),
                        // w (as uint, rtalpha) the material table's rows: their bounds follow the rows (nr_rt_row_ok)
    float4 RTH;         // the penumbra filter (RT2f): x 1 on, y internal pixels per GS pixel, z the present's number (mod 1024), w bit 0 half rate ($RG_RT_HALF), bits 1-3 measurement ($RG_RT_FEXP)
    float4 RTQ;         // xyz the previous present's camera position, w 1: its camera is known
    float4 RTV[4];      // the previous present's world -> GS screen (homogeneous) columns
    float4 RTB[8];      // the characters' bounding spheres (xyz centre, w radius; 0 none): the characters-only ray only through one
    float4 RTA;         // ambient occlusion (RT2e): x ray length (0 off), y strength, z the history's words per pixel (1, 2 with AO)
    float4 RTR;         // (rt5) reflections: x 1 = this draw's environment / reflection map texel is the reflection's hit, 2 = water (Fresnel blend of the layer's colour), y strength, z ray length, w bit 0: one ray per 2 x 2 quad, bit 1: debug colours of the reflections only ($RG_RT_REFLDBG=1)
    float4 RTF;         // (rt6) reflections: x 1 = the hit is fogged with the game's fog (R[9], the GS fog colour) over its distance from the mirror, y the distance fade's start (fraction of RTR.z; >= 1 off), z 1 = smooth (interpolated vertex) normals, w the map draws' clip w per unit of eye distance (0: the draw's own, wn.w)
    float4 RTG;         // (rt7) x reflections' brightness floor (fraction of the painted texel's luminance; 0 off), y 1: one AO ray per 2 x 2 quad ($RG_RT_AO_QUAD), z measurement ($RG_RT_AOEXP bits: 1 no AO ray, 2 no AO history), w 1: both history words in one read ($RG_RT_HIST2)
    float4 RTI;         // (rt8) emissive lights: xy (as uint) the list's device address (32 bytes a light: xyz position, w radius;
                        // rgb colour x strength (128 = the baked full light), w reach), z count, w bit 0: debug view (the added light only), bit 1: rt7's character AO / jitter ($RG_RT_CHRPAT=0)
    float4 RTWP[4];     // (rt9) the previous present's object matrix columns of this draw (RTMV.x 1)
    float4 RTMV;        // (rt9) motion: x 1 = this receiver moves (a character part: RTWP / PB are its previous present's
                        // object rows / bones, the history is reprojected from the previous position), y 1 = PB holds
                        // the previous bones, z 1 = no previous pose (first present: no history), w the character
                        // receivers' mode bits (1 AO + soft shadow restored, 2 the 2 x 2 quad average of the noisy terms,
                        // 4 their AO rays see the characters, 8 measurement: every receiver traces RTN.z AO rays,
                        // 16 the history clamped to the quad's current samples, RTO.x margin, 32 white-noise samples)
    float4 RTN;         // (rt9) moving receivers' history: x / y the reprojected eye-distance tolerance (fraction, units),
                        // z AO rays per pixel, w the new sample's least weight
    float4 RTO;         // (rt9) x a moving receiver's history clamp margin (RTMV.w bit 4), y its shadow rays per pixel;
                        // (rtshadow) z the characters-only ray's rays per pixel (<= 1.5: one hard ray along L; fraction .5: then the
                        // 2 x 2 quad's same-surface mean), w their disc's radius (tangent) ($RG_RT_CHRSOFT)
    float4 RTJ;         // (rt9) emissive cost: xy (as uint) the draw's light mask (bit i: light i reaches its world box),
                        // z bit 0 the 2 x 2 quad shares the light loop and the shadow rays (nr_rt_emi), w 1 no mask (every light)
    float4 RTGI;        // (rtgi) one-bounce GI (nr_rt_gi): x mode (0 off, 1 on, 2 the added light alone), y strength, z ray length,
                        // w bits (1 one ray per 2 x 2 quad, 2 the sun's shadow at the hit, 4 emissive lights at the hit, 8 cut-out casters hit (candidate loop),
                        // 32 cut-out casters hit, traced as solid + one alpha test at the closest hit,
                        // 16 half rate: settled pixels trace in every other 8 x 8 tile per present; (rt14q) 512 the history's debug
                        // colours ($RG_RT_GI_HDBG), 1024 the nearest fragment keeps a pixel's history / a cell's request ($RG_RT_GI_ZW))
    float4 RTGJ;        // (rtgi) x the dark-pixel weight's K (K^2 / (K^2 + Y^2); 0 none), y the history's spatial taps' radius (internal pixels, 0 off),
                        // z the history's longest length (frames), w rays per pixel (measurement: a converged reference, $RG_RT_GI_RAYS)
    float4 RTGK;        // (rtgi2) the cut-out cards in bounce rays ($RG_RT_GI_CUT): x bits (1 split: the opaque casters' closest hit first, then the
                        // cut-out cards' candidate loop only up to it; 2 the first passing cut-out candidate ends the loop; 4 solid mode (RTGI.w 32):
                        // a texel still see-through after the last peeled layer is a hit, else a miss; 8 / 16 the ray direction's azimuth / both
                        // values from per-pixel white noise, nr_rt_gi), y solid mode's layers (a see-through texel
                        // traces on behind it), z the candidate loop's alpha-test budget (0 none; past it the closest passing hit so far stands),
                        // w split mode: the cut-out cards' reach along the ray (0 the ray's length)
    float4 RTGS;        // (rtgi2) the sky on a bounce miss / the far fade ($RG_RT_GI_SKY): rgb light units + w x the GS fog colour (open places only)
    float4 RTGC;        // (rtgi2) characters ($RG_RT_GI_CHR): x bits (1 they block bounce rays, 2 their hit gives its colour (else 0),
                        // 4 a moving receiver's bounce history clamped to its quad's current samples +- y, 8 no spatial history taps on
                        // moving receivers), y the clamp margin (light units), z bounce rays per moving-receiver pixel,
                        // w (rt13b, $RG_RT_GI_YOUNG) the young-history denoise: bit 0 a pixel whose history is under 4 presents
                        // traces its own ray in quad mode and averages its quad's same-surface rays; bits 1-3 K: such a pixel
                        // traces 1 + K / (length + 1) rays; bits 4-7 S: its history's spatial taps reach 1 + S x (1 - length / 4)
                        // times as far, 8 taps at full weight; bit 8 (256) a young pixel's bounce is the weighted mean of
                        // the young pixels of its wave on the same surface (world distance, normal), faded out by the history's
                        // length; bit 9 (512) that window is 16 presents (else 4); the own ray (bit 0) is for the first 2
                        // presents only; (rt13c) bit 10 (1024) the history's a-trous pass after a cut (CS_rtgif) and a young
                        // pixel's new sample at a quarter of its usual weight ramped back to full over the window (the filtered
                        // history leads), the window then the history's longest length (RTGJ.z); bit 12 (4096, host only) every
                        // present inside the window (cost measurement); bit 11 (2048) the
                        // cut's own present shows no bounce where a pixel has no history yet (its sample still goes to the
                        // history); (rt14q) bit 13 (8192) steady play too: the a-trous pass every present, a disoccluded
                        // pixel's new sample ramped as above (no extra rays); bits 16-21 presents since the last camera cut
                        // (host) (0: rtgi2 / rtnext unchanged)
};
cbuffer NrRTPrev : register(b3)   // (rt9) the previous present's bones of a skinned character receiver (RTMV.y)
{
    float4 PB[256];
};
RaytracingAccelerationStructure g_tlas : register(t8);
RaytracingAccelerationStructure g_tlasc : register(t9);   // the characters' own (RT2c, the filter's characters-only ray)
// the enclosure counters (nr_vulkan.cpp rt_stat): per game frame slot RTS.x, sun-facing pixels and
// shadowed ones
RWByteAddressBuffer g_rtstat : register(u6);
// the penumbra filter's history (RT2f, nr_rt_filter): one word per pixel, mean | length << 10 |
// the eye distance (half float) << 16; written for this present (u7), read from the previous one (u8)
RWTexture2D<uint> g_rth : register(u7);
RWTexture2D<uint> g_rthp : register(u8);
// (rtnext) half-resolution GI (RTGI.w bit 6, nr_rt_gi / CS_rtgi): per 2 x 2 pixel cell the receivers' request (4 words: the
// world position, the eye distance (half) << 16 | the normal octahedral 8:8; 0 none) and the deferred pass's sample of it (3 words: RGB 11:11:10, the eye
// distance (half) << 16 | 1 << 8 | the sky's share x 255, the request present (10 bits) | the normal octahedral 11:11 << 10)
RWTexture2D<uint> g_gireq : register(u9);
RWTexture2D<uint> g_gismp : register(u10);
#endif

Texture2D<float4> g_tex : register(t0);
SamplerState g_smp : register(s0);
#ifdef NR_ZROV
// depth targets in rasterizer-ordered views (docs/PERF-3D.md fix 1): the
// emulated path keeps its fast depth-in-ROV mode, so native draws test and
// write Z there too (u2: after SV_Target0 and the dual-source SV_Target1)
#ifdef NR_CROV_PLAIN
// a colour-view draw whose primitives cover disjoint pixels (nr_d3d11.cpp im_disjoint): no
// pixel is written twice inside the draw, so the views need no ordering (D3D11 orders draws)
RWTexture2D<float> g_zrov : register(u2);
#else
RasterizerOrderedTexture2D<float> g_zrov : register(u2);
#endif
#define PS_ZCTL asuint(R[23].w)   // bits 0-1 GpuZFunc, bit 4 Z write
#endif
#ifdef NR_ZDSV
// depth in a D32_FLOAT depth-stencil view, fixed-function test and write, with the value
// NR_ZROV tests and writes as the shader's depth output (docs/NATIVE-RENDER.md "Throughput
// (2026-10-30)"): no ordered view, so no barrier between draws and early depth rejection
// (the output never exceeds the interpolated depth: SV_DepthLessEqual)
#define PS_ZCTL asuint(R[23].w)
#endif
#ifdef NR_ZEARLY
// (lane zcull, $RG_NR_ZCULL) the depth twin's draws WITHOUT a depth output: the rasterizer's own depth is
// tested and written, so the GPU can reject hidden pixels before shading them (a shader depth output, even
// SV_DepthLessEqual, measured no early rejection: docs/PERF-3D.md "Culling / overdraw census").  The mesh
// bias (NR_ZDSV's pos.z - 2 / 2^32) comes from the rasterizer's DepthBias (nr_d3d11.cpp rs_ze)
#define PS_ZCTL asuint(R[23].w)
#endif

#ifdef NR_DIRECT
// graphics.pipeline = direct (lane direct 2026-11-13, docs/NATIVE-RENDER.md "Direct pipeline"): immediate
// primitives through the conventional pipeline only.  The GS blend ((A - B) * C >> 7) + D becomes
// S (op) Cd * k: the source term S = Cs * (csa + csb * F), F = C / 128 (As or FIX; up to 255 / 128),
// computed here; k a fixed-function factor of the output merger (0, 1, F or 1 - F through SV_Target1,
// or the stored alpha).  Alpha test by discard (AFAIL modes: a second draw of the failing pixels).
// Not reproduced: dithering, COLCLAMP wrap, the destination alpha test, bit-level FBMSK.
// Row 1.x (immediate draws only):
#define DR_SM(f) (((f) >> 4) & 7u)   // S: 0 Cs, 1 Cs * F, 2 Cs * (1 - F), 3 Cs * (1 + F), 4 zero, 5 Cs * 2, 6 F (grey)
#define DR_FAILPASS 0x100u           // this draw covers the pixels failing the alpha test
#define DR_PABE 0x200u               // PABE: As < 0x80 = no blend (S = Cs, factor output = bit 10)
#define DR_PABE1 0x400u
#define DR_F16 0x800u                // a 16-bit frame: the stored alpha is its bit (0x80 / 0)
#define DR_SCAN 0x1000u              // SCANMSK on: bit 13 = the prohibited line parity (row 2.z: the scale)
#define DR_SCANODD 0x2000u
#define DR_LO 0x4000u                // only the pixels with F <= 1 (the others: the second draw)
#define DR_HI 0x8000u                // the factor output is F - 1 (F > 1: S - Cd * (F - 1))
#define DR_HIONLY 0x10000u           // only the pixels with F > 1
#define DR_HIADD 0x20000u            // (with DR_HIONLY) S = max(Cs * F - 255, 0): the third draw adds back what the
                                     // output merger's source clamp (S <= 1) cut from the DR_HI draw
#endif

#ifdef NR_CROV
// Immediate primitives the fixed-function output merger cannot draw as the GS does (CT16
// frames, destination alpha test, blend factor Ad, partial FBMSK, AFAIL modes, COLCLAMP off,
// PABE, SCANMSK, dithering): the colour target in a rasterizer-ordered view (u1, as the
// emulated path's PS_main_rov, at u3: GS bytes, R | G << 8 | B << 16 | A << 24) and the GS pixel
// back end in the shader (docs/NATIVE-RENDER.md "Ordered immediate draws", checkpoint 9).
// Row 1 (immediate draws only: rows 0-10 are mesh constants):
//   x flags: CR_*; bits 8-9 AFAIL      y FBMSK      z ALPHA A|B<<2|C<<4|D<<6, FIX << 8, FPSM << 16
// Row 2: xy DIMX (rows 0-1, rows 2-3), z the internal scale
#if defined(NR_CLR)
// (gfxperf9, docs/NATIVE-RENDER.md "GPU throughput 8") Vulkan $RG_VK_CLR: the colour target stays
// the rendering instance's attachment and is read here as an input attachment
// (VK_KHR_dynamic_rendering_local_read: earlier draws' output after a by-region barrier); the result
// leaves through SV_Target0 with blending off.  The draw's primitives cover disjoint pixels
// (nr_vulkan.cpp clr_*), so no ordering inside the draw is needed for the colour.
[[vk::input_attachment_index(0)]] [[vk::binding(30, 0)]] SubpassInput<float4> g_cin;
#elif defined(NR_CROV_PLAIN)
RWTexture2D<uint> g_crov : register(u3);
#else
RasterizerOrderedTexture2D<uint> g_crov : register(u3);
#endif   // (u0-u1: the outputs, u2: zrov)
#define CR_DATE 1u
#define CR_DATM 2u
#define CR_PABE 4u
#define CR_COLCLAMP 8u
#define CR_DTHE 16u
#define CR_SCAN 32u     // SCANMSK on: bit 6 = the prohibited line parity
#define CR_SCANODD 64u
#define CR_ABE 0x800u
bool nr_is16(uint psm) { return psm == 0x02u || psm == 0x0Au || psm == 0x32u || psm == 0x3Au; }
uint4 nr_from_stored(uint psm, uint raw)
{
    if (nr_is16(psm))
        return uint4((raw & 31u) << 3, ((raw >> 5) & 31u) << 3, ((raw >> 10) & 31u) << 3, (raw & 0x8000u) ? 0x80u : 0u);
    uint4 c = uint4(raw & 255u, (raw >> 8) & 255u, (raw >> 16) & 255u, raw >> 24);
    if (psm == 0x01u || psm == 0x31u) c.a = 0u;
    return c;
}
uint nr_to_stored(uint psm, uint4 c)
{
    if (nr_is16(psm))
        return ((c.r >> 3) & 31u) | (((c.g >> 3) & 31u) << 5) | (((c.b >> 3) & 31u) << 10) | ((c.a >> 7) << 15);
    uint v = c.r | (c.g << 8) | (c.b << 16) | (c.a << 24);
    if (psm == 0x01u || psm == 0x31u) v &= 0xFFFFFFu;
    return v;
}
#endif

// R[22].x (as uint): the program variant (nr_vu1.h NRV_*)
#define NRV_SKIN 1u
#define NRV_UVSCROLL 2u
#define NRV_VCOL 4u
#define NRV_ZSCALE 8u
#define NRV_ENVMAP 64u
#define NRV_LIGHT 128u
#define NRV_REFRACT 1024u
#define NRV_IM 2048u
#define NRV_PROJ 16384u     // (cut3d3) projected texture (head 0x440970): UV = (R[12..15] x p).xy / .z, Z scale as NRV_ZSCALE
#define NRV_UVWIDE 8192u    // (cut3d3) the mesh's UVs are stored minus 32768 (nr_mesh.h uvwide)
#define NRV_REFLECT 4096u   // kind 0x43F100 (nr_meshvs.c reflect_uv)        // immediate primitives (VS_im; docs/NATIVE-RENDER.md "Immediate packets")
#define VARIANT asuint(R[22].x)

// R[23] (as uint), filled by gpu_core: PS state
#define PS_FLAGS asuint(R[23].x)
#define PF_TME 1u
#define PF_FGE 2u
#define PF_ATE 4u
#define PF_FBA 8u
#define PF_TCC 16u
#define PF_BLEND 32u
#define PF_FIXF 64u     // blend factor from FIX, not As
#define PF_ADEST 128u   // blend factor from Ad (approximation: Ad / 128 not available)
#define PF_FAULT 0x100u // TEST CONTROL ONLY: red channel dropped
#define PF_CT24 0x200u  // texture = a CT24 target read directly: alpha = TEXA.TA0 (bits 16-23), AEM bit 24
#define PF_SNAP 0x400u  // upscaled sprite: texture coordinates at the native pixel centre (scale R[22].y)
#define PF_NATTAP 0x800u // bilinear from an upscaled target: taps a native texel apart (native size R[13].xy)
#define PF_SUBPH 0x1000u // point from an upscaled target: the native texel, at the destination's sub-sample phase
#define PF_CT16 0x2000u  // texture = a 16-bit target read directly: alpha bit -> TEXA TA1 (R[13].z) / TA0 (bits 16-23), AEM bit 24
#define PF_GSLIN 0x4000u // immediate primitives: bilinear with the GS's 4-bit weights and truncation (R[13].w bit 0/1: clamp U/V)
#define PF_SHARPX 0x8000u // squeezed point-sampled 2D (gpu_set_im_xfree): sharp-bilinear in X, nearest in Y
#define PF_SHARPY 0x10000u // with PF_SHARPX: scaled in Y too (accessibility.ui_scale): sharp-bilinear in Y as well
#define PF_NOUV16 0x2000000u // CONTROL ONLY ($RG_NR_UV16=0): PF_SNAP without gs_uv16
#define PF_SHUF16 0x8000000u // (p6left) a shadow twin read after its CT16 channel shuffle: alpha = bits 2-7 of green
                             // + bits 0-1 of alpha (nr_dev.cpp hires_draw, graphics.shadow_res)
#define PF_BOX 0x4000000u   // a live target minified (screen-effect "enhanced", nr_sfx.c): box filter over the
                            // pixel's whole footprint in internal-resolution texels (no snap, no native taps)
#define PF_FOCLP 0x10000000u // (ptbugs3) with PF_BOX: the focus blur's pre-filter (nr_dev.cpp focus_prefilter): the
                             // snapshot of the frame at this pixel; where its alpha > 0, a box of R[22].z pixels
#define PS_ATEST asuint(R[23].y)   // bits 0-2 ATST, 8-15 AREF, 16-17 TFX, 24-31 FIX
#define PS_FOGCOL asuint(R[23].z)

struct VSOut {
#if defined(NR_ZDSV) && !defined(NR_ZDSV_PLAIN)
    // a conservative depth output needs the position centroid-interpolated (one sample per
    // pixel: the pixel centre, the same values)
    noperspective centroid float4 pos : SV_Position;
#else
    float4 pos : SV_Position;
#endif
    noperspective float4 col : COLOR;     // GS Gouraud: linear in screen space
    float2 uv : TEXCOORD0;                // u, v: perspective-correct = S/Q, T/Q
    noperspective float fog : FOG;
    noperspective float2 uvs : TEXCOORD1; // refraction: STQ (u, v, 1), linear in screen space
    noperspective float3 stq : TEXCOORD2; // immediate: S, T, Q linear in screen space (GS), divided per pixel
    // a triangle with a vertex behind the eye (w <= 0) is clipped by the rasterizer; a
    // noperspective attribute at its clip point is undefined (screen-space ratio towards a
    // vertex with no screen position): such triangles take colour and fog perspective-correct
    // instead (the VU clipper's new vertices get the clip-space interpolation too).  nearf > 0:
    // this pixel's triangle has such a vertex (docs/NATIVE-RENDER.md "Near-plane depth")
    float4 colp : COLOR1;
    float fogp : FOG1;
    float nearf : TEXCOORD3;
    // the VU clipper's near plane (GS Z = R[10].w, nr_scene.c nr_near_z): Znear * w - clip.z,
    // perspective-interpolated (linear in object space); < 0 = nearer than the PS2's near plane,
    // which the clipper cuts away (the hardware's own clip is at Z = 2^32, w ~ 1/256):
    // discarded (docs/NATIVE-RENDER.md "Near-plane clip (2026-10-31)")
    float nearl : TEXCOORD4;
    // the homogeneous GS screen position before the divide (R[0..3] x p; GS_nr clips it)
    noperspective float4 hs : TEXCOORD5;
#ifdef NR_RT
    float3 wp : TEXCOORD6;                // world position (perspective-correct: linear in object space)
    float4 wn : TEXCOORD7;                // (rt6) xyz the vertex normal (world, unnormalised), w the clip w per unit of eye distance (the hit's fog)
    float3 wq : TEXCOORD8;                // (rt9) the same surface point's world position in the previous present (= wp: static)
#endif
};

#include "nr_mesh.hlsli"   // the mesh stage (VS_nr, GS_nr; tools/native/shader_split.py)

struct PSOut {
#ifdef __spirv__
    // Vulkan (docs/NATIVE-VULKAN.md): dual-source blending reads output location 0, index 1
    [[vk::location(0)]] float4 c0 : SV_Target0;
    [[vk::location(0), vk::index(1)]] float4 c1 : SV_Target1;
#else
    float4 c0 : SV_Target0;
    float4 c1 : SV_Target1;                   // dual-source blend factor (GS alpha / 128)
#endif
#if defined(NR_ZDSV) && defined(NR_ZDSV_PLAIN)
    float zo : SV_Depth;
#elif defined(NR_ZDSV)
    float zo : SV_DepthLessEqual;
#endif
};

// Immediate primitives (gpu_core.cpp gpu_nr_im_submit): vertices in GS primitive
// coordinates (pixels), XYOFFSET and the target mapping in R[11] as for meshes,
// Z as the GS holds it, colour 0..255, texture coordinates normalised.
struct VSImIn {
    float2 xy : POSITION;
    uint z : BLENDINDICES;
    uint4 col : COLOR;
    float3 stq : TEXCOORD0;
    uint fog : TEXCOORD1;
};

VSOut VS_im(VSImIn v)
{
    VSOut o;
    o.pos.x = (v.xy.x - R[11].x) * R[11].z - 1.0;
    o.pos.y = 1.0 - (v.xy.y - R[11].y) * R[11].w;
    o.pos.z = (float)v.z * (1.0 / 4294967296.0);
    o.pos.w = 1.0;
    o.col = (float4)v.col;
    o.uv = 0;
    o.uvs = 0;
    o.stq = v.stq;
    o.fog = (float)v.fog;
    o.colp = o.col;
    o.fogp = o.fog;
    o.nearf = 0.0;
    o.nearl = 1.0;
    o.hs = float4(0.0, 0.0, 0.0, 1.0);
    return o;
}

// PF_SNAP's coordinates in texels (u - 1/2) as the GS's 4-bit sub-texel position: the GS holds
// them in fixed point, so a 1:1 or exactly scaled mapping lands on a 1/16 boundary, while the
// snap's extrapolation (ddx * a non-dyadic offset at x3, x5, x6, ...) can fall a few ulps below
// it: floor -> the neighbouring texel at 15/16 (the CT16 channel shuffle of the shadow-map
// blur then mixes two halves' bit fields: alpha bands every 8 texels, shadow bands 2026-10-26).
// Within 1/4096 texel below a boundary counts as on it (the extrapolation error is a few ulps;
// wider, 1/512, also moved bilinear sprites of x2 / x4 by up to 8 levels).
float2 gs_uv16(float2 p)
{
    return floor(p * 16.0 + 1.0 / 256.0) / 16.0;
}

// a texel of a target read directly (0..255): the texture format's alpha (TEXA) per texel,
// before any filtering, as the GS expands each texel it fetches
float4 nr_expand(float4 t, uint fl)
{
    if (fl & PF_CT24) t.a = ((fl >> 24) & 1u) != 0u && all(t.rgb == 0.0) ? 0.0 : (float)((fl >> 16) & 255u);
    if (fl & PF_CT16) t.a = t.a >= 64.0 ? R[13].z : (((fl >> 24) & 1u) != 0u && all(t.rgb == 0.0) ? 0.0 : (float)((fl >> 16) & 255u));
    return t;
}

#ifdef NR_RT
// RT2b (docs/RAYTRACING.md "Alpha-tested casters"): an alpha-tested caster instance (FORCE_NO_OPAQUE)
// reaches the candidate loop; its material row (64 bytes at RTM.xy + 64 x instance custom index,
// nr_vulkan.cpp rt_frame) names the mesh's vertex / index buffers and a copy of its texture's texels:
// the GS rule (texture function alpha, then ATST against AREF) at the hit point decides
//   u0-1 vertex buffer, u2-3 index buffer, u4-5 texels (RGBA8; 0 = opaque), u6 width | height << 16,
//   u7 ATST | AREF << 8 | TFX << 16 | VCOL << 19 | clamp U << 20 | clamp V << 21 | bilinear << 23,
//   u8-11 UV scale xy, scroll zw (float), u12 material alpha, u13 its clamp (float), u14 mesh id
uint64_t nr_rt_a64(uint lo, uint hi) { return ((uint64_t)hi << 32) | (uint64_t)lo; }
// (rtalpha, docs/RAYTRACING.md "RT11") the always-on lookup guard: a hit's instance custom index must name a
// row of this table (RTX.w rows) and its primitive index a triangle of the row's mesh, the triangle's
// indices vertices of it (the bounds: 16 bytes a row after the rows, nr_vulkan.cpp rt_mat: triangles,
// vertices, texels).  A lookup that fails reads nothing (the candidate does not pass / the hit has no
// colour) and is counted after the enclosure slots of g_rtstat (kind 0 row, 1 triangle, 2 vertex;
// the last bad lookup's row, triangle, its bound), the exit line `rg rt bounds:`
#define NR_RT_BAD_AT 512u
void nr_rt_bad(uint kind, uint inst, uint prim, uint lim)
{
    if (RTS.x >= 0.0) {
        uint o;
        g_rtstat.InterlockedAdd(NR_RT_BAD_AT + kind * 4u, 1u, o);
        g_rtstat.InterlockedExchange(NR_RT_BAD_AT + 12u, inst, o);
        g_rtstat.InterlockedExchange(NR_RT_BAD_AT + 16u, prim, o);
        g_rtstat.InterlockedExchange(NR_RT_BAD_AT + 20u, lim, o);
        g_rtstat.InterlockedExchange(NR_RT_BAD_AT + 24u, asuint(RTX.w), o);
    }
}
bool nr_rt_row_ok(uint inst)
{
    if ((asuint(RTX.w) & 0x40000000u) != 0u && RTS.x >= 0.0) {   // (bit 30: every lookup counted, $RG_RT_GUARD=3, a measurement)
        uint o;
        g_rtstat.InterlockedAdd(NR_RT_BAD_AT + 28u, 1u, o);
    }
    if ((inst < (asuint(RTX.w) & 0x3FFFFFFFu)) || (asuint(RTX.w) & 0x80000000u) != 0u) return true;   // (bit 31: unchecked, $RG_RT_GUARD=0, a control)
    nr_rt_bad(0u, inst, 0u, asuint(RTX.w));
    return false;
}
// the row's triangle prim: false (counted) unless it and its vertices are the mesh's; ix its indices
bool nr_rt_tri(uint inst, uint prim, uint64_t ib, out uint3 ix)
{
    ix = uint3(0u, 0u, 0u);
    if (!nr_rt_row_ok(inst)) return false;
    if ((asuint(RTX.w) & 0x80000000u) != 0u) {
        const uint64_t iq = ib + (uint64_t)prim * 12u;
        ix = uint3(vk::RawBufferLoad<uint>(iq, 4), vk::RawBufferLoad<uint>(iq + 4u, 4), vk::RawBufferLoad<uint>(iq + 8u, 4));
        return true;
    }
    const uint2 bd = vk::RawBufferLoad<uint2>(nr_rt_a64(asuint(RTM.x), asuint(RTM.y)) + (uint64_t)(asuint(RTX.w) & 0x3FFFFFFFu) * 64u + (uint64_t)inst * 16u, 8);
    if (prim >= bd.x) { nr_rt_bad(1u, inst, prim, bd.x); return false; }
    const uint64_t ip = ib + (uint64_t)prim * 12u;
    ix = uint3(vk::RawBufferLoad<uint>(ip, 4), vk::RawBufferLoad<uint>(ip + 4u, 4), vk::RawBufferLoad<uint>(ip + 8u, 4));
    if (any(ix >= bd.y)) { nr_rt_bad(2u, inst, max(ix.x, max(ix.y, ix.z)), bd.y); ix = uint3(0u, 0u, 0u); return false; }
    return true;
}
float nr_rt_texa(uint64_t tex, int2 q, int W, int H, uint fl)
{
    q.x = (fl & 0x100000u) ? clamp(q.x, 0, W - 1) : ((q.x % W) + W) % W;
    q.y = (fl & 0x200000u) ? clamp(q.y, 0, H - 1) : ((q.y % H) + H) % H;
    return (float)(vk::RawBufferLoad<uint>(tex + (uint64_t)(q.y * W + q.x) * 4u, 4) >> 24);
}
// (rtnext) _x: the row already checked (nr_rt_row_ok); the triangle's indices checked once and handed back (ixk: ix
// holds them), so the GI hit's colour and normal reuse them instead of checking the bounds again
bool nr_rt_alpha_pass_x(uint inst, uint prim, float2 bc, out uint flo, inout uint3 ix, inout bool ixk)
{
    flo = 0u;
    uint64_t m = nr_rt_a64(asuint(RTM.x), asuint(RTM.y)) + (uint64_t)inst * 64u;
    uint4 m0 = vk::RawBufferLoad<uint4>(m, 16), m1 = vk::RawBufferLoad<uint4>(m + 16u, 16);
    uint4 m2 = vk::RawBufferLoad<uint4>(m + 32u, 16), m3 = vk::RawBufferLoad<uint4>(m + 48u, 16);
    uint64_t tex = nr_rt_a64(m1.x, m1.y);
    flo = m1.w;
    if (tex == 0u) return true;
    uint64_t vb = nr_rt_a64(m0.x, m0.y), ib = nr_rt_a64(m0.z, m0.w);
    uint fl = m1.w;
    int W = (int)(m1.z & 0xFFFFu), H = (int)(m1.z >> 16);
    if (!ixk) {
        if (!nr_rt_tri(inst, prim, ib, ix)) return false;
        ixk = true;
    }
    float3 w = float3(1.0 - bc.x - bc.y, bc.x, bc.y);
    uint u0 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.x * 28u + 12u, 4);
    uint u1 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.y * 28u + 12u, 4);
    uint u2 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.z * 28u + 12u, 4);
    float2 t0 = float2((float)((int)(u0 << 16) >> 16), (float)((int)u0 >> 16));
    float2 t1 = float2((float)((int)(u1 << 16) >> 16), (float)((int)u1 >> 16));
    float2 t2 = float2((float)((int)(u2 << 16) >> 16), (float)((int)u2 >> 16));
    float2 uv = (t0 * w.x + t1 * w.y + t2 * w.z) * (1.0 / 32768.0) * asfloat(m2.xy) + asfloat(m2.zw);
    // the vertex alpha (VS_nr: material alpha x vertex alpha / 128, min R[8].a, ftoi0)
    float va = asfloat(m3.x);
    if (fl & 0x80000u) {
        float a0 = (float)(vk::RawBufferLoad<uint>(vb + (uint64_t)ix.x * 28u + 16u, 4) >> 24);
        float a1 = (float)(vk::RawBufferLoad<uint>(vb + (uint64_t)ix.y * 28u + 16u, 4) >> 24);
        float a2 = (float)(vk::RawBufferLoad<uint>(vb + (uint64_t)ix.z * 28u + 16u, 4) >> 24);
        va *= (a0 * w.x + a1 * w.y + a2 * w.z) / 128.0;
    }
    va = floor(min(va, asfloat(m3.y)));
    // the texel alpha (bilinear as the raster sampler, or nearest)
    float2 p = uv * float2((float)W, (float)H);
    float ta;
    if ((fl & 0x800000u) && RTS.y == 2.0) {   // (bilinear: $RG_RT_ALPHA=2; nearest by default, a quarter of the loads)
        p -= 0.5;
        float2 p0 = floor(p), f = p - p0;
        int2 a = (int2)p0;
        float x0 = lerp(nr_rt_texa(tex, a, W, H, fl), nr_rt_texa(tex, a + int2(1, 0), W, H, fl), f.x);
        float x1 = lerp(nr_rt_texa(tex, a + int2(0, 1), W, H, fl), nr_rt_texa(tex, a + int2(1, 1), W, H, fl), f.x);
        ta = floor(lerp(x0, x1, f.y) + 0.5);
    } else {
        ta = nr_rt_texa(tex, (int2)floor(p), W, H, fl);
    }
    uint tfx = (fl >> 16) & 3u;
    float A = tfx == 0u ? min(floor(va * ta / 128.0), 255.0) : (tfx == 2u ? min(ta + va, 255.0) : ta);
    uint atst = fl & 7u;
    float aref = (float)((fl >> 8) & 255u);
    return atst == 2u ? A < aref : atst == 3u ? A <= aref : atst == 4u ? A == aref : atst == 5u ? A >= aref
         : atst == 6u ? A > aref : atst == 7u ? A != aref : atst == 1u;
}
bool nr_rt_alpha_pass(uint inst, uint prim, float2 bc, out uint flo)
{
    flo = 0u;
    if (!nr_rt_row_ok(inst)) return false;
    uint3 ix = uint3(0u, 0u, 0u);
    bool ixk = false;
    return nr_rt_alpha_pass_x(inst, prim, bc, flo, ix, ixk);
}
// one shadow ray: true = blocked; wgt = how much (1, or a foliage hit's fade).  Two traces: the
// opaque casters (instance mask 1) over the whole length, ending at the first hit; then, only when
// that found nothing, the cut-out cards (mask 2) up to RTS.w (foliage, RTS.zw: a card's hit counts
// fully up to RTS.z along the ray and fades out at RTS.w -- the canopy far above the ground is painted
// into the art's own light, the leaves near a surface give its contact shadow), the closest card
// whose texel passes the alpha test (each committed hit shortens the search)
static bool RTP_dyn = false;   // (a characters-only ray: they stand on the ground, so 400 units reach any of them)
bool nr_rt_ray(float3 o, float3 d, uint mo, uint mc, out uint hitm, out float wgt)
{
    RayDesc r;
    r.Origin = o;
    r.Direction = d;
    r.TMin = 0.0;
    r.TMax = RTP_dyn ? min(RTP.x, 400.0) : RTP.x;
    hitm = 0u;
    wgt = 0.0;
    uint64_t mt = nr_rt_a64(asuint(RTM.x), asuint(RTM.y));
    {
        RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> q;
        if (RTP_dyn) q.TraceRayInline(g_tlasc, RAY_FLAG_NONE, mo, r);
        else q.TraceRayInline(g_tlas, RAY_FLAG_NONE, mo, r);
        q.Proceed();
        if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
            wgt = 1.0;
            hitm = vk::RawBufferLoad<uint>(mt + (uint64_t)q.CommittedInstanceID() * 64u + 56u, 4);   // (the mesh id: $RG_RT_DBGID)
            return true;
        }
    }
    if (RTS.y == 1.0 || mc == 0u) return false;
    bool fade = RTS.w > RTS.z;
    if (fade) r.TMax = min(r.TMax, RTS.w);
    RayQuery<RAY_FLAG_NONE> q;
    if (RTP_dyn) q.TraceRayInline(g_tlasc, RAY_FLAG_NONE, mc, r);
    else q.TraceRayInline(g_tlas, RAY_FLAG_NONE, mc, r);
    while (q.Proceed()) {
        uint mfl;
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE &&
            nr_rt_alpha_pass(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics(), mfl)) {
            q.CommitNonOpaqueTriangleHit();
            if (!fade || q.CandidateTriangleRayT() <= RTS.z) break;   // (fully blocked: no closer hit can matter)
        }
    }
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return false;
    wgt = fade ? 1.0 - saturate((q.CommittedRayT() - RTS.z) / (RTS.w - RTS.z)) : 1.0;
    hitm = vk::RawBufferLoad<uint>(mt + (uint64_t)q.CommittedInstanceID() * 64u + 56u, 4);
    return wgt > 0.0;
}
// (rt5) reflections (docs/RAYTRACING.md "RT5", the RT3 spike): the colour of a reflection ray's hit,
// from its instance's material row (nr_vulkan.cpp rt_mat with reflections on: m[7] bit 25 = a row,
// bit 26 = textured, m[15] = the material colour RGBA8): material colour x vertex colour / 128
// (VS_nr's 0x43AEC0), then the texture function with the texel (nearest).  The hit's own light is
// the art's (baked into the vertex colours / texture); (rt6) the game's fog on the hit: nr_rt_refl_look
float4 nr_rt_texel(uint64_t tex, int2 q, int W, int H, uint fl)
{
    q.x = (fl & 0x100000u) ? clamp(q.x, 0, W - 1) : ((q.x % W) + W) % W;
    q.y = (fl & 0x200000u) ? clamp(q.y, 0, H - 1) : ((q.y % H) + H) % H;
    uint t = vk::RawBufferLoad<uint>(tex + (uint64_t)(q.y * W + q.x) * 4u, 4);
    return float4((float)(t & 255u), (float)((t >> 8) & 255u), (float)((t >> 16) & 255u), (float)(t >> 24));
}
// (rtnext) _x: the row already checked; ix / ixk as nr_rt_alpha_pass_x (the triangle checked at most once per hit), vb the
// row's vertex buffer (the GI hit's normal reads its positions)
float3 nr_rt_hitcol_x(uint inst, uint prim, float2 bc, out bool ok, inout uint3 ix, inout bool ixk, out uint64_t vb)
{
    ok = false;
    vb = 0u;
    uint64_t m = nr_rt_a64(asuint(RTM.x), asuint(RTM.y)) + (uint64_t)inst * 64u;
    uint4 m0 = vk::RawBufferLoad<uint4>(m, 16), m1 = vk::RawBufferLoad<uint4>(m + 16u, 16);
    uint4 m2 = vk::RawBufferLoad<uint4>(m + 32u, 16), m3 = vk::RawBufferLoad<uint4>(m + 48u, 16);
    uint fl = m1.w;
    ok = (fl & 0x2000000u) != 0u;
    if (!ok) return float3(0.0, 0.0, 0.0);
    vb = nr_rt_a64(m0.x, m0.y);
    const uint64_t ib = nr_rt_a64(m0.z, m0.w), tex = nr_rt_a64(m1.x, m1.y);
    if (!ixk) {
        if (!nr_rt_tri(inst, prim, ib, ix)) { ok = false; return float3(0.0, 0.0, 0.0); }
        ixk = true;
    }
    float3 w = float3(1.0 - bc.x - bc.y, bc.x, bc.y);
    float4 c = float4((float)(m3.w & 255u), (float)((m3.w >> 8) & 255u), (float)((m3.w >> 16) & 255u), (float)(m3.w >> 24));
    if (fl & 0x80000u) {
        uint c0 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.x * 28u + 16u, 4);
        uint c1 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.y * 28u + 16u, 4);
        uint c2 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.z * 28u + 16u, 4);
        float4 v0 = float4((float)(c0 & 255u), (float)((c0 >> 8) & 255u), (float)((c0 >> 16) & 255u), (float)(c0 >> 24));
        float4 v1 = float4((float)(c1 & 255u), (float)((c1 >> 8) & 255u), (float)((c1 >> 16) & 255u), (float)(c1 >> 24));
        float4 v2 = float4((float)(c2 & 255u), (float)((c2 >> 8) & 255u), (float)((c2 >> 16) & 255u), (float)(c2 >> 24));
        c = floor(c * (v0 * w.x + v1 * w.y + v2 * w.z) / 128.0);
    }
    if ((fl & 0x4000000u) && tex != 0u) {
        int W = (int)(m1.z & 0xFFFFu), H = (int)(m1.z >> 16);
        uint u0 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.x * 28u + 12u, 4);
        uint u1 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.y * 28u + 12u, 4);
        uint u2 = vk::RawBufferLoad<uint>(vb + (uint64_t)ix.z * 28u + 12u, 4);
        float2 t0 = float2((float)((int)(u0 << 16) >> 16), (float)((int)u0 >> 16));
        float2 t1 = float2((float)((int)(u1 << 16) >> 16), (float)((int)u1 >> 16));
        float2 t2 = float2((float)((int)(u2 << 16) >> 16), (float)((int)u2 >> 16));
        float2 uv = (t0 * w.x + t1 * w.y + t2 * w.z) * (1.0 / 32768.0) * asfloat(m2.xy) + asfloat(m2.zw);
        float4 t = nr_rt_texel(tex, (int2)floor(uv * float2((float)W, (float)H)), W, H, fl);
        uint tfx = (fl >> 16) & 3u;
        c.rgb = tfx == 1u ? t.rgb : min(floor(c.rgb * t.rgb / 128.0) + (tfx >= 2u ? c.a : 0.0), 255.0);
    }
    return min(c.rgb, 255.0);
}
float3 nr_rt_hitcol(uint inst, uint prim, float2 bc, out bool ok)
{
    ok = false;
    if (!nr_rt_row_ok(inst)) return float3(0.0, 0.0, 0.0);
    uint3 ix = uint3(0u, 0u, 0u);
    bool ixk = false;
    uint64_t vb;
    return nr_rt_hitcol_x(inst, prim, bc, ok, ix, ixk, vb);
}
// a reflection ray from the pixel (mirror: the geometric normal turned to the camera, or (rt6, RTF.z)
// the interpolated vertex normal `sn` (curved metal reflects smoothly, not in flat facets), turned
// the same way and kept facing the camera, the ray kept above the surface; no roughness, so one
// ray has no noise and needs no filter), the closest hit of the map's casters (cut-out cards
// through the candidate loop) and the characters; on a hit the art's map texel `tex` moves to the
// hit's colour by RTR.y, on a miss it stays (the environment map is the sky / far surroundings).
// RTR.w: one ray per 2 x 2 quad (the tracer rotates per present), the others take its hit unless
// their position or direction differs (an edge).  Returns the hit's colour and (rt6) its distance
// in w (0: a miss)
float4 nr_rt_refl_hit(float3 wp, float3 gn, float3 sn, float2 px, out float cosv)
{
    float ln = length(gn);
    float3 n = ln > 0.0 ? gn / ln : float3(0.0, 1.0, 0.0);
    float3 v = wp - RTE.xyz;
    float dv = max(length(v), 1e-6);
    v /= dv;
    if (dot(n, v) > 0.0) n = -n;
    float3 rn = n;
    float ls = length(sn);
    if (RTF.z > 0.5 && ls > 0.0) {
        // (rt6) the vertex normal, on the camera's side of the face as the geometric one; at a
        // silhouette (facing away) bent until it faces the camera a little
        rn = sn / ls;
        if (dot(rn, n) < 0.0) rn = -rn;
        float fv = dot(rn, v);
        if (fv > -0.05) rn = normalize(rn - v * (fv + 0.05));
    }
    float3 d = reflect(v, rn);
    {
        // (rt6) never into the surface: a ray below the face is lifted along it
        float dn = dot(d, n);
        if (dn < 0.01) d = normalize(d + n * (0.01 - dn));
    }
    cosv = saturate(-dot(v, rn));
    uint2 pxi = (uint2)px;
    uint ql = (pxi.x & 1u) + 2u * (pxi.y & 1u), qt = (uint)RTH.z & 3u;
    bool self = true;
    if (((uint)RTR.w & 1u) != 0u) {
        const float3 wt = QuadReadLaneAt(wp, qt), dt = QuadReadLaneAt(d, qt), dw = wp - wt;
        const float tl = 0.004 * dv + 0.5;
        self = ql == qt || dot(dw, dw) > tl * tl || dot(dt, d) < 0.995;
    }
    float4 h = float4(0.0, 0.0, 0.0, 0.0);
    {
        RayDesc r;
        r.Origin = wp + n * (RTP.y + RTP.z * dv);
        r.Direction = d;
        r.TMin = 0.0;
        r.TMax = RTR.z;
        RayQuery<RAY_FLAG_NONE> q;
        // (every lane runs the query when quad sharing: the tracer's result is read below; a
        // non-tracer's ray is cut to nothing)
        if (!self) r.TMax = 0.0;
        q.TraceRayInline(g_tlas, RAY_FLAG_NONE, (uint)RTX.z & 15u, r);
        while (q.Proceed()) {
            uint mfl;
            if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE &&
                nr_rt_alpha_pass(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics(), mfl))
                q.CommitNonOpaqueTriangleHit();
        }
        if (self && q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
            bool ok;
            float3 hc = nr_rt_hitcol(q.CommittedInstanceID(), q.CommittedPrimitiveIndex(), q.CommittedTriangleBarycentrics(), ok);
            if (ok) h = float4(hc, max(q.CommittedRayT(), 1e-3));
        }
    }
    if (((uint)RTR.w & 1u) != 0u) {
        const float4 ht = QuadReadLaneAt(h, qt);
        if (!self) h = ht;
    }
    return h;
}
// (rt6) the hit's colour as the mirror sees it: the game's fog (R[9]: fog = x + w * clip w,
// clamped to [z, y], 255 clear; the GS fog colour) over the hit's distance from the mirror (clip
// w per unit of eye distance: wn.w), RTF.x; and the weight of the hit (1 - the distance fade:
// from RTF.y x the ray's length to its end, where the hits stop, so their edge does not show)
float4 nr_rt_refl_look(float4 h, float fk)
{
    float3 c = h.rgb;
    if (RTF.x > 0.5) {
        float f = clamp(R[9].x + R[9].w * h.w * (RTF.w > 0.0 ? RTF.w : fk), R[9].z, R[9].y);
        uint fc = PS_FOGCOL;
        float3 fcol = float3(fc & 255u, (fc >> 8) & 255u, (fc >> 16) & 255u);
        c = floor((c * f + fcol * (255.0 - f)) / 256.0);
    }
    float wt = 1.0;
    if (RTF.y < 1.0) {
        float a = RTF.y * RTR.z;
        wt = 1.0 - smoothstep(a, RTR.z, h.w);
    }
    return float4(c, wt);
}
// RTR.x 1: an environment / reflection map's texel moves to the hit's colour x the texel / 128 (by RTR.y); a miss keeps it
float3 nr_rt_refl(float3 wp, float3 gn, float4 wn, float3 tex, float2 px)
{
    float cv;
    float4 h = nr_rt_refl_hit(wp, gn, wn.xyz, px, cv);
    if (RTP.w > 0.0 || ((uint)RTR.w & 2u) != 0u) return h.w > 0.0 ? floor(tex * 0.25 + float3(0.0, 96.0, 160.0)) : floor(tex * 0.5 + float3(96.0, 0.0, 0.0));   // (debug: cyan hit, red miss)
    // (the map's texel is the art's reflectance x its painted surroundings: the hit takes the place of
    // the surroundings at a mid grey 128 = 1.0, so the art's tint and strength stay -- a plain
    // replacement turned the blue-glass and dark-metal maps into bright copies of the floor)
    if (!(h.w > 0.0)) return tex;
    float4 lk = nr_rt_refl_look(h, wn.w);
    float3 hv = min(lk.rgb * tex / 128.0, 255.0);
    if (RTG.x > 0.0) {
        // (rt7) the brightness floor: in a dark place the hit (dark walls) would turn the art's bright
        // painted metal dull; below RTG.x x the painted texel's luminance the reflection blends
        // toward the painted texel until it reaches that level (bright hits keep the scene)
        const float3 Y = float3(0.299, 0.587, 0.114);
        const float lt = dot(tex, Y), lh = dot(hv, Y), lf = RTG.x * lt;
        if (lh < lf) hv = lerp(hv, tex, saturate((lf - lh) / max(lt - lh, 1e-3)));
    }
    return floor(lerp(tex, hv, saturate(RTR.y) * lk.w));
}
// RTR.x 2 (water: a blended, scrolling, non-Z-writing layer facing up): the layer's colour moves
// to the hit's by RTR.y x Schlick's Fresnel term (water, F0 0.02): little looking down, most at
// grazing angles; a miss keeps it (the art's water already shows the sky)
float3 nr_rt_refl_water(float3 wp, float3 gn, float4 wn, float3 col, float2 px)
{
    float cv, gl = length(gn);
    float4 h = nr_rt_refl_hit(wp, gn, wn.xyz, px, cv);   // (every lane: the quad exchange inside)
    if (!(gl > 0.0) || abs(gn.y) < 0.7 * gl) return col;   // (not a level surface: a waterfall, a bank)
    float f = 0.02 + 0.98 * pow(1.0 - cv, 5.0);
    if (RTP.w > 0.0 || ((uint)RTR.w & 2u) != 0u) return h.w > 0.0 ? floor(col * 0.25 + float3(0.0, 96.0, 160.0) * f + float3(0.0, 32.0, 0.0)) : floor(col * 0.5 + float3(96.0, 0.0, 0.0));
    if (!(h.w > 0.0)) return col;
    float4 lk = nr_rt_refl_look(h, wn.w);
    return floor(lerp(col, lk.rgb, saturate(RTR.y * f) * lk.w));
}
// RT2f, the penumbra filter (docs/RAYTRACING.md "Penumbra filter"; our own, after SVGF's temporal
// stage, CC0): the occluded fraction of the map's casters (one dithered ray per pixel) is
// accumulated over presents.  The pixel's world position is projected with the previous present's
// camera (RTV); the history there (2 x 2 taps, bilinear weights; one word per pixel: mean 10 bits,
// length 6 bits, the eye distance as a half float) counts where its stored eye distance matches
// this point's distance to that camera (2 % + 2 units: disocclusions, moving objects and other
// layers drop out).  New sample weight max(1 / length, 0.1).  Output = the accumulated mean,
// written as this present's history.  (Characters move: their shadow is traced apart, unfiltered.)
struct NrRtHist { float m1, len; bool ok; };
// (rt9) a moving receiver (RTMV.x: a character part) is reprojected from where the same surface point
// was in the previous present (RT_wq, VS_nr's wq: its previous pose and object rows), so the history
// follows the character; the stored eye distance must match that point's distance to the previous
// camera within a tighter tolerance (RTN.xy: the motion is exact, so a different surface there -- a
// disocclusion, the background a limb uncovered -- drops out); no previous pose (RTMV.z): no history
static float3 RT_wq = float3(0.0, 0.0, 0.0);
static bool RT_mv = false;
float nr_rt_htol(float dp) { return RT_mv ? dp * RTN.x + RTN.y : dp * 0.02 + 2.0; }
NrRtHist nr_rt_hist(float3 wp0, uint2 px, uint ch)
{
    NrRtHist h;
    h.m1 = 0.0; h.len = 0.0; h.ok = false;
    if (RTH.x <= 0.0 || RTQ.w <= 0.0 || RTMV.z > 0.5) return h;
    const float3 wp = RT_mv ? RT_wq : wp0;
    float4 pc = RTV[0] * wp.x + RTV[1] * wp.y + RTV[2] * wp.z + RTV[3];
    if (!(pc.w > 0.0)) return h;
    float2 pp = (pc.xy / pc.w - R[11].xy) * RTH.y - 0.5;   // (the previous present's pixel, this target's mapping)
    float dp = length(wp - RTQ.xyz), tol = nr_rt_htol(dp);
    uint W, H, st = (uint)max(RTA.z, 1.0);
    g_rthp.GetDimensions(W, H);
    W /= st;
    int2 c = (int2)floor(pp);
    float2 f = pp - (float2)c;
    float ws = 0.0, a1 = 0.0, al = 0.0;
    [unroll] for (int j = 0; j <= 1; j++)
        [unroll] for (int i = 0; i <= 1; i++) {
            int2 q = c + int2(i, j);
            if (q.x < 0 || q.y < 0 || q.x >= (int)W || q.y >= (int)H) continue;
            uint w0 = g_rthp[uint2((uint)q.x * st + ch, (uint)q.y)];
            if (!(abs(f16tof32(w0 >> 16) - dp) < tol) || (w0 & 0xFC00u) == 0u) continue;
            float wt = (i ? f.x : 1.0 - f.x) * (j ? f.y : 1.0 - f.y) + 1e-3;
            ws += wt;
            a1 += wt * (float)(w0 & 1023u);
            al += wt * (float)((w0 >> 10) & 63u);
        }
    if (ws < 0.05) return h;
    h.m1 = a1 / (ws * 1023.0);
    h.len = al / ws;
    h.ok = true;
    return h;
}
// (rt7) both words of a pixel's history (0 the shadow, 1 AO) in one pass: one projection, the same
// four taps (the AO path reads both, the shadow then takes word 0 from here)
void nr_rt_hist2(float3 wp0, uint2 px, out NrRtHist h0, out NrRtHist h1)
{
    h0.m1 = 0.0; h0.len = 0.0; h0.ok = false;
    h1 = h0;
    if (RTH.x <= 0.0 || RTQ.w <= 0.0 || RTMV.z > 0.5) return;
    const float3 wp = RT_mv ? RT_wq : wp0;
    float4 pc = RTV[0] * wp.x + RTV[1] * wp.y + RTV[2] * wp.z + RTV[3];
    if (!(pc.w > 0.0)) return;
    float2 pp = (pc.xy / pc.w - R[11].xy) * RTH.y - 0.5;
    float dp = length(wp - RTQ.xyz), tol = nr_rt_htol(dp);
    uint W, H, st = (uint)max(RTA.z, 1.0);
    g_rthp.GetDimensions(W, H);
    W /= st;
    int2 c = (int2)floor(pp);
    float2 f = pp - (float2)c;
    float2 ws = 0.0, a1 = 0.0, al = 0.0;
    [unroll] for (int j = 0; j <= 1; j++)
        [unroll] for (int i = 0; i <= 1; i++) {
            int2 q = c + int2(i, j);
            if (q.x < 0 || q.y < 0 || q.x >= (int)W || q.y >= (int)H) continue;
            float wt = (i ? f.x : 1.0 - f.x) * (j ? f.y : 1.0 - f.y) + 1e-3;
            [unroll] for (uint ch = 0u; ch < 2u; ch++) {
                uint w0 = g_rthp[uint2((uint)q.x * st + ch, (uint)q.y)];
                if (!(abs(f16tof32(w0 >> 16) - dp) < tol) || (w0 & 0xFC00u) == 0u) continue;
                ws[ch] += wt;
                a1[ch] += wt * (float)(w0 & 1023u);
                al[ch] += wt * (float)((w0 >> 10) & 63u);
            }
        }
    if (ws.x >= 0.05) { h0.m1 = a1.x / (ws.x * 1023.0); h0.len = al.x / ws.x; h0.ok = true; }
    if (ws.y >= 0.05) { h1.m1 = a1.y / (ws.y * 1023.0); h1.len = al.y / ws.y; h1.ok = true; }
}
float nr_rt_filter(float occ, bool keep, NrRtHist h, float3 wp, uint2 px, uint ch)
{
    if (RTH.x <= 0.0) return occ;
    float m1 = occ, len = 1.0;
    if (keep) {
        m1 = h.m1; len = h.len;
    } else if (h.ok) {
        m1 = lerp(h.m1, occ, max(1.0 / (h.len + 1.0), RT_mv ? RTN.w : 0.1));
        len = min(h.len + 1.0, 32.0);
    }
    uint W, H, st = (uint)max(RTA.z, 1.0);
    g_rth.GetDimensions(W, H);
    if (px.x * st + ch < W && px.y < H && !((uint)RTH.w & 4u))
        g_rth[uint2(px.x * st + ch, px.y)] = (uint)(saturate(m1) * 1023.0 + 0.5) | ((uint)len << 10) | (f32tof16(length(wp - RTE.xyz)) << 16);
    return m1;
}
// shadow rays from the receiver's pixel to the key light (docs/RAYTRACING.md "Shadows"): only surfaces
// whose visible side faces the light are tested (the baked lighting already darkens the others);
// RTM.z rays spread over the light's disc (radius RTM.w) with a per-pixel rotation (interleaved
// gradient noise) make the penumbra soft; the occluded fraction scales the colour towards RTC before
// fog, so fogged distance keeps the original look
// (rt9) the mean of a noisy per-pixel term over the pixel's 2 x 2 quad, on the same surface only (each
// neighbour within 0.4 % of the eye distance + 0.5 units and turned the same way): a moving receiver's
// one-ray samples, four independent rotations, before the history (all lanes reach it)
float nr_rt_qavg(float x, bool ok, float3 wp, float3 n, float dv, out float mn, out float mx)
{
    const float tl = 0.004 * dv + 0.5;
    float s = x, c = 1.0;
    mn = x; mx = x;
    [unroll] for (uint k = 0u; k < 3u; k++) {
        const float xo = k == 0u ? QuadReadAcrossX(x) : k == 1u ? QuadReadAcrossY(x) : QuadReadAcrossDiagonal(x);
        const float3 po = k == 0u ? QuadReadAcrossX(wp) : k == 1u ? QuadReadAcrossY(wp) : QuadReadAcrossDiagonal(wp);
        const float3 no = k == 0u ? QuadReadAcrossX(n) : k == 1u ? QuadReadAcrossY(n) : QuadReadAcrossDiagonal(n);
        const uint oo = k == 0u ? QuadReadAcrossX(ok ? 1u : 0u) : k == 1u ? QuadReadAcrossY(ok ? 1u : 0u) : QuadReadAcrossDiagonal(ok ? 1u : 0u);
        const float3 dw = po - wp;
        if (oo != 0u && dot(dw, dw) <= tl * tl && dot(no, n) >= 0.9) { s += xo; c += 1.0; mn = min(mn, xo); mx = max(mx, xo); }
    }
    return ok ? s / c : x;
}
// (rt9) a moving receiver's history clamped to its quad's current samples (+-RTN margin): what the
// history remembers of a pose that moved on (a swinging leg's AO, a shadow edge crossing an arm)
// cannot outlast the current samples -- the ghost goes, the averaging stays where they agree
void nr_rt_hclamp(inout NrRtHist h, float mn, float mx, bool on)
{
    if (on && h.ok) h.m1 = clamp(h.m1, mn - RTO.x, mx + RTO.x);
}
// (rt9) a moving receiver's samples: white noise per pixel (a hash) stepped per present by the golden
// ratio (each pixel's own sequence is stratified in time); interleaved gradient noise, the static
// receivers' pattern, left a diagonal lattice on characters once their quads were averaged and the
// history followed them
float nr_rt_hash(uint2 p, uint k)
{
    uint h = p.x * 0x8DA6B343u ^ p.y * 0xD8163841u ^ k * 0xCB1AB31Fu;
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return (float)(h >> 8) * (1.0 / 16777216.0);
}
float nr_rt_mvrand(float2 px, uint k, float step)
{
    return frac(nr_rt_hash((uint2)px, k) + step * fmod(RTH.z, 1024.0));
}
float3 nr_rt_shade(float3 wp, float3 gn, float3 col, float2 px, float3 wq)
{
    RT_wq = wq;
    RT_mv = RTMV.x > 0.5;
    // RTP.w 5 ($RG_RT_DBGMV=1, with RG_RT=2): the motion -- red = |wq - wp| (255 = 8 units), green 255 = a
    // moving receiver with its previous pose, blue 255 = one without (no history)
    if (RTP.w > 4.5) return float3(floor(saturate(length(wq - wp) / 8.0) * 255.0), RT_mv ? 255.0 : 0.0, RTMV.z > 0.5 ? 255.0 : 0.0);
    // (rt8) a character receiver (RTX.z 3: its reflection rays see the map only): characters move every
    // frame, so the penumbra filter's history (reprojected by the camera alone) rarely holds and one
    // jittered ray per pixel showed as a dither / halftone pattern on them; they take the AO-free,
    // unjittered shadow ray (a stable edge) -- docs/RAYTRACING.md "RT8", the characters' pattern
    const bool chrold = ((uint)RTI.w & 2u) != 0u;   // ($RG_RT_CHRPAT=0: rt7's behaviour, a control)
    // (rt9) with motion vectors (RTMV.w bit 0, $RG_RT_MV): the history follows the character, so its AO
    // and soft shadow come back (chrmv); bit 1: the noisy terms averaged over the quad first
    const bool chrmv = RTX.z < 7.5 && ((uint)RTMV.w & 1u) != 0u && !chrold;
    const bool chrq = chrmv && ((uint)RTMV.w & 2u) != 0u;
    const bool chrR = RTX.z < 7.5 && !chrold && !chrmv;
    float ln = length(gn);
    // (rt4: no early return before the quad exchange below -- a degenerate normal is a flag)
    const bool ngood = ln > 0.0;
    const float3 col0 = col;
    float3 n = ngood ? gn / ln : float3(0.0, 1.0, 0.0);
    float3 v = RTE.xyz - wp;
    if (dot(n, v) < 0.0) n = -n;
    if (RTP.w > 2.5) {
        // RTP.w 3 ($RG_RT_DBGVIS=1, a control of the candidate loop): a ray from the camera to this
        // pixel; green = the first hit is this surface (within 2 % of the distance), red = something
        // nearer (an alpha-tested card the raster shows as see-through: the loop disagrees with the
        // alpha test), blue = no hit (this surface is not a caster)
        float dv = length(v);
        RayDesc r;
        r.Origin = RTE.xyz;
        r.Direction = -v / dv;
        r.TMin = 0.0;
        r.TMax = dv * 1.05 + 4.0;
        RayQuery<RAY_FLAG_NONE> q;
        q.TraceRayInline(g_tlas, RAY_FLAG_NONE, 0xFF, r);
        while (q.Proceed()) {
            uint mfl;
            if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE &&
                nr_rt_alpha_pass(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics(), mfl))
                q.CommitNonOpaqueTriangleHit();
        }
        if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return floor(col * 0.5 + float3(0.0, 0.0, 128.0));
        return q.CommittedRayT() < dv * 0.98 - 2.0 ? floor(col * 0.5 + float3(128.0, 0.0, 0.0)) : floor(col * 0.5 + float3(0.0, 128.0, 0.0));
    }
    float3 o = wp + n * (RTP.y + RTP.z * length(v));
    float aov = 0.0;   // (rt4) the occlusion, applied with the sun's shadow below
    NrRtHist hs0;      // (rt7) the shadow's history word, read with AO's (RTG.w 1: nr_rt_hist2)
    hs0.m1 = 0.0; hs0.len = 0.0; hs0.ok = false;
    bool hs0ok = false;
    if (RTA.x > 0.0 && !chrR) {
        // RT2e, ambient occlusion (first pass, off by default: graphics.raytracing = shadows + AO):
        // one cosine-weighted ray of RTA.x units around the normal against the opaque casters (map
        // and characters), occlusion falling off with the hit distance, accumulated by the
        // penumbra filter's history (word 1); the colour scales by 1 - strength x occlusion,
        // before the sun's shadow and fog
        float2 fq = floor(px) + 7.31 * fmod(RTH.z, 64.0);
        float u1 = frac(52.9829189 * frac(dot(fq, float2(0.06711056, 0.00583715))));
        float u2 = frac(52.9829189 * frac(dot(fq + float2(17.0, 3.0), float2(0.06711056, 0.00583715))));
        if (chrmv && ((uint)RTMV.w & 32u)) { u1 = nr_rt_mvrand(px, 1u, 0.6180340); u2 = nr_rt_mvrand(px, 2u, 0.7548777); }
        float z = 2.0 * u1 - 1.0, ph = 6.2831853 * u2, rr = sqrt(max(1.0 - z * z, 0.0));
        float3 ad = normalize(n + float3(rr * cos(ph), rr * sin(ph), z) * 0.999);
        // (rt7) RTG.y: one AO ray per 2 x 2 quad (as the shadow's quad trace, the tracer rotating per
        // present so the history averages the four); a pixel whose tracer is far from it or turned
        // another way traces itself.  Every lane of the quad reaches the exchange
        const bool aq = RTG.y > 0.5;
        // (the history first: a pixel shares its quad's ray only once its own history has settled --
        // a young history (a moving character's surroundings, a disocclusion) showed the shared
        // samples as a 2 x 2 dot mesh, shots/aoquad_map_juraika_4400.png)
        const bool ahist = RTH.x > 0.0 && !((uint)RTG.z & 2u);
        NrRtHist h1;
        h1.m1 = 0.0; h1.len = 0.0; h1.ok = false;
        if (ahist && ngood) {
            if (RTG.w > 0.5) { nr_rt_hist2(wp, (uint2)px, hs0, h1); hs0ok = true; }
            else h1 = nr_rt_hist(wp, (uint2)px, 1u);
        }
        bool aself = ngood;
        const uint aql = ((uint)px.x & 1u) + 2u * ((uint)px.y & 1u), aqt = (uint)RTH.z & 3u;
        if (aq) {
            const bool tw = QuadReadLaneAt(ngood, aqt);
            const float3 wt = QuadReadLaneAt(wp, aqt), nt = QuadReadLaneAt(n, aqt), dw = wp - wt;
            const float tl = 0.004 * length(v) + 0.5;
            aself = ngood && (aql == aqt || !tw || !(h1.ok && h1.len >= 8.0) || dot(dw, dw) > tl * tl || dot(nt, n) < 0.9);
        }
        float ao = 0.0;
        // (rt9) a moving character part: RTN.z rays (stratified: R2 steps from the pixel's sample);
        // RTMV.w bit 2: its AO rays see the characters too (mask 5)
        const uint nao = chrmv || ((uint)RTMV.w & 8u) ? (uint)clamp(RTN.z, 1.0, 16.0) : 1u;   // (bit 3: measurement, every receiver)
        const uint aom = chrold || (chrmv && ((uint)RTMV.w & 4u)) ? 0x05 : 0x01;
        if (aself && !((uint)RTG.z & 1u)) {
            [loop] for (uint ka = 0u; ka < nao; ka++) {
                float3 da = ad;
                if (ka > 0u) {
                    const float v1 = frac(u1 + 0.7548777 * (float)ka), v2 = frac(u2 + 0.5698403 * (float)ka);
                    const float z2 = 2.0 * v1 - 1.0, ph2 = 6.2831853 * v2, rr2 = sqrt(max(1.0 - z2 * z2, 0.0));
                    da = normalize(n + float3(rr2 * cos(ph2), rr2 * sin(ph2), z2) * 0.999);
                }
                RayDesc r;
                r.Origin = o;
                r.Direction = da;
                r.TMin = 0.0;
                r.TMax = RTA.x;
                RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> q;
                q.TraceRayInline(g_tlas, RAY_FLAG_NONE, aom, r);   // (rt8: the map only; a moving character's AO on the ground has no history: halftone dots)
                q.Proceed();
                ao += q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 1.0 - q.CommittedRayT() / RTA.x : 0.0;
            }
            ao /= (float)nao;
        }
        float amn = 0.0, amx = 1.0;
        if (chrq) ao = nr_rt_qavg(ao, aself && !((uint)RTG.z & 1u), wp, n, length(v), amn, amx);
        nr_rt_hclamp(h1, amn, amx, chrq && ((uint)RTMV.w & 16u) != 0u);
        if (aq) {
            const float at = QuadReadLaneAt(ao, aqt);
            if (ngood && !aself) ao = at;
        }
        if (ngood) {
            if (ahist) ao = nr_rt_filter(ao, false, h1, wp, (uint2)px, 1u);
            if (RTP.w > 0.0 && RTA.w < 0.0) return floor(float3(255.0, 255.0, 255.0) * (1.0 - ao));   // ($RG_RT_AODBG=1: the occlusion alone)
            aov = ao;
        }
    }
    float3 L = RTL.xyz;
    const bool facing = ngood && dot(n, L) > 0.0;
    uint nr = (uint)max(RTM.z, 1.0);
    if (chrmv) nr = max(nr, (uint)clamp(RTO.y, 1.0, 16.0));   // (rt9) a moving character part's own shadow rays per pixel (RTO.y)
    float occ = 0.0;
    uint hitm = 0u, hm;
    uint2 pxi = (uint2)px;
    // RTH.w bits: 1 half rate ($RG_RT_HALF); $RG_RT_FEXP measurement controls: 2 no history read, 4 no history write, 8 no
    // characters-only ray, 16 no map rays
    const uint fexp = (uint)RTH.w;
    // RTP.w 4 ($RG_RT_DBGHIST=1, with RG_RT=2): green = the filter found a history, red = none
    if (RTP.w > 3.5 && facing) { NrRtHist h0 = nr_rt_hist(wp, pxi, 0u); nr_rt_filter(0.0, false, h0, wp, pxi, 0u); return h0.ok ? floor(col * 0.5 + float3(0.0, 128.0, 0.0)) : floor(col * 0.5 + float3(128.0, 0.0, 0.0)); }
    // with the filter, the map's casters (masks 1 / 2) are filtered; the characters (4 / 8) move,
    // so a history of their shadow would trail: one ray of their own, unfiltered (a hard-ish,
    // dithered edge right under them), combined after the filter
    const bool split = RTH.x > 0.0;
    uint mo = split ? ((uint)RTX.x & 3u) : (uint)RTX.x, mc = split ? ((uint)RTX.y & 3u) : (uint)RTX.y;
    // a Vogel disc over the light (golden-angle steps), rotated and offset in radius per pixel by
    // interleaved gradient noise (with the filter on, moved per present so the history averages
    // different directions): one ray dithers the penumbra, more rays average it
    float3 tb = normalize(abs(L.y) < 0.9 ? cross(L, float3(0.0, 1.0, 0.0)) : cross(L, float3(1.0, 0.0, 0.0)));
    float3 bb = cross(L, tb);
    float2 fp = floor(px);
    float fo = split ? 5.588238 * fmod(RTH.z, 64.0) : 0.0;
    float rot = 6.2831853 * frac(52.9829189 * frac(dot(fp + fo, float2(0.06711056, 0.00583715))));
    float rof = frac(52.9829189 * frac(dot(fp + float2(5.0, 11.0) + fo * 1.618034, float2(0.06711056, 0.00583715))));
    if (chrmv && ((uint)RTMV.w & 32u)) { rot = 6.2831853 * nr_rt_mvrand(px, 3u, 0.6180340); rof = nr_rt_mvrand(px, 4u, 0.5698403); }
    float3 d0 = RTM.w <= 0.0 ? L : normalize(L + (tb * cos(rot) + bb * sin(rot)) * (sqrt(rof / (float)nr) * RTM.w));
    // half rate (RTH.w bit 0, $RG_RT_HALF=1; bit 5 too: quarter rate, $RG_RT_HALF=2): in every other
    // 8 x 8 tile (alternating per present; quarter: 3 of 4) a pixel with a settled history (4
    // presents or more) reuses it instead of tracing the map
    NrRtHist hh;
    hh.m1 = 0.0; hh.len = 0.0; hh.ok = false;
    bool reuse = false;
    // (RTH.w bit 5: quarter rate, each tile of a 2 x 2 group traces every fourth present)
    const uint tq = (fexp & 32u) ? ((((pxi.x >> 3u) & 1u) + 2u * ((pxi.y >> 3u) & 1u) + (uint)RTH.z) & 3u)
                                 : (((pxi.x >> 3u) + (pxi.y >> 3u) + (uint)RTH.z) & 1u);
    if (facing && split && (fexp & 1u) && tq != 0u && !chrq) {
        if (hs0ok) hh = hs0; else hh = nr_rt_hist(wp, pxi, 0u);
        reuse = hh.ok && hh.len >= 4.0;
    }
    // RTH.w bit 6 (rt4, $RG_RT_QUAD: internal resolution 3x and up): one map trace per 2 x 2 pixel
    // quad, the tracing pixel rotating per present (the filter's history then averages the four);
    // a pixel whose tracer is far from it (an edge: 0.4 % of the eye distance + 0.5 units), faces
    // away, reuses its history or is not facing traces itself.  All lanes of a quad reach the
    // exchange (no return before it; discarded pixels are demoted helpers)
    const bool want = facing && !reuse && !(fexp & 16u);
    bool self = want;
    uint ql = (pxi.x & 1u) + 2u * (pxi.y & 1u), qt = (uint)RTH.z & 3u;
    if ((fexp & 64u) != 0u && !chrq) {
        const bool tw = QuadReadLaneAt(want, qt);
        const float3 wt = QuadReadLaneAt(wp, qt), dw = wp - wt;
        const float tl = 0.004 * length(v) + 0.5;
        self = want && (ql == qt || !tw || dot(dw, dw) > tl * tl);
    }
    if (reuse || (fexp & 16u)) {   // (16: measurement, no map rays at all)
        occ = hh.m1;
    } else if (!self) {
    } else if (RTM.w <= 0.0 || chrR) {
        float wg;
        nr_rt_ray(o, L, mo, mc, hitm, wg);
        occ = wg;
    } else {
        [loop] for (uint k = 0u; k < nr; k++) {
            float rr = sqrt(((float)k + rof) / (float)nr) * RTM.w;
            float th = rot + 2.39996323 * (float)k;
            float3 d = k == 0u ? d0 : normalize(L + (tb * cos(th) + bb * sin(th)) * rr);
            float wg;
            if (nr_rt_ray(o, d, mo, mc, hm, wg)) hitm = hm;
            occ += wg;
        }
        occ /= (float)nr;
    }
    if ((fexp & 64u) != 0u && !chrq) {
        const float ot = QuadReadLaneAt(occ, qt);
        if (want && !self) occ = ot;
    }
    float smn = 0.0, smx = 1.0;
    if (chrq) occ = nr_rt_qavg(occ, self && !reuse, wp, n, length(v), smn, smx);
    // the characters-only ray (with the filter: the map's history would trail a moving character's shadow), combined
    // after the filter below.  (rtshadow) RTO.z > 1.5: RTO.z rays over a disc of radius RTO.w (tangent) around L, a
    // Vogel disc rotated per pixel / per quad only (interleaved gradient noise, no per-present step: a still scene's
    // pattern stands still, nothing new to flicker), then (RTO.z fraction .5) the mean over the pixel's 2 x 2 quad on
    // the same surface (the quad's lanes then trace one stratified disc of 4 x RTO.z rays) -- a soft area-light edge instead of the single ray's hard, stair-stepped one.  The quad exchange
    // is before the !facing return (every lane reaches it).  RTO.z <= 1.5 ($RG_RT_CHRSOFT=0): rt4's one ray along L
    bool nearc = false;
    [unroll] for (uint b = 0u; b < 8u; b++) {
        // the segment o + L t, t in [0, 400], against sphere b
        float3 oc = RTB[b].xyz - o;
        float t = clamp(dot(oc, L), 0.0, 400.0);
        float3 e = oc - L * t;
        nearc = nearc || (RTB[b].w > 0.0 && dot(e, e) <= RTB[b].w * RTB[b].w);
    }
    float occc = 0.0;   // (rt14q) the characters-only ray's shadow (its own multiplier when RTC.w > 1.5)
    const uint ncs = (uint)RTO.z;
    const bool csoft = ncs > 1u && RTO.w > 0.0;
    const bool ctr = facing && split && nearc && ((uint)RTX.x & 12u) != 0u && !(fexp & 8u);
    if (ctr) {
        float wg;
        RTP_dyn = true;
        if (!csoft) {
            // (along L itself: a stable hard edge; a dithered one would crawl as the character moves)
            if (nr_rt_ray(o, L, (uint)RTX.x & 12u, (uint)RTX.y & 12u, hm, wg)) { hitm = hm; occc = wg; }
        } else {
            // (with the quad mean: one rotation per 2 x 2 quad, each lane a quarter turn and a quarter of the radius step
            // further, so the quad's 4 x RTO.z rays are one stratified disc; without: the pixel's own rotation and offset)
            const bool cqm = frac(RTO.z) > 0.25;
            const float2 cq = cqm ? floor(fp * 0.5) : fp;
            const float cl = (float)(((uint)fp.x & 1u) + 2u * ((uint)fp.y & 1u));
            const float crot = 6.2831853 * frac(52.9829189 * frac(dot(cq, float2(0.06711056, 0.00583715)))) + (cqm ? 1.5707963 * cl : 0.0);
            const float crof = cqm ? (cl + 0.5) * 0.25 : frac(52.9829189 * frac(dot(cq + float2(5.0, 11.0), float2(0.06711056, 0.00583715))));
            [loop] for (uint kc = 0u; kc < ncs; kc++) {
                const float rr = sqrt(((float)kc + crof) / (float)ncs) * RTO.w;
                const float th = crot + 2.39996323 * (float)kc;
                if (nr_rt_ray(o, normalize(L + (tb * cos(th) + bb * sin(th)) * rr), (uint)RTX.x & 12u, (uint)RTX.y & 12u, hm, wg)) { hitm = hm; occc += wg; }
            }
            occc /= (float)ncs;
        }
        RTP_dyn = false;
    }
    if (csoft && frac(RTO.z) > 0.25) { float cmn, cmx; occc = nr_rt_qavg(occc, ctr, wp, n, length(v), cmn, cmx); }
    // (rt4) ambient occlusion darkens the ambient part of the baked light: full on faces turned
    // away from the sun or in its shadow, RTA.w of it where the sun lights the face (its direct
    // light is not occluded by what is near; $RG_RT_AO_LIT)
    if (!facing) { col = floor(col * (1.0 - RTA.y * aov)); return !ngood ? col0 : RTP.w > 0.0 ? floor(col * 0.75 + float3(0.0, 0.0, 64.0)) : col; }
    // (the history after the rays: nothing the rays do waits for its loads)
    if (split) {
        if (!reuse) { if (hs0ok) hh = hs0; else hh = nr_rt_hist(wp, pxi, 0u); }
        if (fexp & 2u) hh.ok = false;
        nr_rt_hclamp(hh, smn, smx, chrq && ((uint)RTMV.w & 16u) != 0u && !reuse);
        occ = nr_rt_filter(occ, reuse, hh, wp, pxi, 0u);
    }
    if (RTC.w <= 1.5) occ = max(occ, occc);   // (rtshadow: the characters-only ray, traced above the !facing return)
    if (RTS.x >= 0.0) {
        uint nt = WaveActiveCountBits(true), ns = WaveActiveCountBits(occ > 0.5);
        if (WaveIsFirstLane()) {
            uint a = (uint)RTS.x * 8u;
            g_rtstat.InterlockedAdd(a, nt);
            g_rtstat.InterlockedAdd(a + 4u, ns);
        }
    }
    // RTP.w 2 ($RG_RT_DBGID=1): the hit instance's mesh id as colour (R low byte, G high byte, B 255)
    if (RTP.w > 1.5 && occ > 0.0) return float3((float)(hitm & 255u), (float)((hitm >> 8) & 255u), 255.0);
    if (RTP.w > 0.0) return lerp(floor(col * 0.75 + float3(0.0, 64.0, 0.0)), floor(col * 0.5 + float3(128.0, 0.0, 128.0)), occ);
    if (aov > 0.0) col = floor(col * (1.0 - RTA.y * aov * lerp(saturate(RTA.w), 1.0, occ)));
    if (RTC.w > 1.5) return floor(min(lerp(col, col * RTC.rgb, occ), lerp(col, col * (RTC.w - 2.0), occc)));   // (rt14q)
    return floor(lerp(col, col * RTC.rgb, occ));
}
#endif

#ifdef NR_RT
// (rt8) emissive lights (docs/RAYTRACING.md "RT8"): the frame's list of emitters (tagged lamps,
// screens, crystals, glow sprites; nr_emi.h) as spheres: each adds colour x r^2 / (d^2 + r^2) x the
// cosine (wrapped past the horizon by the sphere's size r / d) x a window to its reach.  The two
// strongest are tested with a shadow ray to the emitter's sphere (map opaque casters and the
// characters, RTX.x's masks); the rest add unshadowed.  No noise, so no history.
// one light's contribution at (wp, n); a.xyz position, a.w radius, c.rgb colour, c.w reach
float3 nr_rt_emi_one(float4 a, float4 c, float3 wp, float3 n)
{
    const float3 d = a.xyz - wp;
    const float d2 = dot(d, d);
    if (d2 >= c.w * c.w) return float3(0.0, 0.0, 0.0);
    const float dl = sqrt(d2);
    const float3 l = d / max(dl, 0.001);
    const float sr = a.w / max(dl, a.w);
    const float cw = saturate((dot(n, l) + sr) / (1.0 + sr));
    const float q = d2 / (c.w * c.w);
    return c.rgb * (a.w * a.w / (d2 + a.w * a.w) * cw * (1.0 - q) * (1.0 - q));
}
// a shadow ray from o to light a's sphere: 1 = blocked
float nr_rt_emi_ray(float4 a, float3 o)
{
    const float3 d = a.xyz - o;
    const float dl = length(d);
    const float tmax = dl - a.w;
    if (!(tmax > 1.0)) return 0.0;
    RayDesc r;
    r.Origin = o;
    r.Direction = d / dl;
    r.TMin = 0.0;
    r.TMax = tmax;
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> qr;
    qr.TraceRayInline(g_tlas, RAY_FLAG_NONE, (uint)RTX.x & 5u, r);
    qr.Proceed();
    return qr.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 1.0 : 0.0;
}
// the two strongest of (y0, i0) / (y1, i1) and another pair (the quad merge below)
void nr_rt_emi_top2(inout float b0, inout uint i0, inout float b1, inout uint i1, float c0, uint j0, float c1, uint j1)
{
    [unroll] for (uint k = 0u; k < 2u; k++) {
        const float y = k == 0u ? c0 : c1;
        const uint j = k == 0u ? j0 : j1;
        if (j == 0xFFFFFFFFu || j == i0 || j == i1) continue;
        if (y > b0) { b1 = b0; i1 = i0; b0 = y; i0 = j; }
        else if (y > b1) { b1 = y; i1 = j; }
    }
}
// (rt9) the cost (docs/RAYTRACING.md "RT9"): RTJ.xy (as uint) the draw's light mask (lights whose reach
// meets the draw's world box, nr_vulkan.cpp emi_mask; all set: no culling); RTJ.z bit 0: the quad
// shares the work -- each of the 2 x 2 pixels sums a quarter of the lights at its own position, the
// sums and the two strongest lights are exchanged, and each strongest light gets two shadow rays
// (the diagonal pixels) instead of four; a quad whose pixels lie on different surfaces (an edge:
// farther apart than 4 x 0.4 % of the eye distance + 0.5 units, or turned another way) evaluates
// every light per pixel as rt8.  Every lane reaches the exchanges (no early return)
float3 nr_rt_emi(float3 wp, float3 gn, float2 px)
{
    const uint cnt = (uint)RTI.z;
    const float ln = length(gn);
    const bool ok = cnt > 0u && ln > 0.0;
    float3 n = ln > 0.0 ? gn / ln : float3(0.0, 1.0, 0.0);
    const float3 v = RTE.xyz - wp;
    if (dot(n, v) < 0.0) n = -n;
    const uint64_t base = nr_rt_a64(asuint(RTI.x), asuint(RTI.y));
    const uint2 msk = uint2(asuint(RTJ.x), asuint(RTJ.y));
    const bool mk = RTJ.w < 0.5 && cnt <= 64u;   // (RTJ.w 1: no mask -- culling off or a list over 64)
    const float3 Y = float3(0.299, 0.587, 0.114);
    bool quad = ((uint)RTJ.z & 1u) != 0u;
    if (quad) {
        const float tl = 4.0 * (0.004 * length(v) + 0.5);
        uint same = ok ? 1u : 0u;
        [unroll] for (uint k = 0u; k < 3u; k++) {
            const float3 po = k == 0u ? QuadReadAcrossX(wp) : k == 1u ? QuadReadAcrossY(wp) : QuadReadAcrossDiagonal(wp);
            const float3 no = k == 0u ? QuadReadAcrossX(n) : k == 1u ? QuadReadAcrossY(n) : QuadReadAcrossDiagonal(n);
            const uint oo = k == 0u ? QuadReadAcrossX(ok ? 1u : 0u) : k == 1u ? QuadReadAcrossY(ok ? 1u : 0u) : QuadReadAcrossDiagonal(ok ? 1u : 0u);
            const float3 dw = po - wp;
            if (oo == 0u || dot(dw, dw) > tl * tl || dot(no, n) < 0.9) same = 0u;
        }
        same = min(same, QuadReadAcrossX(same));
        same = min(same, QuadReadAcrossY(same));
        quad = same != 0u;
    }
    const uint lane = ((uint)px.x & 1u) + 2u * ((uint)px.y & 1u);
    const uint i0s = quad ? lane : 0u, step = quad ? 4u : 1u;
    float3 sum = float3(0.0, 0.0, 0.0);
    float b0 = 0.0, b1 = 0.0;
    uint i0 = 0xFFFFFFFFu, i1 = 0xFFFFFFFFu;
    if (ok) {
        [loop] for (uint i = i0s; i < cnt; i += step) {
            if (mk && ((i < 32u ? msk.x >> i : msk.y >> (i - 32u)) & 1u) == 0u) continue;
            const float4 a = vk::RawBufferLoad<float4>(base + (uint64_t)i * 32u, 16);
            const float4 c = vk::RawBufferLoad<float4>(base + (uint64_t)i * 32u + 16u, 16);
            const float3 e = nr_rt_emi_one(a, c, wp, n);
            const float y = dot(e, Y);
            if (!(y > 0.0)) continue;
            sum += e;
            if (y > b0) { b1 = b0; i1 = i0; b0 = y; i0 = i; }
            else if (y > b1) { b1 = y; i1 = i; }
        }
    }
    const float3 o = wp + n * (RTP.y + RTP.z * length(v));
    float sh0 = 0.0, sh1 = 0.0;
    if (quad) {
        sum += QuadReadAcrossX(sum);
        sum += QuadReadAcrossY(sum);
        {
            const float c0 = QuadReadAcrossX(b0), c1 = QuadReadAcrossX(b1);
            const uint j0 = QuadReadAcrossX(i0), j1 = QuadReadAcrossX(i1);
            nr_rt_emi_top2(b0, i0, b1, i1, c0, j0, c1, j1);
        }
        {
            const float c0 = QuadReadAcrossY(b0), c1 = QuadReadAcrossY(b1);
            const uint j0 = QuadReadAcrossY(i0), j1 = QuadReadAcrossY(i1);
            nr_rt_emi_top2(b0, i0, b1, i1, c0, j0, c1, j1);
        }
        // (the merge order differs per lane only on ties: take lane 0's pair for every lane)
        i0 = QuadReadLaneAt(i0, 0u);
        i1 = QuadReadLaneAt(i1, 0u);
        // lanes 0 / 3 trace the strongest light, 1 / 2 the second; each pixel takes the pair's mean
        const uint mine = (lane == 0u || lane == 3u) ? i0 : i1;
        float h = 0.0;
        if (mine != 0xFFFFFFFFu) h = nr_rt_emi_ray(vk::RawBufferLoad<float4>(base + (uint64_t)mine * 32u, 16), o);
        const float hx = QuadReadAcrossX(h), hy = QuadReadAcrossY(h), hd = QuadReadAcrossDiagonal(h);
        // (lane 0: itself + diagonal for i0, X / Y neighbours for i1; the others alike)
        const bool a0 = lane == 0u || lane == 3u;
        sh0 = 0.5 * (a0 ? h + hd : hx + hy);
        sh1 = 0.5 * (a0 ? hx + hy : h + hd);
    } else if (ok) {
        if (i0 != 0xFFFFFFFFu) sh0 = nr_rt_emi_ray(vk::RawBufferLoad<float4>(base + (uint64_t)i0 * 32u, 16), o);
        if (i1 != 0xFFFFFFFFu) sh1 = nr_rt_emi_ray(vk::RawBufferLoad<float4>(base + (uint64_t)i1 * 32u, 16), o);
    }
    if (!ok) return float3(0.0, 0.0, 0.0);
    // the shadowed strongest lights' light at this pixel (re-evaluated here: exact per pixel)
    [unroll] for (uint k = 0u; k < 2u; k++) {
        const uint ii = k == 0u ? i0 : i1;
        const float sv = k == 0u ? sh0 : sh1;
        if (ii == 0xFFFFFFFFu || !(sv > 0.0)) continue;
        const float4 a = vk::RawBufferLoad<float4>(base + (uint64_t)ii * 32u, 16);
        const float4 c = vk::RawBufferLoad<float4>(base + (uint64_t)ii * 32u + 16u, 16);
        const float3 e = nr_rt_emi_one(a, c, wp, n);
        if (dot(e, Y) < 1.0) continue;
        sum -= e * sv;
    }
    // a soft ceiling (many lights, or one too near): at most +RTI_K of the baked full light, smoothly
    sum = max(sum, float3(0.0, 0.0, 0.0));
    const float ys = dot(sum, Y), K = 160.0;
    return sum * (K / (K + ys));
}
#endif

#ifdef NR_RT
// (rtgi) RT10, one-bounce diffuse GI (docs/RAYTRACING.md "RT10"; our own, CC0).  One cosine-weighted ray
// from the receiver (2 x 2 quad rate from RTGI.w bit 0: the tracer rotates per present) against the map's
// casters (opaque, and the cut-out cards through the alpha candidate loop with bit 3); the hit's colour is
// the art's own (material x vertex colour x texel: nr_rt_hitcol -- its baked light), darkened by the
// receivers' shadow multiplier where the sun's ray from the hit is blocked (bit 1; faces turned away from
// the sun keep the baked shade) and lit by the emissive lights at the hit (bit 2, unshadowed); a miss and
// the far end of the ray (fade from 60 % of RTGI.z) add nothing (the sky is in the art already).  The
// samples are accumulated in the penumbra filter's history (words 2-3 of a pixel: RGB / 384 as 11:11:10,
// dithered; length << 10 | the eye distance), reprojected like the shadow's (moving characters from their
// previous pose, rt9; a character without motion vectors takes no bounce), the history read as the 2 x 2
// bilinear taps plus four spatial taps at RTGJ.y pixels (rotated per present: a recursive spatial filter
// over the frames).  Returns the bounce's light (0..255 units, the art's full light = the texel's colour)
float3 nr_rt_gi_unpack(uint w)
{
    return float3((float)(w & 2047u) * (1.0 / 2047.0), (float)((w >> 11) & 2047u) * (1.0 / 2047.0), (float)(w >> 22) * (1.0 / 1023.0)) * 384.0;
}
uint nr_rt_gi_pack(float3 c, float3 r)
{
    const float3 q = saturate(c * (1.0 / 384.0)) * float3(2047.0, 2047.0, 1023.0) + r;   // (r: dither in [0, 1): an unbiased mean)
    const uint3 u = (uint3)clamp(floor(q), float3(0.0, 0.0, 0.0), float3(2047.0, 2047.0, 1023.0));
    return u.x | (u.y << 11) | (u.z << 22);
}
void nr_rt_gi_tap(int2 q, float wt, float dp, float tol, uint W, uint H, uint st, inout float ws, inout float3 a, inout float al)
{
    if (q.x < 0 || q.y < 0 || q.x >= (int)W || q.y >= (int)H) return;
    const uint w3 = g_rthp[uint2((uint)q.x * st + 3u, (uint)q.y)];
    if (!(abs(f16tof32(w3 >> 16) - dp) < tol) || (w3 & 0xFC00u) == 0u) return;
    const uint w2 = g_rthp[uint2((uint)q.x * st + 2u, (uint)q.y)];
    ws += wt;
    a += wt * nr_rt_gi_unpack(w2);
    al += wt * (float)((w3 >> 10) & 63u);
}
// (rt14q, $RG_RT_GI_HDBG=1: RTGI.w 512) why a GI receiver pixel has no history: the nearest tap of the previous present's
// image -- green found, blue off the image / behind the old camera, magenta empty (length 0), orange stored eye distance
// above this one's (beyond the tolerance), cyan below
float3 nr_rt_gi_hdbg(float3 wp0)
{
    const float3 wp = RT_mv ? RT_wq : wp0;
    const float4 pc = RTV[0] * wp.x + RTV[1] * wp.y + RTV[2] * wp.z + RTV[3];
    if (!(pc.w > 0.0)) return float3(0.0, 0.0, 160.0);
    const float2 pp = (pc.xy / pc.w - R[11].xy) * RTH.y - 0.5;
    const float dp = length(wp - RTQ.xyz), tol = nr_rt_htol(dp);
    uint W, H;
    const uint st = (uint)max(RTA.z, 1.0);
    g_rthp.GetDimensions(W, H);
    W /= st;
    const int2 q = (int2)floor(pp + 0.5);
    if (q.x < 0 || q.y < 0 || q.x >= (int)W || q.y >= (int)H) return float3(0.0, 0.0, 160.0);
    const uint w3 = g_rthp[uint2((uint)q.x * st + 3u, (uint)q.y)];
    if ((w3 & 0xFC00u) == 0u) return float3(160.0, 0.0, 160.0);
    const float sd = f16tof32(w3 >> 16);
    if (abs(sd - dp) < tol) return float3(0.0, 160.0, 0.0);
    return sd > dp ? float3(200.0, 100.0, 0.0) : float3(0.0, 160.0, 160.0);
}
bool nr_rt_gi_hist(float3 wp0, out float3 m, out float len)
{
    m = float3(0.0, 0.0, 0.0);
    len = 0.0;
    if (RTH.x <= 0.0 || RTQ.w <= 0.0 || RTMV.z > 0.5 || RTA.z < 3.5) return false;
    const float3 wp = RT_mv ? RT_wq : wp0;
    const float4 pc = RTV[0] * wp.x + RTV[1] * wp.y + RTV[2] * wp.z + RTV[3];
    if (!(pc.w > 0.0)) return false;
    const float2 pp = (pc.xy / pc.w - R[11].xy) * RTH.y - 0.5;
    const float dp = length(wp - RTQ.xyz), tol = nr_rt_htol(dp);
    uint W, H;
    const uint st = (uint)max(RTA.z, 1.0);
    g_rthp.GetDimensions(W, H);
    W /= st;
    const int2 c = (int2)floor(pp);
    const float2 f = pp - (float2)c;
    float ws = 0.0, al = 0.0;
    float3 a = float3(0.0, 0.0, 0.0);
    [unroll] for (int j = 0; j <= 1; j++)
        [unroll] for (int i = 0; i <= 1; i++)
            nr_rt_gi_tap(c + int2(i, j), (i ? f.x : 1.0 - f.x) * (j ? f.y : 1.0 - f.y) + 1e-3, dp, tol, W, H, st, ws, a, al);
    if (RTGJ.y > 0.0 && !(RT_mv && ((uint)RTGC.x & 8u) != 0u)) {
        // four spatial taps on a rotated cross (a quarter of the bilinear group's weight each)
        const float an = 2.39996323 * fmod(RTH.z, 64.0);
        // (rt13b, RT_GI_YOUNG bits 4-7) a young history (the bilinear group under 4 presents): reach x (1 + S (1 - len / 4)),
        // a second cross at half the reach turned 45 degrees, every tap at the group's full weight
        const uint ys = ((uint)RTGC.w >> 16) < 16u ? ((uint)RTGC.w >> 4) & 15u : 0u;   // (within 16 presents of a cut)
        const float lb = ws > 1e-4 ? al / ws : 0.0;
        const bool yg = ys != 0u && lb < 3.5 && !RT_mv;
        const float2 e0 = float2(cos(an), sin(an)) * RTGJ.y * (yg ? 1.0 + (float)ys * (1.0 - lb * 0.25) : 1.0);
        const float tw = yg ? 1.0 : 0.25;
        [unroll] for (uint k = 0u; k < 8u; k++) {
            if (k >= 4u && !yg) break;
            const float2 e1 = k < 4u ? e0 : float2(e0.x - e0.y, e0.x + e0.y) * 0.35355339;
            const uint k4 = k & 3u;
            const float2 e = k4 == 0u ? e1 : k4 == 1u ? float2(-e1.y, e1.x) : k4 == 2u ? -e1 : float2(e1.y, -e1.x);
            nr_rt_gi_tap((int2)floor(pp + 0.5 + e), tw, dp, tol, W, H, st, ws, a, al);
        }
    }
    if (ws < 0.05) return false;
    m = a / ws;
    len = al / ws;
    return true;
}
// the bounce ray: rgb the hit's light (0 = a miss), w the sky's share (1 a miss, the far fade of a hit; rtgi2)
// (rtgi2) foliage levers ($RG_RT_GI_CUT, RTGK): the opaque casters' closest hit first and the cut-out cards' candidate loop
// only up to it (split), the first passing cut-out ends the loop (early), an alpha-test budget; solid mode (RTGI.w 32) peels
// RTGK.y layers (a see-through texel traces on behind its hit).  (rtgi2) characters (RTGC.x 1, opaque parts, mask 4) block the
// ray; their hit gives its colour with RTGC.x 2 (material row bit 27: a posed part, its hit faces the ray)
float4 nr_rt_gi_ray(float3 o, float3 d)
{
    const uint bits = (uint)RTGI.w, cb = (uint)RTGK.x;
    RayDesc r;
    r.Origin = o;
    r.Direction = d;
    r.TMin = 0.0;
    r.TMax = RTGI.z;
    const uint mo = ((uint)RTX.x & 1u) | (((uint)RTGC.x & 1u) ? ((uint)RTX.x & 4u) : 0u);
    const uint mk = mo | ((bits & 40u) ? ((uint)RTX.y & 2u) : 0u);
    uint inst = 0u, prim = 0u;
    float2 bc = float2(0.0, 0.0);
    float t = 0.0;
    float3x4 hM = (float3x4)0;
    bool hit = false;
    uint3 hix = uint3(0u, 0u, 0u);   // (rtnext) the hit triangle's indices once checked (hixk): one bounds check per hit
    bool hixk = false;
    if (bits & 32u) {
        // (bit 5) the cut-out cards traced as solid: the closest triangle, then one alpha test there -- a see-through
        // texel ends the ray as a miss (no candidate loop, the foliage's cost; darker where light comes through leaves);
        // (rtgi2) RTGK.y layers: a see-through texel traces on from just behind its hit
        const uint np = (uint)clamp(RTGK.y, 1.0, 8.0);
        [loop] for (uint k = 0u; k < np; k++) {
            RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
            q.TraceRayInline(g_tlas, RAY_FLAG_NONE, mk, r);
            q.Proceed();
            if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) break;
            inst = q.CommittedInstanceID(); prim = q.CommittedPrimitiveIndex(); bc = q.CommittedTriangleBarycentrics(); t = q.CommittedRayT();
            hM = q.CommittedObjectToWorld3x4();
            uint mfl;
            const uint64_t ma = nr_rt_a64(asuint(RTM.x), asuint(RTM.y)) + (uint64_t)inst * 64u;
            if (!nr_rt_row_ok(inst)) break;
            hixk = false;
            if ((vk::RawBufferLoad<uint>(ma + 28u, 4) & 0x1000000u) == 0u || nr_rt_alpha_pass_x(inst, prim, bc, mfl, hix, hixk)) { hit = true; break; }
            if (k + 1u == np) { hit = (cb & 4u) != 0u; break; }
            r.TMin = t * 1.0001 + 0.05;
        }
    } else if (cb & 1u) {
        // (rtgi2) split: the opaque casters' closest hit (no candidates), then the cut-out cards up to it
        {
            RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
            q.TraceRayInline(g_tlas, RAY_FLAG_NONE, mo, r);
            q.Proceed();
            if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
                hit = true;
                inst = q.CommittedInstanceID(); prim = q.CommittedPrimitiveIndex(); bc = q.CommittedTriangleBarycentrics(); t = q.CommittedRayT();
                hM = q.CommittedObjectToWorld3x4();
                r.TMax = t;
            }
        }
        if (bits & 8u) {
            if (RTGK.w > 0.0) r.TMax = min(r.TMax, RTGK.w);   // (the cut-out cards' reach: farther foliage is not searched)
            RayQuery<RAY_FLAG_NONE> q;
            q.TraceRayInline(g_tlas, RAY_FLAG_NONE, (uint)RTX.y & 2u, r);
            uint nt = 0u;
            const uint bud = (uint)RTGK.z;
            while (q.Proceed()) {
                uint mfl;
                if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE) {
                    if (nr_rt_alpha_pass(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics(), mfl)) {
                        q.CommitNonOpaqueTriangleHit();
                        if (cb & 2u) break;
                    }
                    if (bud != 0u && ++nt >= bud) break;
                }
            }
            if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
                hit = true;
                inst = q.CommittedInstanceID(); prim = q.CommittedPrimitiveIndex(); bc = q.CommittedTriangleBarycentrics(); t = q.CommittedRayT();
                hM = q.CommittedObjectToWorld3x4();
            }
        }
    } else {
        RayQuery<RAY_FLAG_NONE> q;
        q.TraceRayInline(g_tlas, RAY_FLAG_NONE, mk, r);
        uint nt = 0u;
        const uint bud = (uint)RTGK.z;
        while (q.Proceed()) {
            uint mfl;
            if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE) {
                if (nr_rt_alpha_pass(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics(), mfl)) {
                    q.CommitNonOpaqueTriangleHit();
                    if (cb & 2u) break;
                }
                if (bud != 0u && ++nt >= bud) break;
            }
        }
        if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
            hit = true;
            inst = q.CommittedInstanceID(); prim = q.CommittedPrimitiveIndex(); bc = q.CommittedTriangleBarycentrics(); t = q.CommittedRayT();
            hM = q.CommittedObjectToWorld3x4();
        }
    }
    if (!hit || !nr_rt_row_ok(inst)) return float4(0.0, 0.0, 0.0, 1.0);
    const uint hfl = vk::RawBufferLoad<uint>(nr_rt_a64(asuint(RTM.x), asuint(RTM.y)) + (uint64_t)inst * 64u + 28u, 4);
    const bool hchr = (hfl & 0x8000000u) != 0u;
    if (hchr && ((uint)RTGC.x & 2u) == 0u) return float4(0.0, 0.0, 0.0, 0.0);   // (a character blocks, gives nothing)
    bool ok;
    uint64_t vb;
    float3 hc = nr_rt_hitcol_x(inst, prim, bc, ok, hix, hixk, vb);
    if (!ok) return float4(0.0, 0.0, 0.0, 0.0);   // (ok: the row is a hit row and its triangle / indices passed the bounds)
    const float3 hp = o + d * t;
    const float fade = smoothstep(0.6 * RTGI.z, RTGI.z, t);
    if (hchr) {
        // (a posed character part: its row's vertex positions are not posed; the hit faces the ray)
        if ((bits & 2u) && dot(RTL.xyz, RTL.xyz) > 0.5 && dot(-d, RTL.xyz) > 0.0) {
            RayDesc rs;
            rs.Origin = hp - d * (RTP.y + RTP.z * length(hp - RTE.xyz));
            rs.Direction = RTL.xyz;
            rs.TMin = 0.0;
            rs.TMax = RTP.x;
            RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> qs;
            qs.TraceRayInline(g_tlas, RAY_FLAG_NONE, (uint)RTX.x & 1u, rs);
            qs.Proceed();
            if (qs.CommittedStatus() == COMMITTED_TRIANGLE_HIT) hc *= RTC.rgb;
        }
        return float4(min(hc, 384.0) * (1.0 - fade), fade);
    }
    if (((bits & 2u) && dot(RTL.xyz, RTL.xyz) > 0.5) || ((bits & 4u) && RTI.z > 0.5)) {
        // the hit's geometric normal: the triangle's object positions (int16 at +0, stride 28) to world (rtnext: the
        // indices nr_rt_hitcol_x checked; rtalpha checked them a second time here)
        float3 p[3];
        [unroll] for (uint k = 0u; k < 3u; k++) {
            const uint64_t a = vb + (uint64_t)hix[k] * 28u;
            const uint w0 = vk::RawBufferLoad<uint>(a, 4), w1 = vk::RawBufferLoad<uint>(a + 4u, 4);
            p[k] = float3((float)((int)(w0 << 16) >> 16), (float)((int)w0 >> 16), (float)((int)(w1 << 16) >> 16));
        }
        const float3x4 M = hM;
        float3 nh = cross(mul(M, float4(p[1] - p[0], 0.0)), mul(M, float4(p[2] - p[0], 0.0)));
        const float nl = length(nh);
        if (nl > 0.0) {
            nh /= nl;
            if (dot(nh, d) > 0.0) nh = -nh;
            const float3 ho = hp + nh * (RTP.y + RTP.z * length(hp - RTE.xyz));
            const float3 L = RTL.xyz;
            if ((bits & 2u) && dot(L, L) > 0.5 && dot(nh, L) > 0.0) {
                RayDesc rs;
                rs.Origin = ho;
                rs.Direction = L;
                rs.TMin = 0.0;
                rs.TMax = RTP.x;
                RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> qs;
                qs.TraceRayInline(g_tlas, RAY_FLAG_NONE, (uint)RTX.x & 1u, rs);
                qs.Proceed();
                if (qs.CommittedStatus() == COMMITTED_TRIANGLE_HIT) hc *= RTC.rgb;
            }
            if ((bits & 4u) && RTI.z > 0.5) {
                const uint64_t base = nr_rt_a64(asuint(RTI.x), asuint(RTI.y));
                const uint cnt = (uint)RTI.z;
                float3 e = float3(0.0, 0.0, 0.0);
                [loop] for (uint i = 0u; i < cnt; i++)
                    e += nr_rt_emi_one(vk::RawBufferLoad<float4>(base + (uint64_t)i * 32u, 16), vk::RawBufferLoad<float4>(base + (uint64_t)i * 32u + 16u, 16), hp, nh);
                const float ys = dot(e, float3(0.299, 0.587, 0.114));
                hc += hc * (e * (160.0 / (160.0 + ys))) / 128.0;
            }
        }
    }
    return float4(min(hc, 384.0) * (1.0 - fade), fade);
}
// (rtnext) half-resolution GI ($RG_RT_GI_HR, RTGI.w bit 6): the map receivers no longer trace the bounce: the tracer lane of
// each 2 x 2 quad (the one that would trace, rotating per present) leaves its position and normal as the cell's request
// (g_gireq), a compute pass after the present (CS_rtgi, nr_vulkan.cpp rt_gi_hr_pass) traces one ray per requested cell
// against the newest TLAS, and the next present's receivers take the sample at their reprojected position from the 2 x 2
// cells around it, each weighted by bilinear x eye distance x normal agreement (the depth / normal-aware upsample), into the
// pixel's own history as before.  No sample there (a disocclusion, a first present): the pixel traces itself.  Moving
// receivers (characters with motion vectors) keep the inline ray
float2 nr_rt_oct(float3 n)
{
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    float2 e = n.xy;
    if (n.z < 0.0) e = (1.0 - abs(e.yx)) * float2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
    return e * 0.5 + 0.5;
}
float3 nr_rt_unoct(float2 e)
{
    e = e * 2.0 - 1.0;
    float3 n = float3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}
bool nr_rt_gi_hrs(float3 wp, float3 n, bool relaxed, out float3 rgb, out float wsky)
{
    rgb = float3(0.0, 0.0, 0.0);
    wsky = 0.0;
    if (RTH.x <= 0.0 || RTQ.w <= 0.0) return false;
    const float4 pc = RTV[0] * wp.x + RTV[1] * wp.y + RTV[2] * wp.z + RTV[3];
    if (!(pc.w > 0.0)) return false;
    const float2 pp = (pc.xy / pc.w - R[11].xy) * RTH.y - 0.5;   // (internal pixels of the previous present, centres at integers)
    const float dp = length(wp - RTQ.xyz), tol = dp * 0.02 + 2.0;
    const uint pz = ((uint)RTH.z + 1023u) % 1024u;                // the previous present (its requests' samples)
    const uint qp = (pz + 2u) & 3u;                              // its tracer lane: a cell's sample sits at 2 c + (qp & 1, qp >> 1)
    uint W, H;
    g_gismp.GetDimensions(W, H);
    W /= 3u;
    const float2 cp = (pp - float2((float)(qp & 1u), (float)(qp >> 1u))) * 0.5;
    const int2 c = (int2)floor(cp);
    const float2 f = cp - (float2)c;
    float ws = 0.0;
    [unroll] for (int j = 0; j <= 1; j++)
        [unroll] for (int i = 0; i <= 1; i++) {
            const int2 q = c + int2(i, j);
            if (q.x < 0 || q.y < 0 || q.x >= (int)W || q.y >= (int)H) continue;
            const uint w1 = g_gismp[uint2((uint)q.x * 3u + 1u, (uint)q.y)];
            const uint w2 = g_gismp[uint2((uint)q.x * 3u + 2u, (uint)q.y)];
            if ((w1 & 0x100u) == 0u || (w2 & 1023u) != pz) continue;
            const float3 nn = nr_rt_unoct(float2((float)((w2 >> 10) & 2047u), (float)(w2 >> 21)) * (1.0 / 2047.0));
            const float nd = dot(nn, n);
            // (relaxed: a pixel without its own sample or history takes its neighbours' for this present: 4 x the depth tolerance, any normal)
            if (!(abs(f16tof32(w1 >> 16) - dp) < (relaxed ? 4.0 * tol : tol)) || (!relaxed && nd < 0.8)) continue;
            const float wt = ((i ? f.x : 1.0 - f.x) * (j ? f.y : 1.0 - f.y) + 1e-3) * (relaxed ? 1.0 : nd - 0.79);
            ws += wt;
            rgb += wt * nr_rt_gi_unpack(g_gismp[uint2((uint)q.x * 3u, (uint)q.y)]);
            wsky += wt * (float)(w1 & 255u) * (1.0 / 255.0);
        }
    if (ws < 0.02) return false;
    rgb /= ws;
    wsky /= ws;
    return true;
}
float3 nr_rt_gi(float3 wp, float3 gn, float2 px)
{
    const float ln = length(gn);
    const bool ngood = ln > 0.0;
    float3 n = ngood ? gn / ln : float3(0.0, 1.0, 0.0);
    const float3 v = RTE.xyz - wp;
    const float dv = length(v);
    if (dot(n, v) < 0.0) n = -n;
    // a character part takes the bounce only with motion vectors (its history follows it, rt9)
    const bool on = ngood && (RTX.z > 7.5 || RT_mv);
    float u1, u2;
    if (RT_mv) {
        u1 = nr_rt_mvrand(px, 5u, 0.6180340);
        u2 = nr_rt_mvrand(px, 6u, 0.7548777);
    } else {
        const float2 fq = floor(px) + 11.17 * fmod(RTH.z, 64.0);
        u1 = frac(52.9829189 * frac(dot(fq + float2(29.0, 5.0), float2(0.06711056, 0.00583715))));
        u2 = frac(52.9829189 * frac(dot(fq + float2(3.0, 41.0), float2(0.06711056, 0.00583715))));
        // (rtgi2, RTGK.x bit 3) the two interleaved-gradient values of a pixel are linear in each other (the same
        // gradient at a fixed offset): the (z, azimuth) pairs cover the hemisphere unevenly and the one-ray bounce read
        // +0.007 brighter than a converged one on the jungle floor (out/rtgi2/charpat/etable.txt r1h1); the azimuth
        // from the per-pixel white noise (golden-ratio stepped per present) instead; bit 4: both from it
        if ((uint)RTGK.x & 8u) u2 = nr_rt_mvrand(px, 6u, 0.7548777);
        if ((uint)RTGK.x & 16u) u1 = nr_rt_mvrand(px, 5u, 0.6180340);
    }
    const float z = 2.0 * u1 - 1.0, ph = 6.2831853 * u2, rr = sqrt(max(1.0 - z * z, 0.0));
    const float3 d = normalize(n + float3(rr * cos(ph), rr * sin(ph), z) * 0.999);
    const bool quad = ((uint)RTGI.w & 1u) != 0u;
    const uint ql = ((uint)px.x & 1u) + 2u * ((uint)px.y & 1u), qt = ((uint)RTH.z + 2u) & 3u;
    // the history first: (RTGI.w bit 4, half rate) in every other 8 x 8 tile (alternating per present) a pixel whose
    // history has settled (4 presents or more; not a moving receiver) keeps it and traces nothing
    float3 hm;
    float hl;
    const bool hok = on && nr_rt_gi_hist(wp, hm, hl);
    const uint2 pq = (uint2)px;
    const bool reuse = ((uint)RTGI.w & 16u) != 0u && hok && hl >= 4.0 && !RT_mv && (((pq.x >> 3u) + (pq.y >> 3u) + (uint)RTH.z) & 1u) != 0u;
    const bool want = on && !reuse;
    bool self = want;
    // (rt13b, $RG_RT_GI_YOUNG) a young history: none, or under 4 presents (a camera cut, a disocclusion)
    // (only within the window after a camera cut, RTGC.w bits 10-15 = presents since it, host rt_cut_test: in steady play
    // the pixels without a history are mostly fragments the depth test drops afterwards -- treating them costs ~1 ms at 3x)
    const uint yb = (uint)RTGC.w & 0xFFFFu, ysc = (uint)RTGC.w >> 16;
    const float hle = hok ? hl : 0.0;
    // (bit 9: the wave filter fades out over 16 presents, else 4; (rt13c) bit 10: the history's longest length RTGJ.z, so a
    // pixel leaves the window with the weight it would have had anyway -- no step)
    const float ywin = (yb & (1024u | 8192u)) != 0u ? clamp(RTGJ.z, 1.0, 62.0) : (yb & 512u) != 0u ? 16.0 : 4.0;
    const bool young = yb != 0u && want && hle < ywin - 0.5 && (float)ysc < ywin && !RT_mv;
    // (rt14q, RT_GI_YOUNG 8192) steady play: a disoccluded pixel (young history, no cut) takes only the a-trous pass's weight
    // ramp below (the pass runs every present) -- no extra rays, so the fragments the depth test drops cost nothing
    const bool youngs = (yb & 8192u) != 0u && want && hle < ywin - 0.5 && !RT_mv;
    const bool young4 = young && hle < 3.5;   // (the extra rays: the first 4 presents)
    // (rtnext) half resolution: the deferred pass's sample (none: trace here), and this quad's request for the next one
    const bool hr = ((uint)RTGI.w & 64u) != 0u && !RT_mv;
    float3 hsr = float3(0.0, 0.0, 0.0);
    float hsw = 0.0;
    bool hs = hr && want && nr_rt_gi_hrs(wp, n, false, hsr, hsw);
    if (hr && on && ql == qt) {
        uint GW, GH;
        g_gireq.GetDimensions(GW, GH);
        const uint2 cq = (uint2)px >> 1u;
        if (cq.x * 4u + 3u < GW && cq.y < GH) {
            // (the receiver's own eye distance: the pass's rows are another receiver's, whose camera may be another context's)
            const uint2 e = (uint2)floor(saturate(nr_rt_oct(n)) * 255.0 + 0.5);
            // (rt14q, RTGI.w 1024) the nearest fragment's request wins: the receivers write their depth (no early depth
            // test), so a hidden surface drawn after the visible one overwrote its request and the visible one found no
            // sample of its own (no bounce at all on such walls with half resolution: the Salgin cut-scene, golden 9,108)
            const uint o3 = ((uint)RTGI.w & 1024u) != 0u ? g_gireq[uint2(cq.x * 4u + 3u, cq.y)] : 0u;
            if (o3 == 0u || !(f16tof32(o3 >> 16) < dv - nr_rt_htol(dv))) {
                g_gireq[uint2(cq.x * 4u, cq.y)] = asuint(wp.x);
                g_gireq[uint2(cq.x * 4u + 1u, cq.y)] = asuint(wp.y);
                g_gireq[uint2(cq.x * 4u + 2u, cq.y)] = asuint(wp.z);
                g_gireq[uint2(cq.x * 4u + 3u, cq.y)] = (f32tof16(max(dv, 1e-3)) << 16) | e.x | (e.y << 8);
            }
        }
    }
    // no sample: a pixel with a history keeps it this present (as the half-rate reuse); one without takes its neighbour cells'
    // samples (relaxed: no depth / normal test) or, with RTGI.w 128 ($RG_RT_GI_HR=2), traces itself (a quad shares the ray).  A
    // fragment that finds neither is mostly one the depth test will drop (no early depth: the shader writes its depth), so
    // tracing for it costs the whole bounce again (Juraika 3x: 8.0 vs 5.5 ms) for nothing on screen
    const bool hkeep = hr && want && !hs && hok;
    if (hr && want && !hs && !hok && ((uint)RTGI.w & 128u) == 0u) hs = nr_rt_gi_hrs(wp, n, true, hsr, hsw);
    // (the pixels that trace here share a ray per quad as below: in half-resolution mode only those without sample or history)
    const bool need = hr ? want && !hs && !hkeep && ((uint)RTGI.w & 128u) != 0u : want;
    self = need;
    if (quad) {
        const bool tw = QuadReadLaneAt(need, qt);
        const float3 wt = QuadReadLaneAt(wp, qt), nt = QuadReadLaneAt(n, qt), dw = wp - wt;
        const float tl = 0.004 * dv + 0.5;
        self = need && (ql == qt || !tw || dot(dw, dw) > tl * tl || dot(nt, n) < 0.9 || (young && hle < 1.5 && (yb & 1u) != 0u));
    }
    float3 s = float3(0.0, 0.0, 0.0);
    if (self) {
        const float3 o = wp + n * (RTP.y + RTP.z * dv);
        // (rtgi2) the sky on a miss / the far fade of a hit: RTGS.rgb + RTGS.w x the GS fog colour (zero indoors: host)
        const uint fc = PS_FOGCOL;
        const float3 sky = RTGS.rgb + RTGS.w * float3(fc & 255u, (fc >> 8) & 255u, (fc >> 16) & 255u);
        const float4 h0 = nr_rt_gi_ray(o, d);
        s = h0.rgb + sky * h0.w;
        // (measurement: more rays, R2 steps from the pixel's sample; rtgi2: RTGC.z rays on a moving receiver)
        uint nk = (uint)clamp(RT_mv && RTGC.z > 0.0 ? RTGC.z : RTGJ.w, 1.0, 64.0);
        if (young4) nk = max(nk, 1u + ((yb >> 1) & 7u) / (uint)(hle + 1.0));   // (rt13b) young: 1 + K / (length + 1) rays
        [loop] for (uint k = 1u; k < nk; k++) {
            const float v1 = frac(u1 + 0.7548777 * (float)k), v2 = frac(u2 + 0.5698403 * (float)k);
            const float z2 = 2.0 * v1 - 1.0, ph2 = 6.2831853 * v2, rr2 = sqrt(max(1.0 - z2 * z2, 0.0));
            const float4 hk = nr_rt_gi_ray(o, normalize(n + float3(rr2 * cos(ph2), rr2 * sin(ph2), z2) * 0.999));
            s += hk.rgb + sky * hk.w;
        }
        s /= (float)nk;
    }
    if (hs) {
        const uint fc = PS_FOGCOL;
        s = hsr + (RTGS.rgb + RTGS.w * float3(fc & 255u, (fc >> 8) & 255u, (fc >> 16) & 255u)) * hsw;
    }
    float3 smn = s, smx = s;   // (rtgi2) the quad's current samples' range (a moving receiver's history clamp)
    if (quad) {
        const float3 sq = QuadReadLaneAt(s, qt);
        if (need && !self) s = sq;
        if ((yb & 1u) != 0u) {
            // (rt13b) young pixels traced their own rays: the mean over the quad's pixels that did too, on the same surface
            const float tl = 0.004 * dv + 0.5;
            float3 sm = s;
            float cn = 1.0;
            const uint yo = young && hle < 1.5 && self ? 1u : 0u;
            [unroll] for (uint k = 0u; k < 3u; k++) {
                const float3 so = k == 0u ? QuadReadAcrossX(s) : k == 1u ? QuadReadAcrossY(s) : QuadReadAcrossDiagonal(s);
                const float3 po = k == 0u ? QuadReadAcrossX(wp) : k == 1u ? QuadReadAcrossY(wp) : QuadReadAcrossDiagonal(wp);
                const float3 no = k == 0u ? QuadReadAcrossX(n) : k == 1u ? QuadReadAcrossY(n) : QuadReadAcrossDiagonal(n);
                const uint oo = k == 0u ? QuadReadAcrossX(yo) : k == 1u ? QuadReadAcrossY(yo) : QuadReadAcrossDiagonal(yo);
                const float3 dw = po - wp;
                if (oo != 0u && dot(dw, dw) <= tl * tl && dot(no, n) >= 0.9) { sm += so; cn += 1.0; }
            }
            if (yo != 0u && (yb & 1024u) == 0u) s = sm / cn;   // (rt13c: with the a-trous pass each pixel keeps its own ray -- a quad mean is a 2 x 2 block)
        }
    }
    if ((yb & 256u) != 0u && WaveActiveAnyTrue(young)) {
        // (rt13b) the wave's young pixels on this surface (the wave is a compact block of quads of this draw): weight
        // (1 - d^2 / R^2) x normal agreement, R = 4 x the quad's same-surface reach; a spatial filter at no ray cost
        const float rr = 4.0 * (0.004 * dv + 0.5), r2 = rr * rr;
        const bool yw = young;
        float3 sw = float3(0.0, 0.0, 0.0);
        float ww = 0.0;
        // (only the young lanes are visited: a wave-uniform ballot, lowest set bit first -- a steady wave with a few
        // disoccluded pixels pays for those few)
        const uint4 bm = WaveActiveBallot(yw);
        [unroll] for (uint h = 0u; h < 2u; h++) {
          uint mk = h == 0u ? bm.x : bm.y;
          [loop] while (mk != 0u) {
            const uint l = firstbitlow(mk) + 32u * h;
            mk &= mk - 1u;
            const float3 pl = WaveReadLaneAt(wp, l), nl3 = WaveReadLaneAt(n, l), sl = WaveReadLaneAt(s, l);
            const float3 dw = pl - wp;
            const float d2 = dot(dw, dw), nd = dot(nl3, n);
            if (d2 < r2 && nd > 0.9) {
                const float w = (1.0 - d2 / r2) * (nd - 0.9) * 10.0;
                sw += w * sl;
                ww += w;
            }
          }
        }
        // (faded by the history's length: 1 with none, 0 at the window's end -- no step when a pixel leaves it)
        if (yw && ww > 1e-3) s = lerp(s, sw / ww, saturate(1.0 - hle / ywin));
    }
    if (quad) {
    } else if (hr) {
    } else {
        // every pixel traced: the mean over the quad's pixels on the same surface (four directions)
        const float tl = 0.004 * dv + 0.5;
        float3 sm = s;
        float cn = 1.0;
        [unroll] for (uint k = 0u; k < 3u; k++) {
            const float3 so = k == 0u ? QuadReadAcrossX(s) : k == 1u ? QuadReadAcrossY(s) : QuadReadAcrossDiagonal(s);
            const float3 po = k == 0u ? QuadReadAcrossX(wp) : k == 1u ? QuadReadAcrossY(wp) : QuadReadAcrossDiagonal(wp);
            const float3 no = k == 0u ? QuadReadAcrossX(n) : k == 1u ? QuadReadAcrossY(n) : QuadReadAcrossDiagonal(n);
            const uint oo = k == 0u ? QuadReadAcrossX(want ? 1u : 0u) : k == 1u ? QuadReadAcrossY(want ? 1u : 0u) : QuadReadAcrossDiagonal(want ? 1u : 0u);
            const float3 dw = po - wp;
            if (oo != 0u && dot(dw, dw) <= tl * tl && dot(no, n) >= 0.9) { sm += so; cn += 1.0; smn = min(smn, so); smx = max(smx, so); }
        }
        if (want) s = sm / cn;
    }
    if (RT_mv && ((uint)RTGC.x & 4u) != 0u && hok) hm = clamp(hm, smn - RTGC.y, smx + RTGC.y);
    if (!on) return float3(0.0, 0.0, 0.0);
    if ((uint)RTGI.w & 256u) return hs ? float3(0.0, 96.0, 0.0) : hkeep ? float3(96.0, 96.0, 0.0) : self ? float3(96.0, 0.0, 0.0) : float3(0.0, 0.0, 96.0);   // ($RG_RT_GI_HRDBG: green a sample, yellow the history kept, red traced here, blue neither)
    float3 m = s;
    float len = 1.0;
    if (reuse || hkeep) {
        m = hm;
        len = hl;
    } else if (hok) {
        // (new sample weight: 1 / length, at least 1 / the longest length -- RTGJ.z 1: no history, the reference --
        // and a moving receiver's least weight RTN.w)
        // (rt13c, RT_GI_YOUNG 1024) a young pixel after a cut: its history is the a-trous pass's -- the new (quad-shared,
        // blocky) sample at a quarter of its weight, ramped back (quadratically) to the full weight over the window (a 16-present
        // window with a step at its end showed as grain coming back: hf 0.48 -> 0.57, block2 1.07 -> 1.23 at 9,140)
        const float yr = saturate(hle / ywin);
        const float wn = ((young && (yb & 1024u) != 0u) || youngs ? 0.25 + 0.75 * yr * yr : 1.0) / (hl + 1.0);
        m = lerp(hm, s, max(max(wn, 1.0 / max(RTGJ.z, 1.0)), RT_mv ? RTN.w : 0.0));
        len = min(hl + 1.0, RTGJ.z);
    }
    uint W, H;
    const uint st = (uint)max(RTA.z, 1.0);
    g_rth.GetDimensions(W, H);
    const uint2 pxi = (uint2)px;
    if (st >= 4u && pxi.x * st + 3u < W && pxi.y < H && !((uint)RTH.w & 4u)) {
        const float3 r3 = float3(nr_rt_hash(pxi, (uint)RTH.z * 3u + 7u), nr_rt_hash(pxi, (uint)RTH.z * 3u + 8u), nr_rt_hash(pxi, (uint)RTH.z * 3u + 9u));
        // (rt14q, RTGI.w 1024) the nearest fragment of this present keeps the pixel's history: word 3 bits 0-9 = the present
        // that wrote it; a fragment farther than this present's writer (a hidden surface drawn later -- the receivers run
        // without an early depth test) leaves it.  Before: such walls' history was reset every present -- raw one-ray
        // samples for ever (speckle, flicker) and, with half resolution, no bounce
        const uint pn = (uint)RTH.z & 1023u;
        const float de = length(wp - RTE.xyz);
        bool wr = true;
        if ((uint)RTGI.w & 1024u) {
            const uint o3 = g_rth[uint2(pxi.x * st + 3u, pxi.y)];
            wr = (o3 & 1023u) != pn || (o3 & 0xFC00u) == 0u || !(f16tof32(o3 >> 16) < de - nr_rt_htol(de));
        }
        if (wr) {
            g_rth[uint2(pxi.x * st + 2u, pxi.y)] = nr_rt_gi_pack(m, r3);
            g_rth[uint2(pxi.x * st + 3u, pxi.y)] = ((uint)len << 10) | (f32tof16(de) << 16) | (((uint)RTGI.w & 1024u) != 0u ? pn : 0u);
        }
    }
    if ((uint)RTGI.w & 512u) return nr_rt_gi_hdbg(wp);   // (rt14q, $RG_RT_GI_HDBG=1; after the history's write)
    if (young && !hok && (yb & 2048u) != 0u) return float3(0.0, 0.0, 0.0);   // (rt13c) the cut's present: fade in from the next
    return m;
}
// (rtnext) the half-resolution GI pass (one thread per 2 x 2 cell, nr_vulkan.cpp rt_gi_hr_pass after a present's receivers,
// with the rows of one of its map receivers): the cell's request traced as its tracer lane would have (the same direction),
// the sample written for the next present (no request: none), the request cleared
// (rt13c) one a-trous iteration over the GI history after a camera cut (nr_vulkan.cpp rt_gi_atrous, presents 0-15 after it):
// g_rthp (u8) the source history, g_rth (u7) the destination; RTGC.w the step (pixels), RTGC.z the window (the history's
// longest length, presents), RTA.z the words per pixel, RTH.z the present.  A pixel whose history is under the window takes the 5 x 5 B-spline mean of its neighbours at the step, each
// weighted by eye-distance match (the history's own tolerance) and bounce-luminance similarity (edge-stopping), blended in by
// 1 - length / window; other pixels pass through (only the bounce words are written)
[numthreads(8, 8, 1)]
void CS_rtgif(uint3 id : SV_DispatchThreadID)
{
    uint W, H;
    g_rthp.GetDimensions(W, H);
    const uint st = (uint)max(RTA.z, 1.0);
    W /= st;
    if (id.x >= W || id.y >= H || st < 4u) return;
    const uint2 b = uint2(id.x * st, id.y);
    const uint c2 = g_rthp[b + uint2(2u, 0u)], c3 = g_rthp[b + uint2(3u, 0u)];
    g_rth[b + uint2(3u, 0u)] = c3;
    const float len = (float)((c3 >> 10) & 63u), yw = max(RTGC.z, 1.0);
    if ((c3 & 0xFC00u) == 0u || len >= yw - 0.5) { g_rth[b + uint2(2u, 0u)] = c2; return; }
    const float ed = f16tof32(c3 >> 16), tol = ed * 0.02 + 2.0;
    const float3 cc = nr_rt_gi_unpack(c2);
    const float lc = dot(cc, float3(0.299, 0.587, 0.114));
    const int stp = (int)max(RTGC.w, 1.0);
    float3 a = float3(0.0, 0.0, 0.0);
    float ws = 0.0;
    [unroll] for (int j = -2; j <= 2; j++)
        [unroll] for (int i = -2; i <= 2; i++) {
            const int2 q = int2((int)id.x + i * stp, (int)id.y + j * stp);
            if (q.x < 0 || q.y < 0 || q.x >= (int)W || q.y >= (int)H) continue;
            const uint2 qb = uint2((uint)q.x * st, (uint)q.y);
            const uint q3 = g_rthp[qb + uint2(3u, 0u)];
            if ((q3 & 0xFC00u) == 0u) continue;
            const float dd = abs(f16tof32(q3 >> 16) - ed);
            if (!(dd < tol)) continue;
            const float3 qc = nr_rt_gi_unpack(g_rthp[qb + uint2(2u, 0u)]);
            const float lq = dot(qc, float3(0.299, 0.587, 0.114));
            // (luminance edge-stopping relaxed while the history is short: its own value is noise then)
            const float sl = 4.0 + (0.5 + 2.0 * (1.0 - len / yw)) * max(lc, lq);
            const float ki = abs(i) == 0 ? 0.375 : abs(i) == 1 ? 0.25 : 0.0625;
            const float kj = abs(j) == 0 ? 0.375 : abs(j) == 1 ? 0.25 : 0.0625;
            const float w = ki * kj * (1.0 - dd / tol) * exp(-abs(lq - lc) / sl);
            a += w * qc;
            ws += w;
        }
    const float3 f = ws > 1e-4 ? a / ws : cc;
    const float3 o = lerp(cc, f, saturate(1.0 - len / yw));
    const uint hk = (uint)RTH.z * 5u + (uint)stp;
    const float3 r3 = float3(nr_rt_hash(id.xy, hk + 17u), nr_rt_hash(id.xy, hk + 18u), nr_rt_hash(id.xy, hk + 19u));
    g_rth[b + uint2(2u, 0u)] = nr_rt_gi_pack(o, r3);
}
[numthreads(8, 8, 1)]
void CS_rtgi(uint3 id : SV_DispatchThreadID)
{
    uint W, H, SW, SH;
    g_gireq.GetDimensions(W, H);
    g_gismp.GetDimensions(SW, SH);
    W /= 4u;
    SW /= 3u;
    if (id.x >= W || id.y >= H || id.x >= SW || id.y >= SH) return;
    const uint2 b = uint2(id.x * 4u, id.y), sb = uint2(id.x * 3u, id.y);
    const uint q3 = g_gireq[b + uint2(3u, 0u)];
    if (q3 == 0u) { g_gismp[sb + uint2(1u, 0u)] = 0u; return; }
    g_gireq[b + uint2(3u, 0u)] = 0u;
    const float3 wp = asfloat(uint3(g_gireq[b], g_gireq[b + uint2(1u, 0u)], g_gireq[b + uint2(2u, 0u)]));
    const float3 n = nr_rt_unoct(float2((float)(q3 & 255u), (float)((q3 >> 8) & 255u)) * (1.0 / 255.0));
    const uint qt = ((uint)RTH.z + 2u) & 3u;
    const float2 px = float2(id.xy * 2u + uint2(qt & 1u, qt >> 1u)) + 0.5;
    const float2 fq = floor(px) + 11.17 * fmod(RTH.z, 64.0);
    float u1 = frac(52.9829189 * frac(dot(fq + float2(29.0, 5.0), float2(0.06711056, 0.00583715))));
    float u2 = frac(52.9829189 * frac(dot(fq + float2(3.0, 41.0), float2(0.06711056, 0.00583715))));
    if ((uint)RTGK.x & 8u) u2 = nr_rt_mvrand(px, 6u, 0.7548777);
    if ((uint)RTGK.x & 16u) u1 = nr_rt_mvrand(px, 5u, 0.6180340);
    const float z = 2.0 * u1 - 1.0, ph = 6.2831853 * u2, rr = sqrt(max(1.0 - z * z, 0.0));
    const float3 d = normalize(n + float3(rr * cos(ph), rr * sin(ph), z) * 0.999);
    const float dv = f16tof32(q3 >> 16);
    const float4 h = nr_rt_gi_ray(wp + n * (RTP.y + RTP.z * dv), d);
    const float3 r3 = float3(nr_rt_hash(id.xy, (uint)RTH.z * 3u + 17u), nr_rt_hash(id.xy, (uint)RTH.z * 3u + 18u), nr_rt_hash(id.xy, (uint)RTH.z * 3u + 19u));
    const uint2 e = (uint2)floor(saturate(nr_rt_oct(n)) * 2047.0 + 0.5);
    g_gismp[sb] = nr_rt_gi_pack(h.rgb, r3);
    g_gismp[sb + uint2(1u, 0u)] = (f32tof16(dv) << 16) | 0x100u | (uint)floor(saturate(h.w) * 255.0 + 0.5);
    g_gismp[sb + uint2(2u, 0u)] = ((uint)RTH.z & 1023u) | (e.x << 10) | (e.y << 21);
}
#endif

// (lane imovd 2026-11-26) lean immediate variants (nr_d3d11.cpp RG_NR_IMLEAN): PS_nr compiled for immediate
// primitives only (VARIANT has NRV_IM, VS_im's nearf 0 / nearl 1) with the PS_FLAGS bits NR_IMOFF forced to 0, so
// the texture paths those bits select are compiled away (PF_TME: no texture; PF_BOX, PF_NATTAP / PF_SUBPH,
// PF_GSLIN, ...).  The arithmetic of the paths kept is the same code; the backend picks a variant only when the
// draw's flags have none of its NR_IMOFF bits, so the output is the same.
#if defined(NR_IMOFF)
#define NR_LEAN_OFF ((uint)(NR_IMOFF))
#else
#define NR_LEAN_OFF 0u
#endif
#if defined(NR_IMOFF)
#define NR_IS_IM true
#define NR_NEARL 1.0
#define NR_NEARF 0.0
#else
#define NR_IS_IM ((VARIANT & NRV_IM) != 0u)
#define NR_NEARL i.nearl
#define NR_NEARF i.nearf
#endif
#ifdef NR_RTEZ
[earlydepthstencil]   // (rtperf) $RG_RT_ZPRE's shading pass (depth EQUAL, no write: only the fragment the depth-only pass kept)
#endif
PSOut PS_nr(VSOut i)
{
    PSOut o;
#ifdef NR_RT
    float3 rt_gn = cross(ddx(i.wp), ddy(i.wp));   // (before any discard: derivatives of the whole quad)
    float3 rt_alb = float3(128.0, 128.0, 128.0);    // (rt8) the texel the emissive light multiplies
#endif
#ifndef NR_ZNODISCARD   // (lane zcull) measurement variant PS_nr_zen: no discard at all (not exact)
    if (NR_NEARL < 0.0) discard;
#endif
    uint fl = PS_FLAGS & ~NR_LEAN_OFF, at = PS_ATEST;
    float4 vc = NR_NEARF > 0.0 ? i.colp : i.col;  // 0..255 (GS units, alpha 0x80 = 1.0)
    float4 c = vc;
    if (fl & PF_TME) {
        float3 stq = i.stq;
        if (fl & PF_SNAP) {
            // the GS evaluates a sprite's texture coordinates once per (native)
            // pixel: every sub-sample takes the value at the pixel's centre
            float sc = R[22].y;
            float2 c = (floor(i.pos.xy / sc) + 0.5) * sc;
            if (R[22].w != 0.0) c.x = i.pos.x;   // squeezed 2D (gpu_set_im_xfree): Y only
            if (R[22].w >= 2.0) c.y = i.pos.y;   // UI-scaled 2D: neither
            stq += ddx(i.stq) * (c.x - i.pos.x) + ddy(i.stq) * (c.y - i.pos.y);
        }
        float2 tuv = NR_IS_IM ? stq.xy / (stq.z != 0.0 ? stq.z : 1e-30)
                   : (VARIANT & NRV_REFRACT) ? i.uvs : i.uv;
        if (NR_IS_IM) tuv *= R[12].xy;      // GS-normalised -> the sampled texture (a live target: its size)
        float4 t;
        if ((fl & PF_FOCLP) && (fl & PF_BOX)) {
            // (ptbugs3) the event focus blur's composite at an internal scale > 1: the frame under it
            // softened to the PS2's resolution where the pass marked it (frame alpha > 0): a box of
            // R[22].z target pixels centred on the pixel, a grid of at most 12 x 12 bilinear taps
            uint W, H;
            g_tex.GetDimensions(W, H);
            float2 q = i.pos.xy;
            int2 pc = clamp((int2)floor(q), int2(0, 0), int2((int)W - 1, (int)H - 1));
            t = nr_expand(round(g_tex.Load(int3(pc, 0)) * 255.0), fl);
            if (t.a > 0.0) {
                float fw = max(R[22].z, 1.0);
                int nt = (int)min(ceil(fw), 12.0);
                float st = fw / (float)nt;
                float2 lo = q - 0.5 * fw;
                float3 cs = 0.0;
                [loop] for (int y = 0; y < nt; y++) {
                    [loop] for (int x = 0; x < nt; x++) {
                        float2 pp = lo + (float2((float)x, (float)y) + 0.5) * st;
                        cs += nr_expand(round(g_tex.SampleLevel(g_smp, pp / float2((float)W, (float)H), 0) * 255.0), fl).rgb;
                    }
                }
                t.rgb = floor(cs / (float)(nt * nt) + 0.5);
            }
        } else if ((fl & PF_BOX) && R[22].z != 0.0) {
            // a twin draw (nr_dev.cpp gpu_set_im_hires: depth of field at the internal resolution):
            // the footprint of R[22].z x R[13].w of this pixel (a box as wide as the work buffer's own
            // pixels), centred on it, by a grid of at most 12 x 12 bilinear taps; colour and alpha
            // averaged as below
            uint W, H;
            g_tex.GetDimensions(W, H);
            float2 q = i.stq.xy / (i.stq.z != 0.0 ? i.stq.z : 1e-30) * R[12].xy * float2((float)W, (float)H);
            // (R[13].w < 0: colour and alpha averaged apart, the GS's minifying taps' way: the bloom's
            // bright pass Cs * As of the averages, the PS2's strength; else alpha colour-weighted)
            float2 fw = max(float2(abs(ddx(q.x)) + abs(ddy(q.x)), abs(ddx(q.y)) + abs(ddy(q.y))) * float2(abs(R[22].z), abs(R[13].w)), 1.0);
            // (p6left: R[22].z < 0: bilinear taps up to 2 texels apart, a quarter of the taps: the soft shadow's read)
            int2 nt = (int2)min(ceil(R[22].z < 0.0 ? 0.5 * fw : fw), 12.0);
            float2 st = fw / (float2)nt, lo = q - 0.5 * fw;
            float3 cs = 0.0, ca = 0.0;
            float wa = 0.0;
            [loop] for (int y = 0; y < nt.y; y++) {
                [loop] for (int x = 0; x < nt.x; x++) {
                    float2 pp = lo + (float2((float)x, (float)y) + 0.5) * st;
                    float4 tx = nr_expand(round(g_tex.SampleLevel(g_smp, pp / float2((float)W, (float)H), 0) * 255.0), fl);
                    cs += tx.rgb;
                    ca += tx.rgb * tx.a;
                    wa += tx.a;
                }
            }
            float nn = (float)(nt.x * nt.y), sc_ = cs.r + cs.g + cs.b;
            t.rgb = floor(cs / nn + 0.5);
            t.a = floor((sc_ > 0.0 && R[13].w > 0.0 ? (ca.r + ca.g + ca.b) / sc_ : wa / nn) + 0.5);
        } else if (fl & PF_BOX) {
            // every internal-resolution texel under the pixel's footprint, weighted by its covered
            // area (the effect's reduced buffer filled from the full-resolution frame; nr_sfx.c)
            uint W, H;
            g_tex.GetDimensions(W, H);
            float2 q = i.stq.xy / (i.stq.z != 0.0 ? i.stq.z : 1e-30) * R[12].xy * float2((float)W, (float)H);
            float2 fw = clamp(float2(abs(ddx(q.x)) + abs(ddy(q.x)), abs(ddx(q.y)) + abs(ddy(q.y))), 1.0, 8.0);
            float2 lo = q - 0.5 * fw, hi = q + 0.5 * fw;
            int2 a = (int2)floor(lo), b = (int2)ceil(hi) - 1;
            int2 wm = int2((int)W - 1, (int)H - 1);
            // colour = the plain average; alpha = the colour-weighted average of alpha, so that both
            // c and c * a (what the passes use next: the glare's bright pass is Cs * As - k * Cs)
            // keep their averages over the footprint (no colour / alpha decorrelation at edges)
            float3 cs = 0.0, ca = 0.0;
            float ws = 0.0, wa = 0.0;
            [loop] for (int y = a.y; y <= b.y; y++) {
                float wy = min(hi.y, (float)y + 1.0) - max(lo.y, (float)y);
                [loop] for (int x = a.x; x <= b.x; x++) {
                    float wx = min(hi.x, (float)x + 1.0) - max(lo.x, (float)x);
                    int2 p = clamp(int2(x, y), int2(0, 0), wm);
                    float4 tx = nr_expand(round(g_tex.Load(int3(p, 0)) * 255.0), fl);
                    float w = wx * wy;
                    cs += tx.rgb * w;
                    ca += tx.rgb * (tx.a * w);
                    ws += w;
                    wa += tx.a * w;
                }
            }
            float sc_ = cs.r + cs.g + cs.b;
            t.rgb = floor(cs / max(ws, 1e-6) + 0.5);
            t.a = floor((sc_ > 0.0 ? (ca.r + ca.g + ca.b) / sc_ : wa / max(ws, 1e-6)) + 0.5);
        } else if (fl & (PF_NATTAP | PF_SUBPH)) {
            // the destination pixel's sub-sample phase (centre of the sub-texel)
            float sc = R[22].y;
            float2 k = floor(i.pos.xy);
            float2 ph = (k - floor(k / sc) * sc + 0.5) / sc;
            float2 sz = R[13].xy;
            if (fl & PF_SUBPH) {
                t = nr_expand(floor(g_tex.Sample(g_smp, (floor(tuv * sz) + ph) / sz) * 255.0 + 0.5), fl);
            } else {
                // the GS's 4-bit weights and >> 8 truncation (as PF_GSLIN): the draw-back's
                // alpha >= 1 second pass depends on it
                float2 p = tuv * sz - 0.5;
                if ((fl & (PF_SNAP | PF_NOUV16)) == PF_SNAP) p = gs_uv16(p);
                float2 i0 = floor(p);
                int2 f = (int2)((p - i0) * 16.0);
                int4 t00 = (int4)nr_expand(floor(g_tex.Sample(g_smp, (i0 + ph) / sz) * 255.0 + 0.5), fl);
                int4 t10 = (int4)nr_expand(floor(g_tex.Sample(g_smp, (i0 + float2(1, 0) + ph) / sz) * 255.0 + 0.5), fl);
                int4 t01 = (int4)nr_expand(floor(g_tex.Sample(g_smp, (i0 + float2(0, 1) + ph) / sz) * 255.0 + 0.5), fl);
                int4 t11 = (int4)nr_expand(floor(g_tex.Sample(g_smp, (i0 + float2(1, 1) + ph) / sz) * 255.0 + 0.5), fl);
                t = (float4)((t00 * ((16 - f.x) * (16 - f.y)) + t10 * (f.x * (16 - f.y)) + t01 * ((16 - f.x) * f.y) + t11 * (f.x * f.y)) >> 8);
            }
        } else if (fl & PF_GSLIN) {
            // the GS filter exactly (gs_draw.hlsl sample_level): taps at floor(u - 1/2), weights
            // in 1/16, sum >> 8.  Alpha-tested two-pass edges (the composite draw-back: alpha > 0,
            // then alpha >= 1 drawn opaque) depend on the truncation
            uint W, H;
            g_tex.GetDimensions(W, H);
            float2 p = tuv * float2((float)W, (float)H) - 0.5;
            if ((fl & (PF_SNAP | PF_NOUV16)) == PF_SNAP) p = gs_uv16(p);
            float2 p0 = floor(p);
            int2 f = (int2)((p - p0) * 16.0), a = (int2)p0, b = a + 1;
            uint cl = asuint(R[13].w);
            int2 wm = int2((int)W - 1, (int)H - 1);
            a.x = (cl & 1u) ? clamp(a.x, 0, wm.x) : (a.x & wm.x); b.x = (cl & 1u) ? clamp(b.x, 0, wm.x) : (b.x & wm.x);
            a.y = (cl & 2u) ? clamp(a.y, 0, wm.y) : (a.y & wm.y); b.y = (cl & 2u) ? clamp(b.y, 0, wm.y) : (b.y & wm.y);
            int4 t00 = (int4)nr_expand(round(g_tex.Load(int3(a.x, a.y, 0)) * 255.0), fl);
            int4 t10 = (int4)nr_expand(round(g_tex.Load(int3(b.x, a.y, 0)) * 255.0), fl);
            int4 t01 = (int4)nr_expand(round(g_tex.Load(int3(a.x, b.y, 0)) * 255.0), fl);
            int4 t11 = (int4)nr_expand(round(g_tex.Load(int3(b.x, b.y, 0)) * 255.0), fl);
            t = (float4)((t00 * ((16 - f.x) * (16 - f.y)) + t10 * (f.x * (16 - f.y)) + t01 * ((16 - f.x) * f.y) + t11 * (f.x * f.y)) >> 8);
        } else if (fl & PF_SHARPX) {
            // sharp-bilinear in X: the two texels either side of the nearest texel boundary,
            // weighted by how much of the pixel's footprint (one output pixel wide) each
            // covers; nearest (the point sampler at the texel centre) in Y
            uint W, H;
            g_tex.GetDimensions(W, H);
            float u = tuv.x * (float)W;
            float fw = max(abs(ddx(u)), 1e-6);
            float seam = floor(u + 0.5);
            float w = saturate((u - seam) / fw + 0.5);
            float4 t0 = nr_expand(floor(g_tex.SampleLevel(g_smp, float2((seam - 0.5) / (float)W, tuv.y), 0) * 255.0 + 0.5), fl);
            float4 t1 = nr_expand(floor(g_tex.SampleLevel(g_smp, float2((seam + 0.5) / (float)W, tuv.y), 0) * 255.0 + 0.5), fl);
            if (fl & PF_SHARPY) {
                // the same in Y (a scaled glyph: every texel row as tall as its share, no
                // doubled rows); at 1:1 the weight is 0 or 1, i.e. the nearest texel
                float v = tuv.y * (float)H;
                float fh = max(abs(ddy(v)), 1e-6);
                float seamv = floor(v + 0.5);
                float wv = saturate((v - seamv) / fh + 0.5);
                float v0 = (seamv - 0.5) / (float)H, v1 = (seamv + 0.5) / (float)H;
                float4 t2 = nr_expand(floor(g_tex.SampleLevel(g_smp, float2((seam - 0.5) / (float)W, v1), 0) * 255.0 + 0.5), fl);
                float4 t3 = nr_expand(floor(g_tex.SampleLevel(g_smp, float2((seam + 0.5) / (float)W, v1), 0) * 255.0 + 0.5), fl);
                t0 = nr_expand(floor(g_tex.SampleLevel(g_smp, float2((seam - 0.5) / (float)W, v0), 0) * 255.0 + 0.5), fl);
                t1 = nr_expand(floor(g_tex.SampleLevel(g_smp, float2((seam + 0.5) / (float)W, v0), 0) * 255.0 + 0.5), fl);
                t = floor(lerp(lerp(t0, t1, w), lerp(t2, t3, w), wv) + 0.5);
            } else {
                t = floor(lerp(t0, t1, w) + 0.5);
            }
        } else {
            t = nr_expand(floor(g_tex.Sample(g_smp, tuv) * 255.0 + 0.5), fl);
        }
        if (fl & PF_SHUF16) t.a = floor(t.g / 4.0) * 4.0 + (t.a - floor(t.a / 4.0) * 4.0);
#ifdef NR_RT
        rt_alb = t.rgb;
#ifndef NR_RTZP
        if (RTR.x > 0.5 && RTR.x < 1.5) t.rgb = nr_rt_refl(i.wp, rt_gn, i.wn, t.rgb, i.pos.xy);   // (rt5) reflections
#endif
#endif
        uint tfx = (at >> 16) & 3u;
        bool tcc = (fl & PF_TCC) != 0;
        if (tfx == 0u) {                       // MODULATE
            c.rgb = min(floor(vc.rgb * t.rgb / 128.0), 255.0);
            c.a = tcc ? min(floor(vc.a * t.a / 128.0), 255.0) : vc.a;
        } else if (tfx == 1u) {                // DECAL
            c.rgb = t.rgb;
            c.a = tcc ? t.a : vc.a;
        } else if (tfx == 2u) {                // HIGHLIGHT
            c.rgb = min(floor(vc.rgb * t.rgb / 128.0) + vc.a, 255.0);
            c.a = tcc ? min(t.a + vc.a, 255.0) : vc.a;
        } else {                               // HIGHLIGHT2
            c.rgb = min(floor(vc.rgb * t.rgb / 128.0) + vc.a, 255.0);
            c.a = tcc ? t.a : vc.a;
        }
    }
#ifdef NR_RT
#ifndef NR_RTZP
    if (RTR.x > 1.5) c.rgb = nr_rt_refl_water(i.wp, rt_gn, i.wn, c.rgb, i.pos.xy);   // (rt5) water reflections
#endif
#endif
#ifdef NR_CROV
    bool apass = true;
#endif
    if (fl & PF_ATE) {
        uint atst = at & 7u;
        float aref = (float)((at >> 8) & 255u);
        bool ok = true;
        if (atst == 0u) ok = false;
        else if (atst == 2u) ok = c.a < aref;
        else if (atst == 3u) ok = c.a <= aref;
        else if (atst == 4u) ok = c.a == aref;
        else if (atst == 5u) ok = c.a >= aref;
        else if (atst == 6u) ok = c.a > aref;
        else if (atst == 7u) ok = c.a != aref;
#ifdef NR_CROV
        apass = ok;
#elif defined(NR_DIRECT)
        if (ok == ((asuint(R[1].x) & DR_FAILPASS) != 0u)) discard;   // (the failing pixels' draw: the test inverted)
#elif !defined(NR_ZNODISCARD)
        if (!ok) discard;                    // AFAIL KEEP (the only mode the census sees)
#endif
    }
#ifdef NR_RTZP
    // (rtperf, $RG_RT_ZPRE) a receiver's depth-only pass: the same discards (near plane, alpha test), no colour, no ray
    o.c0 = 0.0.xxxx;
    o.c1 = 0.0.xxxx;
    return o;
#endif
#ifdef NR_CROV
    uint rfl = asuint(R[1].x), afail = (rfl >> 8) & 3u;
    if (!apass && afail == 0u) discard;
    bool zw_ok = apass || afail == 2u;               // ZB_ONLY writes Z
    bool c_ok = apass || afail == 1u || afail == 3u; // FB_ONLY / RGB_ONLY write colour
    bool a_ok = apass || afail == 1u;                // RGB_ONLY keeps the stored alpha
    uint2 rp = (uint2)i.pos.xy;
    uint2 px = (uint2)(floor(i.pos.xy / max(R[2].z, 1.0)));   // the native pixel (dither, scan mask)
    if ((rfl & CR_SCAN) && ((px.y & 1u) != 0u) == ((rfl & CR_SCANODD) != 0u)) discard;
    uint fpsm = (asuint(R[1].z) >> 16) & 63u;
#ifdef NR_CLR
    uint4 dst = nr_from_stored(fpsm, nr_to_stored(fpsm, (uint4)round(g_cin.SubpassLoad() * 255.0)));   // (gfxperf9) the GS bytes
#else
    uint4 dst = nr_from_stored(fpsm, nr_to_stored(fpsm, (uint4(g_crov[rp], g_crov[rp] >> 8, g_crov[rp] >> 16, g_crov[rp] >> 24) & 255u)));
#endif
    if ((rfl & CR_DATE) && (fpsm == 0x00u || nr_is16(fpsm))) {
        if (((dst.a >> 7) & 1u) != ((rfl & CR_DATM) ? 1u : 0u)) discard;
    }
#endif
#ifdef NR_ZROV
    {
        uint zc = PS_ZCTL, zfn = zc & 3u;
        if (zfn >= 2u) {
            uint2 xy = (uint2)i.pos.xy;
            // the hardware path's DepthBias -2: two Z units toward "far"
            // (immediate primitives: no bias, like the emulated path they replace)
            float zf = NR_IS_IM ? i.pos.z : i.pos.z - 2.0 / 4294967296.0;
            float zd = g_zrov[xy];
            bool zok = zfn == 2u ? zf >= zd : zf > zd;
            if (!zok) discard;
#ifdef NR_CROV
            if ((zc & 16u) && zw_ok) g_zrov[xy] = zf;
        } else if (zfn == 1u && (zc & 16u) && zw_ok) {
#else
            if (zc & 16u) g_zrov[xy] = zf;
        } else if (zfn == 1u && (zc & 16u)) {
#endif
            g_zrov[(uint2)i.pos.xy] = i.pos.z;
        }
    }
#endif
#ifdef NR_ZDSV
    {
        uint zfn = PS_ZCTL & 3u;
        float zf = i.pos.z;
        if (zfn >= 2u) {
            zf = (NR_IS_IM || (PS_ZCTL & 32u)) ? i.pos.z : i.pos.z - 2.0 / 4294967296.0;   // as NR_ZROV
            if (zf < 0.0) discard;   // below every stored value (NR_ZROV's test fails); the view would clamp it to 0
        }
        o.zo = zf;
    }
#endif
#ifdef NR_ZEARLY
    {
        // NR_ZDSV's discard of a biased value below 0 (R[23].w bit 64: this draw's rasterizer bias is on, the
        // limit is then the unbiased 2 / 2^32; immediates and Z ALWAYS: never below 0)
        uint zc = PS_ZCTL;
#ifndef NR_ZNODISCARD
        if ((zc & 3u) >= 2u && (zc & 64u) && i.pos.z < 2.0 / 4294967296.0) discard;
#endif
    }
#endif
#ifdef NR_RT
    if (RTL.w > 0.0) c.rgb = nr_rt_shade(i.wp, rt_gn, c.rgb, i.pos.xy, i.wq);
    if (RTI.z > 0.5) {   // (rt8) emissive lights, added on the texel before fog
        float3 E = nr_rt_emi(i.wp, rt_gn, i.pos.xy);
        c.rgb = ((uint)RTI.w & 1u) ? min(floor(E), 255.0) : min(c.rgb + floor(rt_alb * E / 128.0), 255.0);
    }
    if (RTGI.x > 0.5 && RTL.w > 0.0) {   // (rtgi) one-bounce GI, added on the texel before fog (RTGI.x 2: the bounce's light alone)
        const float3 G = nr_rt_gi(i.wp, rt_gn, i.pos.xy) * RTGI.y;
        float3 add = rt_alb * G / 255.0;
        if (RTGJ.x > 0.0) {   // (toward dark pixels: K^2 / (K^2 + Y^2) of the pixel's luminance so far -- the lit, painted light stays)
            const float yc = dot(c.rgb, float3(0.299, 0.587, 0.114));
            add *= RTGJ.x * RTGJ.x / (RTGJ.x * RTGJ.x + yc * yc);
        }
        c.rgb = RTGI.x > 1.5 ? min(floor(G + 0.5), 255.0) : min(c.rgb + floor(add + 0.5), 255.0);
    }
#endif
    if (fl & PF_FGE) {
        uint fc = PS_FOGCOL;
        float3 fcol = float3(fc & 255u, (fc >> 8) & 255u, (fc >> 16) & 255u);
        float f = NR_NEARF > 0.0 ? i.fogp : i.fog;
        c.rgb = floor((c.rgb * f + fcol * (255.0 - f)) / 256.0);
    }
#ifdef NR_CROV
    {
        // the GS pixel back end (gs_draw.hlsl PS_main's, in the same order)
        uint as = (uint)c.a;
        int3 rgb = (int3)c.rgb;
        uint rz = asuint(R[1].z);
        if ((rfl & CR_ABE) && !((rfl & CR_PABE) && !(as & 0x80u))) {
            uint sa = rz & 3u, sb = (rz >> 2) & 3u, sc = (rz >> 4) & 3u, sd = (rz >> 6) & 3u;
            int ad = fpsm == 0x01u ? 0x80 : (int)dst.a;
            int cc = sc == 0u ? (int)as : (sc == 1u ? ad : (int)((rz >> 8) & 255u));
            int3 cs = rgb, cd = (int3)dst.rgb;
            int3 A = sa == 0u ? cs : (sa == 1u ? cd : int3(0, 0, 0));
            int3 Bv = sb == 0u ? cs : (sb == 1u ? cd : int3(0, 0, 0));
            int3 Dd = sd == 0u ? cs : (sd == 1u ? cd : int3(0, 0, 0));
            rgb = (((A - Bv) * cc) >> 7) + Dd;
        }
        if ((rfl & CR_DTHE) && nr_is16(fpsm)) {
            uint word = (px.y & 2u) ? asuint(R[2].y) : asuint(R[2].x);
            int dv = (int)((word >> ((px.y & 1u) * 16u + (px.x & 3u) * 4u)) & 7u);
            rgb += dv >= 4 ? dv - 8 : dv;
        }
        if (rfl & CR_COLCLAMP) rgb = clamp(rgb, 0, 255);
        else rgb &= 255;
        uint4 oc = uint4((uint3)rgb, (as | ((fl & PF_FBA) ? 0x80u : 0u)) & 255u);
        if (!c_ok) oc = dst;
        if (!a_ok) oc.a = dst.a;
        uint mask = nr_to_stored(fpsm, uint4(asuint(R[1].y), asuint(R[1].y) >> 8, asuint(R[1].y) >> 16, asuint(R[1].y) >> 24) & 255u);
        uint nraw = nr_to_stored(fpsm, oc), draw = nr_to_stored(fpsm, dst);
        oc = nr_from_stored(fpsm, (draw & mask) | (nraw & ~mask));
#ifdef NR_CLR
        o.c0 = (float4)oc / 255.0;   // (gfxperf9) the bytes through the attachment (UNORM: exact)
        o.c1 = 1.0.xxxx;
        return o;
#else
        g_crov[rp] = oc.r | (oc.g << 8) | (oc.b << 16) | (oc.a << 24);
#endif
    }
#endif
#ifdef NR_DIRECT
    {
        uint dfl = asuint(R[1].x), sm = DR_SM(dfl);
        if (dfl & DR_SCAN) {
            uint py = (uint)floor(i.pos.y / max(R[2].z, 1.0));
            if (((py & 1u) != 0u) == ((dfl & DR_SCANODD) != 0u)) discard;
        }
        float Fg = ((fl & PF_FIXF) ? (float)(at >> 24) : c.a) / 128.0;
        float3 S = c.rgb;
        float f1 = min(Fg, 1.0);
        if ((dfl & DR_LO) && Fg > 1.0) discard;
        if ((dfl & DR_HIONLY) && Fg <= 1.0) discard;
        if (dfl & DR_HI) f1 = saturate(Fg - 1.0);
        if ((dfl & DR_PABE) && c.a < 128.0) {
            f1 = (dfl & DR_PABE1) ? 1.0 : 0.0;
        } else if (sm == 1u) S = c.rgb * Fg;
        else if (sm == 2u) S = c.rgb * max(1.0 - Fg, 0.0);
        else if (sm == 3u) S = c.rgb * (1.0 + Fg);
        else if (sm == 4u) S = 0.0.xxx;
        else if (sm == 5u) S = c.rgb * 2.0;
        else if (sm == 6u) S = (min(Fg, 1.0) * 255.0).xxx;
        if (dfl & DR_HIADD) { S = max(c.rgb * Fg - 255.0, 0.0); f1 = 1.0; }
        float da = c.a;
        if ((fl & PF_FBA) && da < 128.0) da += 128.0;
        if (dfl & DR_F16) da = da >= 128.0 ? 128.0 : 0.0;
        o.c0 = float4(min(S, 255.0), da) / 255.0;
        o.c1 = f1.xxxx;
        return o;
    }
#endif
    float F = (fl & PF_FIXF) ? (float)(at >> 24) : c.a;
    o.c1 = min(F / 128.0, 1.0).xxxx;
    if (fl & PF_FAULT) c.r = 0.0;
    float a = c.a;
    if ((fl & PF_FBA) && a < 128.0) a += 128.0;   // FBA: stored alpha | 0x80
    o.c0 = float4(c.rgb, a) / 255.0;
    return o;
}

// (lane imclear 2026-11-26, $RG_NR_IMCLEAR bit 2) an untextured immediate draw without alpha test, fog or blend:
// what PS_nr (NR_DIRECT: PS_nr_d) writes for it -- the interpolated vertex colour, FBA, the 16-bit frame's alpha
// bit -- and nothing else (the depth twin's draws: the rasterizer's depth, as RG_NR_ZCULL bit 1).  nr_imclear_d3d11.inc
PSOut PS_imfill(VSOut i)
{
    PSOut o;
    float4 c = i.col;
    float a = c.a;
    if ((PS_FLAGS & PF_FBA) && a < 128.0) a += 128.0;
#ifdef NR_DIRECT
    if (asuint(R[1].x) & DR_F16) a = a >= 128.0 ? 128.0 : 0.0;
    o.c0 = float4(min(c.rgb, 255.0), a) / 255.0;
#else
    o.c0 = float4(c.rgb, a) / 255.0;
#endif
    o.c1 = 1.0.xxxx;
    return o;
}
