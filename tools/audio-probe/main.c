#include <stdint.h>
#include <psxgpu.h>
#include <psxetc.h>
#include <psxspu.h>
#include <hwregs_c.h>
#include "../../src/sfx_data.h"
static void fill(uint32_t color){GPU_GP0=0x02000000|color;GPU_GP0=0;GPU_GP0=(240u<<16)|320;}
static void wait(int frames){for(int i=0;i<frames;i++)VSync(0);}
static void key(int ch,int on){SpuSetKey(on,1u<<ch);}
static void voice(int ch,int at){key(ch,0);SPU_CH_FREQ(ch)=getSPUSampleRate(11025);SPU_CH_ADDR(ch)=getSPUAddr(at);SPU_CH_VOL_L(ch)=0x2800;SPU_CH_VOL_R(ch)=0x2800;SPU_CH_ADSR1(ch)=0x00ff;SPU_CH_ADSR2(ch)=0;}
static void play_sample(int at){voice(0,at);for(int i=0;i<3;i++){key(0,1);wait(45);key(0,0);wait(15);}}
int main(void){
 ResetGraph(0);DISPENV disp;DRAWENV draw;SetDefDispEnv(&disp,0,0,320,240);SetDefDrawEnv(&draw,0,0,320,240);PutDispEnv(&disp);PutDrawEnv(&draw);SetDispMask(1);
 SpuInit();SpuSetCommonMasterVolume(0x3500,0x3500);SPU_CTRL=0xc000;
 fill(0x000000ff);wait(15);
 // Red: hardware noise generator, no sample upload.
 voice(0,0x1000);SPU_NOISE_MODE1=1;SPU_CTRL=0xc000|(36<<8);
 for(int i=0;i<3;i++){key(0,1);wait(20);key(0,0);wait(40);}
 SPU_NOISE_MODE1=0;SPU_CTRL=0xc000;
 // Blue: native DMA sample, with bounded completion.
 fill(0x00ff0000);
 SpuSetTransferMode(SPU_TRANSFER_BY_DMA);SpuSetTransferStartAddr(0x2000);SpuWrite((const uint32_t*)sfx_caught,sizeof(sfx_caught));
 int done=0;for(int i=0;i<6;i++){wait(1);if(!(DMA_CHCR(DMA_SPU)&0x01000000u)&&!(SPU_STAT&0x0400u)){done=1;break;}}
 if(!done){DMA_CHCR(DMA_SPU)=0x00000201;fill(0x0000ffff);}
 SPU_CTRL&=~0x30;
 if(done)play_sample(0x2000);else wait(180);
 // Green: direct 64-byte FIFO with deliberate VBlank pacing.
 fill(0x0000ff00);for(unsigned off=0;off<sizeof(sfx_caught);off+=64){
  SPU_CTRL&=~0x30;SPU_ADDR=getSPUAddr(0x4000+off);
  for(int i=0;i<64;i+=2)SPU_DATA=(uint16_t)sfx_caught[off+i]|((uint16_t)sfx_caught[off+i+1]<<8);
  SPU_CTRL=(SPU_CTRL&~0x30)|0x10;wait(1);SPU_CTRL&=~0x30;
 }
 play_sample(0x4000);
 // White: finished.
 fill(0x00ffffff);for(;;)VSync(0);
}
