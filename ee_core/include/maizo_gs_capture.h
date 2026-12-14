/* Pure readiness check for the transient CRTC recorder. */
#ifndef MAIZO_GS_CAPTURE_H
#define MAIZO_GS_CAPTURE_H
#include <stdint.h>

static inline int mzGsCaptureReady(uint64_t pmode, uint32_t seen)
{
    unsigned en = (unsigned)pmode & 3u;
    unsigned need = (1u << 0) | (1u << 2); /* PMODE + SMODE2 */
    if (!en)
        return 0;
    if (en & 1u)
        need |= (1u << 7) | (1u << 8); /* DISPFB1 + DISPLAY1 */
    if (en & 2u)
        need |= (1u << 9) | (1u << 10); /* DISPFB2 + DISPLAY2 */
    return (seen & need) == need;
}
#endif
