#include <stdint.h>
#include <string.h>
#include <psxgpu.h>
#include <psxetc.h>
#include <psxspu.h>
#include <psxcd.h>
#include <hwregs_c.h>
#include "../../src/sfx_data.h"
static uint32_t readback[sizeof(sfx_caught)/4] __attribute__((aligned(4)));
static int envmax,matched,dma_read,cdtracks,cdplay,cdinit;
static unsigned ctrl,master,voice,rate,addr,status,env_after;
static int font;
static void wait(int n){for(int i=0;i<n;i++)VSync(0);}
static void fill(uint32_t color){GPU_GP0=0x02000000|color;GPU_GP0=0;GPU_GP0=(240u<<16)|320;}
static void screen(uint32_t bg,const char *message){DrawSync(0);fill(bg);FntPrint(font,"%s",message);FntFlush(font);DrawSync(0);}
static int complete(void){
 for(int i=0;i<6;i++){wait(1);if(!(DMA_CHCR(DMA_SPU)&0x01000000u)&&!(SPU_STAT&0x0400u))return 1;}
 DMA_CHCR(DMA_SPU)=0x00000201;return 0;
}
int main(void){
 ResetGraph(0);
 DISPENV disp;DRAWENV draw;SetDefDispEnv(&disp,0,0,320,240);SetDefDrawEnv(&draw,0,0,320,240);PutDispEnv(&disp);PutDrawEnv(&draw);SetDispMask(1);
 FntLoad(640,0);font=FntOpen(12,12,296,215,0,350);
 screen(0x00101050,"AUDIO CHECK\n\nSPU SAMPLE\nLISTEN FOR THREE SOUNDS");
 SpuInit();SPU_KEY_OFF1=0xffff;SPU_KEY_OFF2=0xff;wait(2);
 SPU_CTRL=0xc001;SPU_MASTER_VOL_L=SPU_MASTER_VOL_R=0x3fff;SPU_CD_VOL_L=SPU_CD_VOL_R=0;
 SpuSetTransferMode(SPU_TRANSFER_BY_DMA);SpuSetTransferStartAddr(0x3000);SpuWrite((const uint32_t*)sfx_caught,sizeof(sfx_caught));
 complete();SPU_CTRL&=~0x30;wait(2);
 memset(readback,0xa5,sizeof(readback));SpuSetTransferStartAddr(0x3000);SpuRead(readback,sizeof(readback));
 dma_read=complete();SPU_CTRL&=~0x30;wait(2);
 for(unsigned i=0;i<sizeof(sfx_caught);i++)matched+=((const uint8_t*)readback)[i]==sfx_caught[i];
 // Voice 1, not voice 0, with explicit loop address and key delays.
 SPU_CH_FREQ(1)=getSPUSampleRate(11025);SPU_CH_ADDR(1)=getSPUAddr(0x3000);SPU_CH_LOOP_ADDR(1)=getSPUAddr(0x3000);
 SPU_CH_VOL_L(1)=SPU_CH_VOL_R(1)=0x3800;SPU_CH_ADSR1(1)=0x000f;SPU_CH_ADSR2(1)=0;
 wait(2);
 for(int i=0;i<3;i++){
  SPU_KEY_ON1=2;
  for(int j=0;j<43;j++){wait(1);int env=SPU_CH_ADSR_VOL(1);if(env>envmax)envmax=env;}
  SPU_KEY_OFF1=2;wait(16);
 }
 ctrl=SPU_CTRL;master=SPU_MASTER_VOL_L;voice=SPU_CH_VOL_L(1);rate=SPU_CH_FREQ(1);addr=SPU_CH_ADDR(1);status=SPU_STAT;env_after=SPU_CH_ADSR_VOL(1);
 screen(0x00501010,"CD AUDIO CHECK\n\nLISTEN FOR THREE BEEPS");
 // Separate Red Book CD audio path (not an SPU sample).
 SPU_KEY_OFF1=0xffff;SPU_KEY_OFF2=0xff;SPU_CTRL=0xc001;SPU_CD_VOL_L=SPU_CD_VOL_R=0x7fff;
 cdinit=CdInit();
 if(cdinit){
  CdlLOC toc[100];cdtracks=CdGetToc(toc);
  if(cdtracks>=2){
   uint8_t mode=CdlModeDA|CdlModeAP;
   CdlATV mix={128,0,128,0};CdMix(&mix);SPU_CTRL=0xc001;SPU_CD_VOL_L=SPU_CD_VOL_R=0x7fff;CdControlB(CdlDemute,0,0);
   CdControlB(CdlSetmode,&mode,0);CdControlB(CdlSetloc,&toc[1],0);
   cdplay=CdControlB(CdlPlay,0,0);wait(300);CdControlB(CdlPause,0,0);
  }
 }
 wait(30);
 DrawSync(0);fill(0x00101010);
 FntPrint(font,"AUDIO CHECK RESULT\n\nSPU DMA READ: %d\nBYTES MATCH: %d/%d\nMAX ENVX: %04X\nCTRL: %04X STAT: %04X\nMASTER: %04X VOICE: %04X\nPITCH: %04X ADDR: %04X\nENVX AFTER: %04X\n\nCD INIT: %d TRACKS: %d\nCD PLAY: %d\n\nPLEASE TAKE A SCREENSHOT.",dma_read,matched,(int)sizeof(sfx_caught),envmax,ctrl,status,master,voice,rate,addr,env_after,cdinit,cdtracks,cdplay);
 FntFlush(font);DrawSync(0);for(;;)VSync(0);
}
