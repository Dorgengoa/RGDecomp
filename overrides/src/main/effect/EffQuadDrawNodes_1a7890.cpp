/* rg-override: replaces game/src/main/effect/EffQuadDrawNodes_1a7890.cpp sha256 921b678a3f4f097184a9bad6157a19cab84f22ae449483e41d76ff9aa0dc7505
 * why: API cut, 3D half (docs/NATIVE-RENDER.md "API cut 3D", lane cut3d): the particles are handed to the
 * renderer as a typed draw (nr_api3d_part_*) and the chain gets an order token instead of the object /
 * batch-info packets, the microcode upload and MSCAL + the PrimBatch packet (the VU1 particle program).
 * (emufinal mesh) The packet form is deleted: no PrimBatch* batch, no VuProgSel* microcode selection, no
 * MSCAL; a run the renderer refuses is not drawn (counted: "typed particles ... refused"). */
#include "types.h"
#include "port/rg_fl.h"   /* [port] (emufinal) the frame list: contract C3, port/rg_fl.h */
/* (emufinal mesh) a typed draw at a draw context's list cursor (ctx + 4), cursor advanced: what
 * DmaPktPushQword_141b60 of the draw's order token did */
#define RG_FL_DRAW_NEXT(c, id) do { u32 cur_; __builtin_memcpy(&cur_, (u8 *)(c) + 4, 4); rg_fl_draw((void *)cur_, (id)); cur_ += 16; __builtin_memcpy((u8 *)(c) + 4, &cur_, 4); } while (0)
#include "vec.h"

typedef struct Base50 { u8 pad[0x50]; } Base50;
class Obj : public Base50 {
public:
    VC_VPTR_MEMBER;
    
    
    s32 build(u128 *p, void *arg) { return VCM(s32, (void *, u128 *, void *), 0x14, p, arg); }
};

typedef struct Node { u8 pad0[0xC]; struct Node *next; u8 pad1[0xB0 - 0x10]; s32 mB0; } Node;
typedef struct Hdr { u8 pad[0xA]; u16 mA; } Hdr;
typedef struct A { u8 pad[8]; Hdr *m8; } A;

extern "C" {
s32 GetDrawCtx_15de80(void);
u128 *DrawListGetWritePtr_148a60(s32 g);
void MtxIdentityThunk_13d2e0(Mtx4 *m);
int nr_api3d_obj_matrix(u32 key, const void *m);   /* (emufinal mesh) the object matrix, nr_api3d.h */
void MeshBuildParamInitMaybe_15c9b0(void *p);
void XformPairSumPos_19a1d0(Node *n, Vec4 *v);
void XformPairSumRot_19a1b0(Node *n, Vec4 *v);
void XformPairMulScale_19a190(Node *n, Vec4 *v);
void XformPairMulColor_19a170(Node *n, Vec4 *v);
void XformPairSumUvOffset_19a150(Node *n, Vec4 *v);
void VecMul_13bd40(Vec4 *d, Vec4 *a, Vec4 *b);
Vec4 *EffParticleGetMatrix_199f00(Node *n);
void MtxMulPoint_13c890(Vec4 *d, Vec4 *a, Vec4 *b);
f32 VecLength_13d4a0(Vec4 *v);
void VecAdd_13be20(Vec4 *d, Vec4 *a, Vec4 *b);
s32 DrawListWriteTexEnvPacket_148370(s32 g, u128 *p, Hdr *h);
s32 DrawListCommitTo_1489f0(s32 g, u128 *p);
/* (cut3d) typed particles, src/native/render/nr_api3d.h */
void nr_api3d_token(u32 id, u32 q[4]);
void nr_api3d_part_begin(void);
void nr_api3d_part_add(const void *pos, const void *scl, const void *corners, const void *uv, const void *col);
u32 nr_api3d_part_end(const u32 *src);
void nr_api3d_mat(u32 key, u32 static_key, const void *row82);   /* (cut3d2) typed constants */
void nr_api3d_mat_state(u32 key, int npairs, const void *pairs, const void *tex0);
int nr_api3d_mat_typed(u32 id);
s32 LightStateGetPacket_1428f0(s32 g, s32 *out);
}

extern "C" s32 EffQuadDrawNodes_1a7890(A *a, Node *n, Vec4 *m)
{
    Mtx4 mtx __attribute__((aligned(16)));
    u8 tmp[0x20] __attribute__((aligned(16)));
    Vec4 pos __attribute__((aligned(16)));
    Vec4 v120 __attribute__((aligned(16)));
    Vec4 scl __attribute__((aligned(16)));
    Vec4 v100 __attribute__((aligned(16)));
    Vec4 vF0 __attribute__((aligned(16)));
    Vec4 vE0 __attribute__((aligned(16)));
    s32 g;
    u128 *p;
    Hdr *h;
    Obj *obj;
    u128 *q;
    s32 flag;
    u32 nid;
    u128 *qm;
    u128 *qb;

    if (n == 0) {
        return 0;
    }
    g = GetDrawCtx_15de80();
    p = DrawListGetWritePtr_148a60(g);
    h = a->m8;
    MtxIdentityThunk_13d2e0(&mtx);
    mtx.r[0] = m[0];
    mtx.r[1] = m[1];
    mtx.r[2] = m[2];
    mtx.r[3] = m[3];
    /* the object matrix and the batch info: their rows are the draw's constants (keyed by these packets) */
    qm = p;
    p += nr_api3d_obj_matrix((u32)p, &mtx);
    obj = (Obj *)((u8 *)a + 0x10);
    MeshBuildParamInitMaybe_15c9b0(tmp);
    qb = p;
    p += obj->build(p, tmp);
    nr_api3d_part_begin();
    flag = n->mB0 >= 0;
    while (n != 0) {
        XformPairSumPos_19a1d0(n, &pos);
        XformPairSumRot_19a1b0(n, &v120);
        XformPairMulScale_19a190(n, &scl);
        XformPairMulColor_19a170(n, &v100);
        VecMul_13bd40(&v100, &v100, &m[4]);
        if (flag) {
            Vec4 *r = EffParticleGetMatrix_199f00(n);
            MtxMulPoint_13c890(&pos, r, &pos);
            scl.x *= VecLength_13d4a0(&r[0]);
            scl.y *= VecLength_13d4a0(&r[1]);
        } else {
            scl.x *= VecLength_13d4a0(&m[0]);
            scl.y *= VecLength_13d4a0(&m[1]);
        }
        scl.z = v120.z;
        XformPairSumUvOffset_19a150(n, &vE0);
        vE0.z = vE0.x;
        vE0.w = vE0.y;
        VecAdd_13be20(&vF0, (Vec4 *)((u8 *)a + 0x150), &vE0);
        nr_api3d_part_add(&pos, &scl, (u8 *)a + 0x130, &vF0, &v100);
        n = n->next;
    }
    q = p;
    p += DrawListWriteTexEnvPacket_148370(g, q, h);
    {
        u32 nsrc[8];
        s32 nlo;
        nsrc[0] = (u32)g;
        nsrc[1] = *(u32 *)((u8 *)g + 0x36B0);
        nsrc[2] = (u32)LightStateGetPacket_1428f0(g, &nlo);
        nsrc[3] = (u32)qm;
        nsrc[4] = (u32)qb;
        nsrc[5] = 0;
        nsrc[6] = p != q ? (u32)q : 0;
        if (p != q) {
            /* (cut3d2) typed constants: the material as TexEnvBuildDmaChainMaybe_14abb0 reads h (+0 the
             * static rows' packet, +4 its qwords, +6 the colour override flag, +0x20 the colour row) */
            const u8 *hm = (const u8 *)h;
            int ok = *(const s32 *)hm != 0 && *(const s16 *)(hm + 4) != 0;
            const u8 *env = *(const u8 *const *)(hm + 0x14);
            const u8 *node = *(const u8 *const *)(hm + 0xC);
            nr_api3d_mat((u32)q, ok ? *(const u32 *)hm : 0, ok && *(const s8 *)(hm + 6) != 0 ? hm + 0x20 : 0);
            /* (level 8) its GS state: the state block's 5 register writes, the texture node's TEX0 */
            if (env != 0 && (*(const u32 *)env & 0x7FFF) == 5 && (*(const u32 *)(env + 4) >> 26) == 0x4 &&
                *(const u32 *)(env + 8) == 0xE && *(const u32 *)(env + 12) == 0)
                nr_api3d_mat_state((u32)q, 5, env + 0x10, ok && node != 0 ? node + 0x38 : 0);
        }
        nsrc[7] = 0;
        nid = nr_api3d_part_end(nsrc);
    }
    if (nid != 0) {
        /* the material's GS state stays in the stream (twice, as the original), then the order
         * token of the typed draw: no microcode upload, no batch packet, no MSCAL */
        u32 q4[4] __attribute__((aligned(16)));
        if (!nr_api3d_mat_typed(nid)) {   /* (cut3d2) level 8: the record carries the state */
            rg_fl_sub_next((void *)g, (u32)(q));
            rg_fl_sub_next((void *)g, (u32)(q));
        }
        RG_FL_DRAW_NEXT(g, nid);   /* (emufinal mesh) the typed draw at the list cursor (C3) */
    }
    return DrawListCommitTo_1489f0(g, p);
}
