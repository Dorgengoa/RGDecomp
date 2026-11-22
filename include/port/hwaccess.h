/* Address-literal accessors (PLAN.md transform 5, docs/HWBUS.md).
 *
 * The `hwaccess` ingest stage (tools/stages/hwaccess.py) rewrites the game's
 * literal-address idioms into these spellings and includes this header in
 * each file it changes.  Freestanding: no system headers (game files declare
 * their own libc prototypes); the hw_* functions live in src/ps2/hwbus.
 *
 *   *(volatile T *)0x1000xxxx         ->  ((T)HW_R32(0x1000xxxxu))      rvalue
 *   *(volatile T *)A = v;             ->  HW_W32(A, v);                 store
 *   *(volatile T *)A op= v;           ->  HW_W32(A, (T)HW_R32(A) op (v));
 *   (T *)0x7000xxxx                   ->  (T *)PS2_SPR(0xxxxx)           scratchpad
 *   p & 0x0FFFFFFF  (DMA address)     ->  (p)                            identity
 *   p | 0x20000000  (uncached)        ->  (p)                            identity
 *   p | 0x30000000  (uncached accel.) ->  (p)                            identity
 *   *(T *)0x5273C2  (overlay memory)  ->  (*(T *)((unsigned char *)D_00527020 + 0x3A2))
 *   T0 / GS privileged / VIF1_FBRST  ->  (emurt gsin 2026-11-20) no compiled game file reads or writes one
 *                                      (tools/native/hw_census.py static: 0 accessor sites).  The game's frame clock
 *                                      is the logic-time call rg_logic_t0_count / _set_count / _set_mode (declared
 *                                      below, called by name), the display port/rg_disp.h, the field parity
 *                                      nr_vsync_field.  The stage leaves GS privileged / VIF1_FBRST accesses as the
 *                                      generic HW_R64 / HW_W64 / HW_W32 above (the oracle bus, src/ps2/hwbus, serves
 *                                      them in the oracle and test builds).
 *
 * The mirror/mask sites are the identity on purpose: in the i686 build a DMA
 * address IS the host pointer (docs/DMAC.md "Address mapping", host mode), so
 * stripping or adding segment bits would corrupt it.  Since 2026-10-25 (D9 gate
 * `native_only.addr_census`) the stage strips them to the operand; the
 * PS2_PHYS / PS2_UNCACHED / PS2_UCAB markers below stay defined (identity) for
 * hand-written code, and the stage's HWACCESS.tsv lists every stripped site.
 */
#ifndef RG_PORT_HWACCESS_H
#define RG_PORT_HWACCESS_H

#ifdef __cplusplus
extern "C" {
#endif

unsigned char      hw_r8(unsigned int addr);
unsigned short     hw_r16(unsigned int addr);
unsigned int       hw_r32(unsigned int addr);
unsigned long long hw_r64(unsigned int addr);
void               hw_r128(unsigned int addr, void *out16);
void hw_w8(unsigned int addr, unsigned char v);
void hw_w16(unsigned int addr, unsigned short v);
void hw_w32(unsigned int addr, unsigned int v);
void hw_w64(unsigned int addr, unsigned long long v);
void hw_w128(unsigned int addr, const void *in16);
unsigned char *hw_spr_base(void);
void *rg_ovl_data_ptr(const char *ovl, const char *sym, unsigned int sym_addr,
                      unsigned int off);
/* the game's timer-0 frame clock over native logic time (src/native/threads/rg_logic_time.c; called by name) */
unsigned int rg_logic_t0_count(void);
void rg_logic_t0_set_count(unsigned int v);
void rg_logic_t0_set_mode(unsigned int mode);

#ifdef __cplusplus
}
#endif

#define HW_R8(a)     hw_r8((unsigned int)(a))
#define HW_R16(a)    hw_r16((unsigned int)(a))
#define HW_R32(a)    hw_r32((unsigned int)(a))
#define HW_R64(a)    hw_r64((unsigned int)(a))
#define HW_W8(a, v)  hw_w8((unsigned int)(a), (unsigned char)(v))
#define HW_W16(a, v) hw_w16((unsigned int)(a), (unsigned short)(v))
#define HW_W32(a, v) hw_w32((unsigned int)(a), (unsigned int)(v))
#define HW_W64(a, v) hw_w64((unsigned int)(a), (unsigned long long)(v))
#ifdef RG_PORT_U128_H
static inline rg_u128 hw_r128v_(unsigned int a) { rg_u128 r; hw_r128(a, &r); return r; }
#define HW_R128(a)    hw_r128v_((unsigned int)(a))
#define HW_W128(a, v) do { rg_u128 hw_t_ = (rg_u128)(v); hw_w128((unsigned int)(a), &hw_t_); } while (0)
#endif

/* scratchpad: offset into the DMAC model's 16 KB SPR (a host pointer) */
#define PS2_SPR(off) ((void *)(hw_spr_base() + ((unsigned int)(off) & 0x3FFFu)))
/* segment mirrors / masks on DMA addresses: identity in host mode */
#define PS2_PHYS(p)     (p)
#define PS2_UNCACHED(p) (p)
#define PS2_UCAB(p)     (p)

/* MAIN reading/writing overlay memory by literal address.  `ovl` is the
 * overlay name, `sym` the overlay symbol that holds the address (from
 * config/<ovl>.symbols.txt / names.txt), `symaddr` its retail address and
 * `off` the byte offset into it.  An lvalue.  The OVERLAY MANAGER must
 * resolve it (hwbus_set_ovl_resolver): host address of `sym` while `ovl` is
 * resident; otherwise the access goes to a scratch slot and is reported. */
#define RG_OVL_DATA(T, ovl, sym, symaddr, off) \
    (*(T *)rg_ovl_data_ptr(#ovl, #sym, (unsigned int)(symaddr), (unsigned int)(off)))

#endif
