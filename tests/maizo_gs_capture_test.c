#include <assert.h>
#include <stdio.h>
#include "../ee_core/include/maizo_gs_capture.h"

int main(void)
{
    const unsigned common = (1u << 0) | (1u << 2);
    assert(!mzGsCaptureReady(0, common));

    /* Circuit 1 is not ready until both its framebuffer and display are
     * observed, even when the CRTC setup itself was captured. */
    assert(!mzGsCaptureReady(1, common | (1u << 8)));
    assert(!mzGsCaptureReady(1, common | (1u << 7)));
    assert(mzGsCaptureReady(1, common | (1u << 7) | (1u << 8)));

    /* Disabled-circuit writes are not required. */
    assert(mzGsCaptureReady(2, common | (1u << 9) | (1u << 10)));
    assert(!mzGsCaptureReady(2, common | (1u << 10)));
    assert(!mzGsCaptureReady(3, common | (1u << 7) | (1u << 8)));
    assert(mzGsCaptureReady(3, common | (1u << 7) | (1u << 8) |
                                      (1u << 9) | (1u << 10)));
    puts("MAIZO transient GS capture requires complete enabled scanout state: PASS");
    return 0;
}
