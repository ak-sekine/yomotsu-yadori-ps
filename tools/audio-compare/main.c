#include <stdint.h>
#include <string.h>
#include <psxgpu.h>
#include <psxetc.h>
#include <psxspu.h>
#include <hwregs_c.h>
#include "../../src/sfx_data.h"
#define SAMPLE_BYTES sizeof(sfx_caught)
#define SAMPLE_ADDR 0x3000
#define PATTERN_A 0x6000
#define PATTERN_B 0x6040
static uint32_t readback[SAMPLE_BYTES/4] __attribute__((aligned(4)));
static uint32_t pattern[16] __attribute__((aligned(4)));
typedef struct {int match,zero,sentinel,first,got; unsigned sum;} Result;
typedef struct {int write,read,status_before,status_after,env,ended;Result result;} Phase;
static Phase sample,manual,dma;
static int font;
static void wait(int n){for(int i=0;i<n;i++)VSync(0);}
static void fill(uint32_t color){GPU_GP0=0x02000000|color;GPU_GP0=0;GPU_GP0=(240u<<16)|320;}
static void screen(uint32_t bg,const char *message){DrawSync(0);fill(bg);FntPrint(font,"%s",message);FntFlush(font);DrawSync(0);}
static int complete(void){
 for(int i=0;i<6;i++){wait(1);if(!(DMA_CHCR(DMA_SPU)&0x01000000u)&&!(SPU_STAT&0x0400u))return 1;}
 DMA_CHCR(DMA_SPU)=0x00000201;return 0;
}
static int write_dma(int at,const void *src,int n){
 SpuSetTransferMode(SPU_TRANSFER_BY_DMA);SpuSetTransferStartAddr(at);
 int count=SpuWrite((const uint32_t*)src,n);
 int ok=complete();SPU_CTRL&=~0x30;wait(2);
 return ok&&count==n;
}
static int write_manual(int at,const uint8_t *src){
 SPU_CTRL&=~0x30;wait(1);SPU_ADDR=getSPUAddr(at);
 for(int i=0;i<64;i+=2)SPU_DATA=(uint16_t)src[i]|((uint16_t)src[i+1]<<8);
 SPU_CTRL=(SPU_CTRL&~0x30)|0x10;
 wait(1);int ok=!(SPU_STAT&0x400);SPU_CTRL&=~0x30;wait(1);return ok;
}
static void read_compare(Phase *p,int at,const uint8_t *expected,int n){
 unsigned saved=BUS_SPU_CFG;
 memset(readback,0xa5,n);
 SPU_CTRL&=~0x30;wait(1);
 // Apply only documented read timing field, preserving all other bus bits.
 BUS_SPU_CFG=(saved&~(0xfu<<24))|(2u<<24);
 SPU_ADDR=getSPUAddr(at);
 SPU_CTRL=(SPU_CTRL&~0x30)|0x30;wait(1);
 p->status_before=SPU_STAT;
 DMA_MADR(DMA_SPU)=(uint32_t)readback;
 DMA_BCR(DMA_SPU)=16|((n/64)<<16);
 DMA_CHCR(DMA_SPU)=0x01000200;
 p->read=complete();p->status_after=SPU_STAT;
 SPU_CTRL&=~0x30;wait(1);BUS_SPU_CFG=saved;
 p->result.first=-1;
 // uncached read view avoids stale memory after DMA, on retail PS1 RAM.
 const volatile uint8_t *r=(const volatile uint8_t*)(((uintptr_t)readback&0x1fffffff)|0xa0000000);
 for(int i=0;i<n;i++){
  unsigned v=r[i];
  p->result.match+=(v==expected[i]);p->result.zero+=(v==0);p->result.sentinel+=(v==0xa5);p->result.sum+=v;
  if(v!=expected[i]&&p->result.first<0){p->result.first=i;p->result.got=v;}
 }
}
int main(void){
 ResetGraph(0);DISPENV disp;DRAWENV draw;SetDefDispEnv(&disp,0,0,320,240);SetDefDrawEnv(&draw,0,0,320,240);PutDispEnv(&disp);PutDrawEnv(&draw);SetDispMask(1);
 FntLoad(640,0);font=FntOpen(8,8,304,224,0,500);
 screen(0x00101050,"AUDIO COMPARE\n\nLISTEN FOR THREE SOUNDS\nBEFORE ANY DMA READ");
 SpuInit();SPU_KEY_OFF1=0xffff;SPU_KEY_OFF2=0xff;wait(2);
 SPU_CTRL=0xc001;SPU_MASTER_VOL_L=SPU_MASTER_VOL_R=0x3fff;
 sample.write=write_dma(SAMPLE_ADDR,sfx_caught,SAMPLE_BYTES);
 SPU_CH_FREQ(1)=getSPUSampleRate(11025);SPU_CH_ADDR(1)=getSPUAddr(SAMPLE_ADDR);SPU_CH_LOOP_ADDR(1)=getSPUAddr(SAMPLE_ADDR);
 SPU_CH_VOL_L(1)=SPU_CH_VOL_R(1)=0x3800;SPU_CH_ADSR1(1)=0x000f;SPU_CH_ADSR2(1)=0;
 wait(2);
 for(int i=0;i<3;i++){
  SPU_KEY_ON1=2;
  for(int j=0;j<43;j++){wait(1);int env=SPU_CH_ADSR_VOL(1);if(env>sample.env)sample.env=env;}
  SPU_KEY_OFF1=2;wait(16);
 }
 sample.ended=SPU_CH_ADSR_VOL(1);
 read_compare(&sample,SAMPLE_ADDR,sfx_caught,SAMPLE_BYTES);
 // Distinct deterministic nonzero, non-sentinel patterns. 64-byte aligned.
 for(int i=0;i<64;i++)((uint8_t*)pattern)[i]=1+i;
 manual.write=write_manual(PATTERN_A,(const uint8_t*)pattern);
 read_compare(&manual,PATTERN_A,(const uint8_t*)pattern,64);
 for(int i=0;i<64;i++)((uint8_t*)pattern)[i]=0x61+i;
 dma.write=write_dma(PATTERN_B,pattern,64);
 read_compare(&dma,PATTERN_B,(const uint8_t*)pattern,64);
 DrawSync(0);fill(0x00101010);
 FntPrint(font,"AUDIO COMPARE RESULT\n\nSAMPLE DMA WRITE THEN PLAY\nWRITE %d ENV %04X CTR %04X\nREAD %d MATCH %d/%d\nZERO %d SENTINEL %d\nFIRST %d GOT %02X SUM %X\n\nMANUAL WRITE / DMA READ\nW %d R %d MATCH %d/64\nZERO %d A5 %d SUM %X\nFIRST %d GOT %02X\n\nDMA WRITE / DMA READ\nW %d R %d MATCH %d/64\nZERO %d A5 %d SUM %X\nFIRST %d GOT %02X\n\nSTAT READ %04X %04X %04X\nTAKE ONE SCREENSHOT.",
 sample.write,sample.env,SPU_CTRL,sample.read,sample.result.match,(int)SAMPLE_BYTES,sample.result.zero,sample.result.sentinel,sample.result.first,sample.result.got,sample.result.sum,
 manual.write,manual.read,manual.result.match,manual.result.zero,manual.result.sentinel,manual.result.sum,manual.result.first,manual.result.got,
 dma.write,dma.read,dma.result.match,dma.result.zero,dma.result.sentinel,dma.result.sum,dma.result.first,dma.result.got,sample.status_before,manual.status_before,dma.status_before);
 FntFlush(font);DrawSync(0);for(;;)VSync(0);
}
