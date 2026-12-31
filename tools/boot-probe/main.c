#include <stdint.h>
#include <psxgpu.h>
#include <psxetc.h>
#include <psxapi.h>
#include <psxpad.h>
#include <hwregs_c.h>
#include <psxspu.h>
static uint8_t pads[2][34];
static void fill(uint32_t color){
 // PS1 GP0 fill command, direct GPU writes without a DMA dependency.
 GPU_GP0=0x02000000|color; GPU_GP0=0;GPU_GP0=(240u<<16)|320;
}
static void pause(void){for(int i=0;i<90;i++)VSync(0);}
int main(void){
 /* Visible marker at main, before GPU library, audio and memory card init. */
 GPU_GP1=0x00000000;GPU_GP1=0x08000001;GPU_GP1=0x05000000;
 GPU_GP1=0x06000000|(0xc60u<<12)|0x260;
 GPU_GP1=0x07000000|(0x100u<<10)|0x10;
 fill(0x00204080);GPU_GP1=0x03000000;
 ResetGraph(0);
 DISPENV disp;DRAWENV draw;SetDefDispEnv(&disp,0,0,320,240);SetDefDrawEnv(&draw,0,0,320,240);
 PutDispEnv(&disp);PutDrawEnv(&draw);SetDispMask(1);
 fill(0x000000ff);DrawSync(0);pause(); // red: GPU ready
 SpuInit();fill(0x000080ff);DrawSync(0);pause(); // orange: SPU ready
 InitPAD(pads[0],34,pads[1],34);StartPAD();ChangeClearPAD(0);
 fill(0x00ffff00);DrawSync(0);pause(); // cyan: pad ready
 InitCARD(1);StartCARD();_bu_init();
 fill(0x00ff0000);DrawSync(0);pause(); // blue: memory card init ready
 int fd=open("bu00:YOMOTSU_PS_001",1);if(fd>=0)close(fd); // read open only, no writes.
 fill(0x0000ff00);DrawSync(0); // green: all library calls returned.
 for(;;)VSync(0);
}
