#pragma once
/* Optional native startup trace. No effect in the normal release. */
#ifdef YOMOTSU_BOOT_TRACE
#include <psxgpu.h>
#include <psxetc.h>
#include <hwregs_c.h>
static inline void boot_trace(unsigned rgb) {
    GPU_GP0=0x02000000u|rgb;
    GPU_GP0=0;
    GPU_GP0=(240u<<16)|320u;
    GPU_GP1=0x03000000u;
    for(int i=0;i<90;i++) VSync(0);
}
#else
#define boot_trace(rgb) ((void)0)
#endif
