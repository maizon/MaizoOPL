#include <assert.h>
#include "../ee_core/include/maizo_igr_live_guard.h"
int main(void)
{
    mz_live_target_t target = {128, 10, 0, 4, 2, 1, 160, 49};
    mz_live_target_t changed = target;
    assert(mzLiveTargetEqual(&target, &changed));
    changed.bw++;
    assert(!mzLiveTargetEqual(&target, &changed));
    changed = target;
    changed.x++;
    assert(!mzLiveTargetEqual(&target, &changed));
    changed = target;
    changed.psm++;
    assert(!mzLiveTargetEqual(&target, &changed));
    for (unsigned bpp = 2; bpp <= 4; bpp++) {
        unsigned pixels = mzLiveChunkPixels(bpp);
        assert(pixels && (pixels * bpp) % 16u == 0);
        assert(6u + pixels * bpp / 16u <= 16u);
        assert(((160u % pixels) * bpp) % 16u == 0);
        assert(((320u % pixels) * bpp) % 16u == 0);
    }
    assert(mzLiveSeenOK(1, 0x185, 0));
    assert(!mzLiveSeenOK(1, 0x185, 1));
    assert(mzLiveSeenOK(1, 0x785, 1));
    assert(mzLiveSeenOK(2, 0x605, 0));
    assert(!mzLiveSeenOK(3, 0x605, 0));
    assert(!mzLiveSeenOK(0, 0x785, 1));
    assert(mzLivePathOK(0, 0, 0, 0, 0, 0, 0, 0x4000, 14));
    assert(!mzLivePathOK(8, 0, 0, 0, 0, 0, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0x10000, 0, 0, 0, 0, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0x100, 0, 0, 0, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0x100, 0, 0, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 4, 0, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 4, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 0x100, 0, 0x4000, 14));
    /* Bit 4 must not veto, and a pending W1C ch1 completion flag
     * must not block a PATH3 enqueue; DMA error bits must. */
    assert(mzLivePathOK(0, 0, 0, 0, 0, 0x10, 2, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 0, 0x2000, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 0, 0x8000, 0x4000, 14));
    /* Active paths must block: OPH (9), APATH PATH1/2/3 (10..11),
     * and the per-path queue bits P1Q/P2Q/P3Q (6..8). */
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 1u << 9, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 1u << 10, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 2u << 10, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 3u << 10, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 1u << 6, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 1u << 7, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 1u << 8, 0, 0x4000, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 0, 0, 0, 14));
    assert(!mzLivePathOK(0, 0, 0, 0, 0, 0, 0, 0x4000, 17));
    return 0;
}
