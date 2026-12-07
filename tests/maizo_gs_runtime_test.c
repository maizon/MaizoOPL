/* Host tests: IGR draw policy works ONLY for registered cooperative hooks. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "maizo_gs_runtime.h"

static void gif_primitive(uint8_t *buf, uint64_t prim)
{
    memset(buf, 0, 64);
    mzGifWrite64(buf, 1ULL | (1ULL << 15) | (1ULL << 60));
    mzGifWrite64(buf + 8, 0xeULL);
    mzGifWrite64(buf + 16, prim);
    mzGifWrite64(buf + 24, MZ_GS_PRIM);
}

int main(void)
{
    uint8_t buf[64] __attribute__((aligned(16)));
    const uint64_t tri = 3ULL | (1ULL << 6);
    mz_gs_dma_guard_t guard = {MZ_GS_PATH3_GIF_DMA, 1, 1, 0, 0};

    mzGsRuntimeReset();
    assert(!mzGsRuntimeCaps());
    assert(!mzGsRuntimeSetMode(MZ_DRAW_AA1, MZ_GS_FORCE_ON));
    gif_primitive(buf, tri);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == MZ_GS_DMA_SKIPPED);
    assert(mzGifRead64(buf + 16) == tri);
    assert(!mzGsRuntimeAttach(0));
    assert(!mzGsRuntimeAttach(64));
    assert(mzGsRuntimeAttach(MZ_DRAW_ALL));
    assert(!mzGsRuntimeSetMode(32, MZ_GS_FORCE_ON));
    assert(mzGsRuntimeSetMode(MZ_DRAW_SCANLINES, 3));
    assert(mzGsRuntimeMode(MZ_DRAW_SCANLINES) == 3);
    assert(!mzGsRuntimeSetMode(MZ_DRAW_SCANLINES, 4));
    assert(mzGsRuntimeSetMode(MZ_DRAW_SCANLINES, 0));
    assert(mzGsRuntimeSetMode(MZ_DRAW_AA1, MZ_GS_AA1_ADAPTIVE));
    assert(mzGsRuntimeMode(MZ_DRAW_AA1) == MZ_GS_AA1_ADAPTIVE);
    assert(!mzGsRuntimeSetMode(MZ_DRAW_AA1, 4));
    assert(mzGsRuntimeSetMode(MZ_DRAW_AA1, MZ_GS_FORCE_ON));
    assert(mzGsRuntimeMode(MZ_DRAW_AA1) == MZ_GS_FORCE_ON);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == 0);
    assert(mzGifRead64(buf + 16) == (tri | 128ULL));
    assert(mzGsRuntimeAccepted() == 1);

    /* All other backends use the same policy only when selected. */
    guard.path = MZ_GS_PATH2_VIF1;
    memset(buf, 0, sizeof(buf));
    {
        uint32_t cmd = (0x51u << 24) | 2u;
        memcpy(buf + 12, &cmd, 4);
    }
    mzGifWrite64(buf + 16, 1ULL | (1ULL << 15) | (1ULL << 60));
    mzGifWrite64(buf + 24, 0xeULL);
    mzGifWrite64(buf + 32, tri);
    mzGifWrite64(buf + 40, MZ_GS_PRIM);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH2_VIF1, buf, 48, &guard, 0, 0) == 0);
    assert(mzGifRead64(buf + 32) == (tri | 128ULL));

    /* Exercise the ACTUAL runtime PATH2 dispatcher with a mixed
     * VIF1 stream: STCYCL + UNPACK + MSCAL + DIRECT. The legacy
     * NOP+DIRECT-only backend cannot parse this legal layout. */
    memset(buf, 0, sizeof(buf));
    {
        uint32_t cmd;
        cmd = (0x01u << 24) | 0x0101u;
        memcpy(buf, &cmd, 4);
        cmd = (0x6cu << 24) | (1u << 16) | 0x03fcu;
        memcpy(buf + 4, &cmd, 4);
        /* 16 bytes of VU1 payload are intentionally opaque. */
        memset(buf + 8, 0xa5, 16);
        cmd = (0x14u << 24) | 0x0080u; /* MSCAL */
        memcpy(buf + 24, &cmd, 4);
        cmd = (0x50u << 24) | 2u; /* DIRECT QWC2 */
        memcpy(buf + 28, &cmd, 4);
    }
    mzGifWrite64(buf + 32, 1ULL | (1ULL << 15) | (1ULL << 60));
    mzGifWrite64(buf + 40, 0xeULL);
    mzGifWrite64(buf + 48, 3ULL); /* opaque triangle, ABE=0 */
    mzGifWrite64(buf + 56, MZ_GS_PRIM);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH2_VIF1, buf, 64, &guard, 0, 0) == MZ_GS_DMA_OK);
    assert(mzGifRead64(buf + 48) == (3ULL | 128ULL));
    for (int i = 8; i < 24; i++)
        assert(buf[i] == 0xa5);
    assert(mzGsRuntimeAccepted() == 3);

    guard.path = MZ_GS_PATH1_XGKICK;
    gif_primitive(buf, tri);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH1_STAGING, buf, 32, &guard, 0, 0) == 0);
    assert(mzGifRead64(buf + 16) == (tri | 128ULL));

    /* GAME mode leaves newly submitted packets unchanged; no false
     * guarantee that earlier packets inside the GS were rolled back. */
    assert(mzGsRuntimeSetMode(MZ_DRAW_AA1, MZ_GS_KEEP));
    gif_primitive(buf, tri);
    guard.path = MZ_GS_PATH3_GIF_DMA;
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == MZ_GS_DMA_SKIPPED);
    assert(mzGifRead64(buf + 16) == tri);

    /* Three consecutive malformed owned buffers auto-disable the
     * registration; game rendering must continue without patching. */
    assert(mzGsRuntimeSetMode(MZ_DRAW_AA1, MZ_GS_FORCE_ON));
    memset(buf, 0, sizeof(buf));
    mzGifWrite64(buf, 10ULL | (1ULL << 15) | (1ULL << 60));
    mzGifWrite64(buf + 8, 0xeULL);
    for (int i = 0; i < 3; i++)
        assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 16, &guard, 0, 0) == MZ_GS_DMA_BAD_PACKET);
    assert(!mzGsRuntimeCaps());
    assert(mzGsRuntimeFailures() == 3u); /* failure telemetry survives detach */
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 16, &guard, 0, 0) == MZ_GS_DMA_SKIPPED);
    assert(!mzGsRuntimeAttach(MZ_DRAW_ALL)); /* no auto reattach after failure */
    mzGsRuntimeReset();
    assert(!mzGsRuntimeCaps() && mzGsRuntimeMode(MZ_DRAW_BILINEAR) == 0);
    assert(mzGsRuntimeAttach(MZ_DRAW_BILINEAR | MZ_DRAW_SCANLINES));
    assert(mzGsRuntimeMode(MZ_DRAW_BILINEAR) == MZ_GS_KEEP);
    assert(mzGsRuntimeSetMode(MZ_DRAW_BILINEAR, MZ_GS_TRILINEAR));
    assert(mzGsRuntimeSetMode(MZ_DRAW_SCANLINES, 2));
    assert(mzGsRuntimeAttach(MZ_DRAW_BILINEAR));
    assert(mzGsRuntimeMode(MZ_DRAW_BILINEAR) == MZ_GS_TRILINEAR);
    assert(mzGsRuntimeMode(MZ_DRAW_SCANLINES) == 0);
    mzGsRuntimeReset();
    assert(mzGsRuntimeAttach(MZ_DRAW_ALL));
    assert(mzRuntimeModes == 0);
    {
        mz_gs_gif_policy_t p;
        assert(mzGsRuntimeSetMode(MZ_DRAW_LOD, 1));
        assert(!mzGsRuntimeSetMode(MZ_DRAW_LOD, 3));
        assert(mzGsRuntimeSetMode(MZ_DRAW_BILINEAR, 3));
        mzGsRuntimeGetPolicyMasked(&p, MZ_DRAW_LOD);
        assert(p.bilinear == 4);
        mzGsRuntimeGetPolicyMasked(&p, MZ_DRAW_BILINEAR);
        assert(p.bilinear == 3);
        mzGsRuntimeGetPolicy(&p);
        assert(p.bilinear == 7);
        assert(mzGsRuntimeAttach(MZ_DRAW_LOD));
        assert(mzGsRuntimeMode(MZ_DRAW_LOD) == 1);
        mzGsRuntimeReset();
        assert(mzGsRuntimeAttach(MZ_DRAW_ALL));
        assert(mzGsRuntimeMode(MZ_DRAW_LOD) == 0);
    }
    /* Generic fog is independent of engine identity. Explicit adapter
     * registration, original pass-through, mask and engine ownership. */
    mzGsRuntimeReset();
    assert(!mzGsEffectSet(MZ_EFFECT_FOG, MZ_EFFECT_OFF));
    assert(mzGsRuntimeAttach(MZ_DRAW_FOG));
    assert(mzGsEffectCaps() == (1u << MZ_EFFECT_FOG));
    assert(!mzGsEffectSet(MZ_EFFECT_FOG, MZ_EFFECT_REDUCED));
    assert(mzGsEffectSet(MZ_EFFECT_FOG, MZ_EFFECT_OFF));
    gif_primitive(buf, tri | 32ULL);
    guard.path = MZ_GS_PATH3_GIF_DMA;
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == 0);
    assert(mzGifRead64(buf + 16) == tri);
    assert(mzRuntimeMetrics.edits.fog_changes == 1);
    guard.path = MZ_GS_PATH2_VIF1;
    memset(buf, 0, sizeof(buf));
    {
        uint32_t cmd = (0x50u << 24) | 2u;
        memcpy(buf + 12, &cmd, 4);
    }
    mzGifWrite64(buf + 16, 1ULL | (1ULL << 15) | (1ULL << 60));
    mzGifWrite64(buf + 24, 14);
    mzGifWrite64(buf + 32, tri | 32ULL);
    mzGifWrite64(buf + 40, MZ_GS_PRIM);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH2_VIF1, buf, 48, &guard, 0, 0) == 0);
    assert(mzGifRead64(buf + 32) == tri);
    guard.path = MZ_GS_PATH1_XGKICK;
    gif_primitive(buf, tri | 32ULL);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH1_STAGING, buf, 32, &guard, 0, 0) == 0);
    assert(mzGifRead64(buf + 16) == tri);
    guard.path = MZ_GS_PATH3_GIF_DMA;
    assert(mzRuntimeMetrics.edits.fog_changes == 3);
    gif_primitive(buf, tri | 32ULL);
    assert(mzGsRuntimeSubmitMasked(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0, MZ_DRAW_AA1) == MZ_GS_DMA_SKIPPED);
    assert(mzGifRead64(buf + 16) == (tri | 32ULL));
    assert(mzGsEffectSet(MZ_EFFECT_FOG, MZ_EFFECT_ORIGINAL));
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == MZ_GS_DMA_SKIPPED);
    assert(mzGifRead64(buf + 16) == (tri | 32ULL));
    mzGsRuntimePublish(1);
    assert(mzGsEffectsAttach(1u << MZ_EFFECT_FOG, 0));
    assert(mzGsEffectSet(MZ_EFFECT_FOG, MZ_EFFECT_OFF));
    assert(mzGsEffectGet(MZ_EFFECT_FOG) == MZ_EFFECT_OFF);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == MZ_GS_DMA_SKIPPED);
    assert(mzGifRead64(buf + 16) == (tri | 32ULL)); /* no duplicate route */
    /* New menu intent cannot manufacture permission or patch unknown
     * data. Late certified attach consumes pending policy; OFF cancels. */
    mzGsRuntimeReset();
    mzGsRuntimePublish(1);
    mzGsDrawRequest(0, MZ_INTENT_FORCE);
    mzGsDrawRequest(1, MZ_INTENT_AUTO);
    mzGsEffectRequest(MZ_EFFECT_FOG, MZ_INTENT_FORCE);
    assert(!mzGsRuntimeCaps() && !mzRuntimeModes && !mzGsShared->effect_modes);
    assert(mzIntentGet(mzGsShared->draw_intents, 0) == MZ_INTENT_FORCE);
    gif_primitive(buf, tri | 32ULL);
    assert(mzGsRuntimeSubmit(MZ_SUBMIT_PATH3_NORMAL, buf, 32, &guard, 0, 0) == MZ_GS_DMA_SKIPPED);
    assert(mzGifRead64(buf + 16) == (tri | 32ULL));
    assert(mzGsRuntimeAttach(MZ_DRAW_AA1 | MZ_DRAW_FOG));
    assert(mzGsRuntimeMode(MZ_DRAW_AA1) == MZ_GS_AA1_ADAPTIVE);
    assert(!mzGsRuntimeMode(MZ_DRAW_BILINEAR));
    assert(mzEffectMode(mzGsShared->effect_modes, MZ_EFFECT_FOG) == MZ_EFFECT_OFF);
    /* The native owner is reserved before an override; even a new
     * registration cannot duplicate it. */
    mzGsShared->native_owned |= MZ_DRAW_BILINEAR | (1u << (8 + MZ_EFFECT_FOG));
    mzGsDrawRequest(1, MZ_INTENT_FORCE);
    mzGsEffectRequest(MZ_EFFECT_FOG, MZ_INTENT_FORCE);
    assert(mzGsRuntimeAttach(MZ_DRAW_ALL));
    assert(!mzGsRuntimeMode(MZ_DRAW_BILINEAR));
    assert(!mzEffectMode(mzGsShared->effect_modes, MZ_EFFECT_FOG));
    assert(!mzGsRuntimeSetMode(MZ_DRAW_BILINEAR, 1));
    assert(!mzGsEffectSet(MZ_EFFECT_FOG, MZ_EFFECT_OFF));
    mzGsShared->native_owned = 0;
    mzGsDrawRequest(1, MZ_INTENT_FORCE);
    assert(mzGsRuntimeMode(MZ_DRAW_BILINEAR) == MZ_GS_FORCE_ON);
    mzGsDrawRequest(1, MZ_INTENT_OFF);
    assert(!mzGsRuntimeMode(MZ_DRAW_BILINEAR));
    for (unsigned i = 0; i < 3; i++)
        mzGsRuntimeRecord(MZ_GS_DMA_BAD_PACKET);
    mzGsDrawRequest(0, MZ_INTENT_FORCE);
    assert(!mzGsRuntimeCaps() && !mzRuntimeModes);
    assert(!mzGsRuntimeAttach(MZ_DRAW_ALL));
    mzGsRuntimeReset();
    assert(!mzGsShared->draw_intents && !mzGsShared->effect_intents && !mzGsShared->native_owned);
    puts("MAIZO GS runtime: opt-in PATH1/PATH2/PATH3, pending intent and fallback PASS");
    return 0;
}
