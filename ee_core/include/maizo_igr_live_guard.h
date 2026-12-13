/* Idle sample is not proof of ownership of internal GS transfer state. */
#ifndef MZ_IGR_LIVE_GUARD_H
#define MZ_IGR_LIVE_GUARD_H
#include "maizo_igr_pipeline.h"
/* A LIVE paint pass is valid only for the complete target geometry.
 * The same base pointer can be reused with a different stride, pixel
 * format, display crop, or scale, so BP alone is not a frame identity. */
typedef struct
{
    uint32_t bp, bw, psm, bpp, sx, sy, x, y;
} mz_live_target_t;
static inline int mzLiveTargetEqual(const mz_live_target_t *a,
                                    const mz_live_target_t *b)
{
    return a && b && a->bp == b->bp && a->bw == b->bw &&
           a->psm == b->psm && a->bpp == b->bpp &&
           a->sx == b->sx && a->sy == b->sy &&
           a->x == b->x && a->y == b->y;
}
/* Six QW of GIF setup leave ten QW for pixels in one atomic FIFO packet.
 * Keep each width QW-aligned while reducing per-packet MMIO overhead. */
static inline unsigned mzLiveChunkPixels(unsigned bpp)
{
    return bpp == 2u ? 80u : bpp == 3u ? 48u :
                         bpp == 4u     ? 40u :
                                         0u;
}
/* Raw PMODE/SMODE2 plus each enabled circuit's DISPFB and DISPLAY.
 * Filter transactions also need both circuits for exact restoration. */
static inline int mzLiveSeenOK(uint32_t pmode, uint32_t seen, int both)
{
    unsigned en = pmode & 3u, need = 5u;
    if (!en)
        return 0;
    if (both || (en & 1u))
        need |= (1u << 7) | (1u << 8);
    if (both || (en & 2u))
        need |= (1u << 9) | (1u << 10);
    return (seen & need) == need;
}
static inline int mzLivePathOK(uint32_t dctrl, uint32_t enable,
                               uint32_t ch1, uint32_t ch2, uint32_t vif,
                               uint32_t gif, uint32_t stat, uint32_t csr,
                               unsigned qwc)
{
    /* GIF readiness is gated by OPH/APATH (bits 9..11) and the
     * per-path queue bits P1Q/P2Q/P3Q (bits 6..8), all inside the
     * 0x1fe0 mask, plus M3R/M3P/PSE (bits 0..3) via mzIgrFifoFits.
     * Bit 4 is not part of that gate in the proven pipeline masks
     * (documented as reserved/idle depending on the GS manual
     * revision), so it must not veto an otherwise idle FIFO; FQC
     * occupancy and CSR FIFO state remain checked separately.
     * D_STAT bits 1/2 are W1C DMA completion flags games routinely
     * leave pending; they do not block a CPU FIFO enqueue and are
     * preserved untouched (mzIgrSafePath likewise rejects only the
     * DMA error bits 13..15, as does this check). */
    return !(dctrl & 12u) && !(enable & 0x10000u) &&
           !(gif & 0x1f001fe0u) && !(vif & 0x1f803f0fu) &&
           !((ch1 | ch2) & 0x100u) && !(stat & 0xe000u) &&
           mzIgrGsFifoEmpty(csr) && mzIgrFifoFits(gif, qwc);
}
#endif
