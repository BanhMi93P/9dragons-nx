/* nd_region_patch.h -- 256MB -> 32MB memory-region granularity for 9D Origin 0.3.61 (Unity 6000.3.27f1).
 *
 * Adapted from sd2-nx / cloverpit_nx (MIT).
 * All 21 sites verified in temp/libs/libunity.so (VA 0x0c1d69c .. 0x0c24c64).
 */
#ifndef ND_REGION_PATCH_H
#define ND_REGION_PATCH_H

#include <stdint.h>

typedef struct {
  uint32_t off;
  uint32_t from;
  uint32_t to;
} NdPatchWord;

static const NdPatchWord ND_REGION_WORDS[] = {
  { 0x0c1d69c, 0x12be0009, 0x12bfc009 }, /* mov w9, #0xfffffff -> #0x1ffffff */
  { 0x0c1d6ac, 0x92648d35, 0x92679935 }, /* and x21, x9, #0xfffffffffe000000 */
  { 0x0c1df2c, 0x52a20008, 0x52a04008 }, /* mov w8, #0x10000000 -> #0x02000000 */
  { 0x0c1f0a4, 0x52a20009, 0x52a04009 }, /* mov w9, #0x10000000 -> #0x02000000 */
  { 0x0c211dc, 0x52a20009, 0x52a04009 }, /* mov w9, #0x10000000 -> #0x02000000 */
  { 0x0c216a8, 0x12be000c, 0x12bfc00c }, /* mov w12, #0xfffffff -> #0x1ffffff */
  { 0x0c216e0, 0x92648d17, 0x92679917 }, /* and x23, x8, #0xfffffffffe000000 */
  { 0x0c22f14, 0xd35cdc33, 0xd359dc33 }, /* ubfx x19, x1, #25, #31 */
  { 0x0c22f1c, 0xd35cfd15, 0xd359fd15 }, /* lsr x21, x8, #25 */
  { 0x0c22fc0, 0x52a20008, 0x52a04008 }, /* mov w8, #0x10000000 -> #0x02000000 */
  { 0x0c231f0, 0xd35cfc28, 0xd359fc28 }, /* lsr x8, x1, #25 */
  { 0x0c23200, 0x92646c28, 0x92677828 }, /* and x8, x1, #0xfffffffe000000 */
  { 0x0c23208, 0xd35c9c2a, 0xd359902a }, /* ubfx x10, x1, #25, #12 */
  { 0x0c2321c, 0xd35cdc29, 0xd359dc29 }, /* ubfx x9, x1, #25, #31 */
  { 0x0c23220, 0xb25c6feb, 0xb25f7beb }, /* mov x11, #-0x200000000 */
  { 0x0c23224, 0xf2a2000b, 0xf2a0400b }, /* movk x11, #0x0200, lsl #16 */
  { 0x0c23268, 0xcb0a7108, 0xcb0a6508 }, /* sub x8, x8, x10, lsl #25 */
  { 0x0c2327c, 0xd368fc28, 0xd365fc28 }, /* lsr x8, x1, #37 */
  { 0x0c2328c, 0xd35c9c29, 0xd3599029 }, /* ubfx x9, x1, #25, #12 */
  { 0x0c24c4c, 0xd368fc28, 0xd365fc28 }, /* lsr x8, x1, #37 */
  { 0x0c24c64, 0xd35c9e89, 0xd3599289 }, /* ubfx x9, x20, #25, #12 */
};

#define ND_REGION_WORDS_N (sizeof(ND_REGION_WORDS) / sizeof(ND_REGION_WORDS[0]))
#define ND_REGION_GRANULARITY_MB 32

#endif /* ND_REGION_PATCH_H */
