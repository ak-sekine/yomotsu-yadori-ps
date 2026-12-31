#include "sound.h"
#include "boot_trace.h"
#include "sfx_data.h"
#include <psxspu.h>
#include <psxetc.h>
#include <hwregs_c.h>
_Static_assert(sizeof(sfx_heart)%64==0, "heart DMA alignment");
_Static_assert(sizeof(sfx_step)%64==0, "step DMA alignment");
_Static_assert(sizeof(sfx_door)%64==0, "door DMA alignment");
_Static_assert(sizeof(sfx_caught)%64==0, "caught DMA alignment");
static int sound_ready;
static int addresses[4],step_distance,last_x,last_z,last_cell,last_mode,last_heart,heart_timer;
/* The SDK's CPU-driven transfer loops over 64-byte chunks and can stall
 * in Gamma. Native SPU DMA uses the same ADPCM data and is bounded by
 * an explicit DMA-channel completion check, not just the SPU busy bit. */
static int upload(const unsigned char *s,int n,int at){
 if((n&63)||(at&7))return 0;
 SpuSetTransferMode(SPU_TRANSFER_BY_DMA);
 if(!SpuSetTransferStartAddr(at))return 0;
 if(SpuWrite((const uint32_t*)s,n)!=(size_t)n)return 0;
 for(int i=0;i<6;i++){
  VSync(0);
  if(!(DMA_CHCR(DMA_SPU)&0x01000000u)&&!(SPU_STAT&0x0400u)){
   SPU_CTRL &= ~0x30;
   return 1;
  }
 }
 // If transfer cannot complete, do not block the game or play invalid data.
 DMA_CHCR(DMA_SPU)=0x00000201;
 SPU_CTRL &= ~0x30;
 return 0;
}
void sound_init(void){
 SpuInit();boot_trace(0x00800080);
 SpuSetCommonMasterVolume(0x3500,0x3500);int at=0x1010;
 last_cell=-1;last_mode=TITLE;
 addresses[0]=at;if(!upload(sfx_heart,sizeof(sfx_heart),at))return;at+=sizeof(sfx_heart);
 addresses[1]=at;if(!upload(sfx_step,sizeof(sfx_step),at))return;at+=sizeof(sfx_step);
 addresses[2]=at;if(!upload(sfx_door,sizeof(sfx_door),at))return;at+=sizeof(sfx_door);
 addresses[3]=at;if(!upload(sfx_caught,sizeof(sfx_caught),at))return;
 SPU_CTRL=(SPU_CTRL&~0x30)|0xc000;sound_ready=1;
}
static void play(int id,int volume){
 int ch=id;SpuSetKey(0,1u<<ch);SPU_CH_FREQ(ch)=getSPUSampleRate(11025);SPU_CH_ADDR(ch)=getSPUAddr(addresses[id]);
 SPU_CH_VOL_L(ch)=volume;SPU_CH_VOL_R(ch)=volume;SPU_CH_ADSR1(ch)=0x00ff;SPU_CH_ADSR2(ch)=0;SpuSetKey(1,1u<<ch);
}
void sound_tick(const Game *g){
 if(!sound_ready)return;
 int d=(g->mode==TITLE||g->mode==INTRO||g->mode==PAUSED||g->mode==CAUGHT||g->mode==CLEAR)?0:game_heart_distance(g);
 if(d){static const int periods[]={0,14,18,22,27,32,38};if(!last_heart||--heart_timer<=0){play(0,0x3000);heart_timer=periods[d];}}
 else if(last_heart)SpuSetKey(0,1);
 last_heart=d;
 if(g->mode==EXPLORE&&last_mode==EXPLORE&&last_cell>=0){
   int x=g->x-last_x,z=g->z-last_z;step_distance+=(x<0?-x:x)+(z<0?-z:z);
   if(g->cell!=last_cell&&(cells[last_cell].room||cells[g->cell].room||cells[last_cell].region!=g->region))play(2,0x2100);
   if(step_distance>=420){step_distance=0;play(1,0x1900);}
 }else step_distance=0;
 if(g->mode==CAUGHT&&last_mode!=CAUGHT)play(3,0x3800);
 last_x=g->x;last_z=g->z;last_cell=g->cell;last_mode=g->mode;
}
