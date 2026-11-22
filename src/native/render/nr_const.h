/* SPDX-License-Identifier: CC0-1.0 */
/* Native renderer: a model draw's constant block, assembled on the EE side from what the game's builders hand
 * the renderer (docs/NATIVE-RENDER.md "Constants from the game"; nr_api3d.h):
 *
 *   CameraWriteViewPacket_148740    rows 0-19   (projection, screen)
 *   DrawPktBuildCameraMatrix_1486c0 rows 24-28  (view matrix)
 *   LightStateWritePacket_1484a0    rows 30-51  (lights, fog, material colours)
 *   VifPktUploadMatrix_148440 / nr_api3d_obj_matrix  rows 60-63 (object matrix; the object program
 *                                   nr_const_prog0 derives 64-75, 100-102, 111.z)
 *   model info (ModelMeshWriteVuHeaderMaybe_15b1d0 / ModelMeshMode1WriteVuHeaderMaybe_1646a0, nr_api3d_model_info)
 *                                   rows 76-79, 81, 42 (no packet)
 *   ModelBuildSkinMtxPacketMaybe_150390 (nr_api3d_skin)  the bone block (no packet)
 *   MeshMaterialBuildPkt_14ac90 / TexEnvBuildDmaChainMaybe_14abb0  rows 82-88
 *
 * The row numbers are the renderer's block layout (nr_vu1.h NRQ_*), the one the program the game wrote for VU1
 * used; nothing is read from VU memory and no VIF / VU1 runs.  A key no builder handed is a refused draw
 * (counted, not drawn).  The object program nr_const_prog0 is the transcription of the program the game uploads
 * to VU1 address 0 (listing in the doc), in the VU's arithmetic. */
#ifndef RG_NR_CONST_H
#define RG_NR_CONST_H

#include <stdint.h>

#include "nr_vu1.h"

#ifdef __cplusplus
extern "C" {
#endif

/* (cut3d5) the bone block: 256 rows, VU rows 688..943 (53 matrices below row 900, 11 from it up).  A skin index
 * i names row 900 + 2 i (a 16-bit add, then the 1024-row wrap): most indices are negative, the palette grows
 * DOWN from row 900 (the skin packet's UNPACK starts at 900 - 4 x bones), and a few models also use index 0 and
 * up (rows 900..: Insectron c029s.mds).  The block used to be rows 768..1023 (33 matrices below 900): boss
 * Albioth's body has 36 (rows 756..899) and was refused = never drawn.  Rows seen over the card library and
 * the prove set: 756..903 (exit line "skin records name bone rows"; tools/native/cut3d_refused.py). */
enum { NR_BONE_ROW0 = 688, NR_BONE_ROWS = 256 };

typedef struct nr_cblock {
    nr_qw c[NRQ_CONST_N];          /* VU qwords 0..111 */
    nr_qw bones[NR_BONE_ROWS];     /* VU qwords NR_BONE_ROW0.. (688..943) */
    uint8_t wr[NRQ_CONST_N];       /* qwords some scanned packet wrote */
    uint32_t bones_hi;             /* bone rows written: NR_BONE_ROW0 .. NR_BONE_ROW0 + bones_hi - 1 */
} nr_cblock;

/* the VU1 program at address 0 (MSCAL 0 after the object matrix upload):
 * normalised rotation 64-66, screen matrix 68-71, clip matrix 72-75, light
 * directions in object space 100-102, handedness 111.z */
void nr_const_prog0(nr_cblock *b);

#ifdef __cplusplus
}
#endif
#endif
