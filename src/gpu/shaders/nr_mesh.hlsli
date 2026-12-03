// SPDX-License-Identifier: CC0-1.0
// The mesh stage of the native model pipeline, moved out of nr_draw.hlsl unchanged
// (tools/native/shader_split.py; included at the place it was): the vertex
// input, VS_nr (the VU1 model program's per-vertex math) and GS_nr (the VU clipper).
// Needs from nr_draw.hlsl: NrCB R[], NrBones B[], VARIANT / NRV_*, VSOut and the NR_RT declarations.
// (emufinal finisher mesh r4) the mesh constants by name (rows of NrCB R[], filled by nr_scene.c build_cb_cv; the row
// numbers are the renderer's layout, not the VU's; rows 12-21 depend on the draw kind)
#define NM_SCREEN0 R[0]   // object -> GS screen matrix, rows 0-3 (x p.x + .. + row 3)
#define NM_SCREEN1 R[1]
#define NM_SCREEN2 R[2]
#define NM_SCREEN3 R[3]
#define NM_POS_SCALE R[4]   // position decode scale (xyz)
#define NM_NRM_SCALE R[5]   // normal decode scale (xyz)
#define NM_UV R[6]   // xy UV scale, zw UV scroll
#define NM_COLOUR R[7]   // material colour (the constant-colour and vertex-colour kinds)
#define NM_COLOUR_MAX R[8]   // colour clamp
#define NM_FOG R[9]   // fog = clamp(x + w * clip.w, z, y)
#define NM_DEPTH R[10]   // x Z scale, y largest Z, z the depth format's range, w the near plane as a GS Z
#define NM_WINDOW R[11]   // GS window -> target: OFX - 0.5, OFY - 0.5, kx, ky (gpu_core)
#define NM_ENV_E01 R[12]   // environment map: xy E0, zw E1 (view rows .xy x object rotation)
#define NM_ENV_E2 R[13]   // environment map: xy E2
#define NM_PROJ0 R[12]   // projected texture: columns x object matrix, lanes x y w (rows 12-15)
#define NM_PROJ1 R[13]
#define NM_PROJ2 R[14]
#define NM_PROJ3 R[15]
#define NM_OBJ0 R[12]   // reflection map: the object matrix (rows 12-15)
#define NM_OBJ1 R[13]
#define NM_OBJ2 R[14]
#define NM_OBJ3 R[15]
#define NM_EYE R[16]   // reflection map: the camera position
#define NM_ROT0 R[17]   // reflection map: the object rotation (rows 17-19)
#define NM_ROT1 R[18]
#define NM_ROT2 R[19]
#define NM_CLIP0 R[12]   // refraction: the clip matrix (rows 12-15)
#define NM_CLIP1 R[13]
#define NM_CLIP2 R[14]
#define NM_CLIP3 R[15]
#define NM_REFRACT R[16]   // refraction: xy offset, z scale
#define NM_LDIR0 R[14]   // lights: the directions in object space, one light per lane (rows 14-16)
#define NM_LDIR1 R[15]
#define NM_LDIR2 R[16]
#define NM_LCOL0 R[17]   // lights: the four colours x the material colour (rows 17-20)
#define NM_LCOL1 R[18]
#define NM_LCOL2 R[19]
#define NM_LCOL3 R[20]
#define NM_AMBIENT R[21]   // lights: ambient x the material colour (.a: alpha)
#define NM_KIND R[22]   // x the draw variant (NRV_*, as VARIANT), z the material flags (bit 0x100: lights + vertex colour)
#define NM_GCLIP0 R[24]   // the clipper's clip space from the screen position (GS_nr; zero: no clipper)
#define NM_GCLIP1 R[25]

struct VSIn {
    int4 pos : POSITION;
    int4 nrm : NORMAL;
    int2 uv : TEXCOORD0;      // int16 UV (nr_vtx.u/v): V2-8 unsigned or V2-16 signed
    uint4 col : COLOR;
    uint4 bi : BLENDINDICES;
    uint4 bw : BLENDWEIGHT;
};

float3 bone_mul(uint row, float4 p)       // VU: acc = r0 x + r1 y + r2 z + r3 w
{
    return B[row].xyz * p.x + B[row + 1].xyz * p.y + B[row + 2].xyz * p.z + B[row + 3].xyz * p.w;
}
float3 bone_mul3(uint row, float3 n)
{
    return B[row].xyz * n.x + B[row + 1].xyz * n.y + B[row + 2].xyz * n.z;
}

// the output pieces' screen transform of a homogeneous screen position clip (= qw68..71 x p):
// position, Z, fog and the near-plane terms (VS_nr, and GS_nr for the clipper's new vertices)
void nr_place(float4 clip, inout VSOut o)
{
    uint var = VARIANT;
    float w = clip.w;
    float q = 1.0 / w;
    float z = clip.z * q;
    if (var & (NRV_ZSCALE | NRV_REFRACT | NRV_PROJ)) z = min(z * NM_DEPTH.x, NM_DEPTH.y);
    // the GS sees ftoi4 coordinates: x, y truncated to 1/16 pixel, Z to an
    // integer (XYZF2 PACKED takes bits 4-27); doing the same keeps native
    // geometry on the emulated path's grid (coplanar decals, shadows)
    z = floor(clamp(z, 0.0, NM_DEPTH.z));       // the depth format's range (Z24: 2^24 - 1)
    float sx = floor(clip.x * q * 16.0) * (1.0 / 16.0);
    float sy = floor(clip.y * q * 16.0) * (1.0 / 16.0);
    if (!(abs(sx) < 1e6) || !(abs(sy) < 1e6) || w <= 0.0) { sx = clip.x * q; sy = clip.y * q; }
    float fog = clamp(NM_FOG.x + NM_FOG.w * w, NM_FOG.z, NM_FOG.y);
    // GS window -> render target NDC (gpu_core: R[11] = OFX - 0.5, OFY - 0.5, kx, ky),
    // kept in clip space (times w) so the rasterizer clips and interpolates uv
    // perspective-correctly
    o.pos.x = (sx - NM_WINDOW.x) * w * NM_WINDOW.z - w;
    o.pos.y = w - (sy - NM_WINDOW.y) * w * NM_WINDOW.w;
    // (lane zcull) R[23].w bit 128: the depth twin's 2-unit bias toward "far" (NR_ZDSV's pos.z - 2 / 2^32) moved
    // here, so the pixel shader outputs no depth (nr_d3d11.cpp nr_zcull_d3d11.inc, $RG_NR_ZCULL bit 8)
    const float zsh = (asuint(R[23].w) & 128u) ? 2.0 : 0.0;
    o.pos.z = (z - zsh) * (1.0 / 4294967296.0) * w;  // the targets hold Z / 2^32 (docs/GPU.md)
    // a vertex behind the eye (w <= 0, its triangle crosses the near plane): Z = clip.z / w is
    // meaningless there and the clamp above pinned it to 0 or the maximum, which bent the depth
    // of the whole triangle (interpolated in clip space) and its near-plane clip point; the
    // unclamped clip-space value keeps Z = clip.z / w exact across the visible part, as the VU
    // clipper's new vertices have it (docs/NATIVE-RENDER.md "Near-plane depth", 2026-10-31)
    if (!(w > 0.0)) {
        float zl = clip.z;
        if (var & (NRV_ZSCALE | NRV_REFRACT | NRV_PROJ)) zl *= NM_DEPTH.x;
        o.pos.z = (zl - zsh * w) * (1.0 / 4294967296.0);
    }
    o.pos.w = w;
    o.nearf = w > 0.0 ? 0.0 : 1.0;
    o.nearl = NM_DEPTH.w != 0.0 ? (NM_DEPTH.w * w - clip.z) * (1.0 / 16777216.0) : 1.0;
    o.fog = floor(fog);
    o.fogp = o.fog;
    o.hs = clip;
}

VSOut VS_nr(VSIn v)
{
    VSOut o = (VSOut)0;
    uint var = VARIANT;
    // decode (0x4392C0 / 0x4393B0): itof15 * scale
    float3 p = (float3)v.pos.xyz * (1.0 / 32768.0) * NM_POS_SCALE.xyz;
    // (missnrm3) 16 bits per lane: the int8 normal is the high byte, nrm.w / pos.w hold low bytes
    // (x | y, z); zero for every mesh (nr_mesh.c; parts without a normal array carry baked
    // geometric normals, emurt lnrm), so n = nrm / 32768 * scale
    int3 nl = int3(v.nrm.w & 255, v.pos.w & 255, (v.pos.w >> 8) & 255);
    float3 n = (float3)(v.nrm.xyz * 256 + nl) * (1.0 / 8388608.0) * NM_NRM_SCALE.xyz;
#ifdef NR_RT
    const float3 p0 = p;   // (rt9: posed again with the previous bones below)
#endif
    if (var & NRV_SKIN) {
        float3 ap = 0, an = 0;
        [unroll] for (int k = 0; k < 4; k++) {
            float w = (float)v.bw[k] * asfloat(0x3B808081u);   // the decode pieces' LOI
            if (w != 0.0) {
                ap += bone_mul(v.bi[k], float4(p * w, w));
                an += bone_mul3(v.bi[k], n * w);
            }
        }
        p = ap;
        n = an;
    }
    // kind (0x43E980 UV scroll, 0x43EA30 environment map)
    // (cut3d3) NRV_UVWIDE: V2-16 unsigned UVs above 32767 are stored minus 32768 (exact: integers below 2^24)
    float2 uv = ((float2)v.uv.xy + ((var & NRV_UVWIDE) ? 32768.0 : 0.0)) * (1.0 / 32768.0) * NM_UV.xy;
    if (var & NRV_UVSCROLL) uv += NM_UV.zw;
    if (var & NRV_ENVMAP) {
        uv.x = (NM_ENV_E01.x * n.x + NM_ENV_E01.z * n.y + NM_ENV_E2.x * n.z + 1.0) * 0.5;
        uv.y = (NM_ENV_E01.y * n.x + NM_ENV_E01.w * n.y + NM_ENV_E2.y * n.z + 1.0) * 0.5;
    }
    if (var & NRV_PROJ) {
        // (cut3d3) kind 0x43F450: the projection (qw30-33 x the object matrix, lanes x y w in R[12..15].xyz) of the
        // decoded position; the VU divides per vertex (Q = 1 / w, then xy x Q)
        float3 pr = NM_PROJ0.xyz * p.x + NM_PROJ1.xyz * p.y + NM_PROJ2.xyz * p.z + NM_PROJ3.xyz;
        uv = pr.xy * (1.0 / pr.z);
    }
    if (var & NRV_REFLECT) {
        // kind 0x43F100: reflection of the eye -> vertex direction (world space) about N
        float3 wv = NM_OBJ0.xyz * p.x + NM_OBJ1.xyz * p.y + NM_OBJ2.xyz * p.z + NM_OBJ3.xyz - NM_EYE.xyz;
        float3 nn = NM_ROT0.xyz * n.x + NM_ROT1.xyz * n.y + NM_ROT2.xyz * n.z;
        float l = length(wv);
        wv *= l > 0.0 ? 1.0 / l : 0.0;
        float d = 2.0 * dot(wv, nn);
        uv = (float2(wv.x - d * nn.x, wv.z - d * nn.z) + 1.0) * 0.5;
    }
    // colour (0x43A620 constant, 0x43AEC0 vertex colour, 0x43A700 lights)
    float4 c;
    if (var & NRV_LIGHT) {
        float4 d = max(NM_LDIR0 * n.x + NM_LDIR1 * n.y + NM_LDIR2 * n.z, 0.0);
        c.rgb = NM_AMBIENT.rgb + NM_LCOL0.rgb * d.x + NM_LCOL1.rgb * d.y + NM_LCOL2.rgb * d.z + NM_LCOL3.rgb * d.w;
        c.a = NM_AMBIENT.a;
        if (var & NRV_VCOL) {
            // 0x43B120: lights x vertex colour / 128, or (87.y & 0x100, R[22].z) lights + vertex colour
            float4 vc = (float4)v.col * (256.0 / 32768.0);
            c.rgb = (asuint(NM_KIND.z) & 0x100u) ? c.rgb + vc.rgb * 128.0 : c.rgb * vc.rgb;
            c.a *= vc.a;
        }
    } else if (var & NRV_VCOL) {
        c = NM_COLOUR * ((float4)v.col * (256.0 / 32768.0));
    } else {
        c = NM_COLOUR;
    }
    float2 uvs = 0;
    if (var & NRV_REFRACT) {
        // kind 0x43ECD0 (nr_meshvs.c nr_meshvs_vertex): the clip matrix R[12..15] (VU qw72-75),
        // around the object origin, scaled by R[16].z (82.z), offset by R[16].xy;
        // output 0x43E380: RGB 128
        float3 cc = NM_CLIP0.xyw * p.x + NM_CLIP1.xyw * p.y + NM_CLIP2.xyw * p.z + NM_CLIP3.xyw;
        float2 o2 = float2(NM_CLIP3.x, -NM_CLIP3.y) / NM_CLIP3.w;
        float2 s2 = float2(cc.x, -cc.y) / cc.z;
        uvs = ((s2 - o2) * NM_REFRACT.z + NM_REFRACT.xy + o2 + 1.0) * 0.5;
        c.rgb = 128.0;
    }
    c = min(c, NM_COLOUR_MAX);
    // output (0x1900 pieces): screen = qw68..71 * p
    float4 clip = NM_SCREEN0 * p.x + NM_SCREEN1 * p.y + NM_SCREEN2 * p.z + NM_SCREEN3;
    nr_place(clip, o);
#ifdef NR_RT
    o.wp = RTW[0].xyz * p.x + RTW[1].xyz * p.y + RTW[2].xyz * p.z + RTW[3].xyz;
    {
        float de = length(o.wp - RTE.xyz);
        o.wn = float4(RTW[0].xyz * n.x + RTW[1].xyz * n.y + RTW[2].xyz * n.z, de > 0.0 ? clip.w / de : 0.0);
    }
    o.wq = o.wp;
    if (RTMV.x > 0.5) {
        // (rt9) a moving receiver (a character part): the same vertex at the previous present's pose
        float3 pq = p;
        if ((var & NRV_SKIN) && RTMV.y > 0.5) {
            pq = 0;
            [unroll] for (int k = 0; k < 4; k++) {
                float w = (float)v.bw[k] * asfloat(0x3B808081u);
                if (w != 0.0) {
                    const uint row = v.bi[k];
                    pq += PB[row].xyz * (p0.x * w) + PB[row + 1].xyz * (p0.y * w) + PB[row + 2].xyz * (p0.z * w) + PB[row + 3].xyz * w;
                }
            }
        }
        o.wq = RTWP[0].xyz * pq.x + RTWP[1].xyz * pq.y + RTWP[2].xyz * pq.z + RTWP[3].xyz;
    }
#endif
    o.col = floor(c);                         // VU ftoi0
    o.colp = o.col;
    o.uv = uv;
    o.uvs = uvs;
    o.stq = float3(0.0, 0.0, 1.0);
    return o;
}

// The VU clipper (0x2620 piece 0x4371D0, docs/NATIVE-RENDER.md "VU clipper (2026-10-31)"), for
// meshes with qw81.x bit 1 (R[25].z != 0): a triangle with a vertex outside the clip volume
// |x * g.x|, |y * g.y|, |z| <= |w| (qw72-75's clip space, guard scale qw105.xy; R[24..25] map the
// homogeneous screen position to it) is not drawn by the main packet (the output pieces' ADC):
// the clipper cuts it with the planes +z -z +x -x +y -y (Sutherland-Hodgman, the attributes
// linear in clip space) and kicks the polygon as a fan from its first vertex.  The GS
// interpolates colour and fog linearly in screen space between those new vertices, so a
// triangle reaching far past the screen or the eye shades differently from the same triangle
// rasterized whole (the dim Vedan 8-A light pool).  Fully outside one plane: not drawn.
float4 nr_gclip(float4 hs)
{
    return float4(NM_GCLIP0.x * hs.x + NM_GCLIP0.y * hs.w, NM_GCLIP0.z * hs.y + NM_GCLIP0.w * hs.w,
                  NM_GCLIP1.x * hs.z + NM_GCLIP1.y * hs.w, hs.w);
}
uint nr_cflags(float4 c)   // VU CLIP: +x -x +y -y +z -z against |w|
{
    float aw = abs(c.w);
    return (c.x > aw ? 1u : 0u) | (c.x < -aw ? 2u : 0u) | (c.y > aw ? 4u : 0u) | (c.y < -aw ? 8u : 0u) |
           (c.z > aw ? 16u : 0u) | (c.z < -aw ? 32u : 0u);
}
float nr_pdist(float4 c, uint k)   // signed distance to plane k (0 +z, 1 -z, 2 +x, 3 -x, 4 +y, 5 -y): > 0 outside
{
    float v = k < 2u ? c.z : (k < 4u ? c.x : c.y);
    return (k & 1u) ? -v - c.w : v - c.w;
}
#define NR_CMAX 9
[maxvertexcount(21)]
void GS_nr(triangle VSOut v[3], inout TriangleStream<VSOut> ts)
{
    // (vertices passed through are placed again from hs: Vulkan's Y flip (-fvk-invert-y) applies
    // to the last stage before the rasterizer, here; the same values as VS_nr's)
    float4 c0 = nr_gclip(v[0].hs), c1 = nr_gclip(v[1].hs), c2 = nr_gclip(v[2].hs);
    uint f0 = nr_cflags(c0), f1 = nr_cflags(c1), f2 = nr_cflags(c2);
    if (NM_GCLIP1.z == 0.0 || (f0 | f1 | f2) == 0u) {
        [unroll] for (int i0 = 0; i0 < 3; i0++) { VSOut o = v[i0]; nr_place(v[i0].hs, o); ts.Append(o); }
        return;
    }
    if ((f0 & f1 & f2) != 0u) return;   // outside one plane: rejected
    // the polygon: homogeneous screen position, colour, uv, refraction uv
    float4 ph[NR_CMAX], pc[NR_CMAX];
    float2 pu[NR_CMAX], ps[NR_CMAX];
    float4 qh[NR_CMAX], qc[NR_CMAX];
    float2 qu[NR_CMAX], qs[NR_CMAX];
    [unroll] for (int z0 = 0; z0 < NR_CMAX; z0++) {
        ph[z0] = 0; pc[z0] = 0; pu[z0] = 0; ps[z0] = 0; qh[z0] = 0; qc[z0] = 0; qu[z0] = 0; qs[z0] = 0;
    }
    [unroll] for (int i = 0; i < 3; i++) { ph[i] = v[i].hs; pc[i] = v[i].col; pu[i] = v[i].uv; ps[i] = v[i].uvs; }
#ifdef NR_RT
    float3 pw[NR_CMAX], qw[NR_CMAX], pv[NR_CMAX], qv[NR_CMAX];   // (rt9 pv / qv: the previous position)
    float4 pn[NR_CMAX], qn[NR_CMAX];   // (rt6) the vertex normal + fog scale
    [unroll] for (int z1 = 0; z1 < NR_CMAX; z1++) { pw[z1] = 0; qw[z1] = 0; pn[z1] = 0; qn[z1] = 0; pv[z1] = 0; qv[z1] = 0; }
    [unroll] for (int i1 = 0; i1 < 3; i1++) { pw[i1] = v[i1].wp; pn[i1] = v[i1].wn; pv[i1] = v[i1].wq; }
#define NR_RT_GS(x) x
#else
#define NR_RT_GS(x)
#endif
    uint n = 3u;
    [loop] for (uint k = 0u; k < 6u; k++) {
        uint m = 0u;
        [loop] for (uint j = 0u; j < n; j++) {
            uint j2 = j + 1u == n ? 0u : j + 1u;
            float4 a = nr_gclip(ph[j]), b = nr_gclip(ph[j2]);
            float da = nr_pdist(a, k), db = nr_pdist(b, k);
            // the VU's flags (CLIP against |w|) decide; the cut point is signed (w as is)
            uint fa = nr_cflags(a), fb = nr_cflags(b), bit = (k < 2u ? 16u : (k < 4u ? 1u : 4u)) << (k & 1u);
            bool ina = (fa & bit) == 0u, inb = (fb & bit) == 0u;
            if (ina && m < NR_CMAX) { qh[m] = ph[j]; qc[m] = pc[j]; qu[m] = pu[j]; qs[m] = ps[j]; NR_RT_GS(qw[m] = pw[j]; qn[m] = pn[j]; qv[m] = pv[j];) m++; }
            if (ina != inb && m < NR_CMAX) {
                float t = da / (da - db);
                qh[m] = lerp(ph[j], ph[j2], t); qc[m] = lerp(pc[j], pc[j2], t);
                qu[m] = lerp(pu[j], pu[j2], t); qs[m] = lerp(ps[j], ps[j2], t);
                NR_RT_GS(qw[m] = lerp(pw[j], pw[j2], t); qn[m] = lerp(pn[j], pn[j2], t); qv[m] = lerp(pv[j], pv[j2], t);)
                m++;
            }
        }
        n = m;
        [loop] for (uint j3 = 0u; j3 < n; j3++) { ph[j3] = qh[j3]; pc[j3] = qc[j3]; pu[j3] = qu[j3]; ps[j3] = qs[j3]; NR_RT_GS(pw[j3] = qw[j3]; pn[j3] = qn[j3]; pv[j3] = qv[j3];) }
        if (n < 3u) return;
    }
    VSOut f0v = v[0];
    f0v.uv = pu[0]; f0v.uvs = ps[0]; f0v.col = floor(pc[0]); f0v.colp = f0v.col; NR_RT_GS(f0v.wp = pw[0]; f0v.wn = pn[0]; f0v.wq = pv[0];)
    nr_place(ph[0], f0v);
    VSOut prev = f0v;
    prev.uv = pu[1]; prev.uvs = ps[1]; prev.col = floor(pc[1]); prev.colp = prev.col; NR_RT_GS(prev.wp = pw[1]; prev.wn = pn[1]; prev.wq = pv[1];)
    nr_place(ph[1], prev);
    [loop] for (uint t2 = 2u; t2 < n; t2++) {
        VSOut cur = v[0];
        cur.uv = pu[t2]; cur.uvs = ps[t2]; cur.col = floor(pc[t2]); cur.colp = cur.col; NR_RT_GS(cur.wp = pw[t2]; cur.wn = pn[t2]; cur.wq = pv[t2];)
        nr_place(ph[t2], cur);
        ts.Append(f0v); ts.Append(prev); ts.Append(cur);
        ts.RestartStrip();
        prev = cur;
    }
}
