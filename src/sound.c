#include "sound.h"
#include "boot_trace.h"
#include "sfx_data.h"
#include <psxspu.h>
#include <psxetc.h>
#include <hwregs_c.h>

/* Both aliases are valid on real PS1. Older interpreters dispatch SPU only through physical 0x1f80xxxx. */
#undef IOBASE
#define IOBASE 0x1f800000
_Static_assert(sizeof(sfx_heart)%64==0, "heart SPU block alignment");
_Static_assert(sizeof(sfx_step)%64==0, "step SPU block alignment");
_Static_assert(sizeof(sfx_door)%64==0, "door SPU block alignment");
_Static_assert(sizeof(sfx_caught)%64==0, "caught SPU block alignment");
static int sound_ready;
static unsigned pending_keys;
static int addresses[4],step_distance,last_x,last_z,last_cell,last_mode,last_heart,heart_timer,last_door_event;
/* Transfer one 64-byte SPU FIFO block at a time. Explicitly leave
 * manual-write mode between blocks and give the FIFO a full VBlank
 * to drain, instead of spinning on emulator-dependent status bits.
 * The same native ADPCM samples are used on all PS1 targets. */
static int upload(const unsigned char *s,int n,int at){
 if((n&63)||(at&7))return 0;
 for(int off=0;off<n;off+=64){
  SPU_CTRL &= ~0x30;
  SPU_ADDR=getSPUAddr(at+off);
  for(int i=0;i<64;i+=2)SPU_DATA=(uint16_t)s[off+i]|((uint16_t)s[off+i+1]<<8);
  SPU_CTRL=(SPU_CTRL&~0x30)|0x10;
  VSync(0);
  SPU_CTRL &= ~0x30;
 }
 return 1;
}
void sound_init(void){
 // Initialize registers directly, avoiding the SDK's dummy playback on
 // all 24 voices. Separate reset, transfer, and key-on by VBlank.
 BUS_SPU_CFG=0x200931e1;SetDMAPriority(DMA_SPU,3);DMA_CHCR(DMA_SPU)=0x00000201;
 SPU_CTRL=0;VSync(0);SPU_KEY_ON1=0;SPU_KEY_ON2=0;SPU_KEY_OFF1=0xffff;SPU_KEY_OFF2=0x00ff;VSync(0);
 SPU_MASTER_VOL_L=0;SPU_MASTER_VOL_R=0;SPU_REVERB_VOL_L=0;SPU_REVERB_VOL_R=0;
 SPU_FM_MODE1=0;SPU_FM_MODE2=0;SPU_NOISE_MODE1=0;SPU_NOISE_MODE2=0;
 SPU_REVERB_ON1=0;SPU_REVERB_ON2=0;SPU_REVERB_ADDR=0xfffe;
 SPU_CD_VOL_L=0;SPU_CD_VOL_R=0;SPU_EXT_VOL_L=0;SPU_EXT_VOL_R=0;SPU_DMA_CTRL=4;
 for(int ch=0;ch<24;ch++){
  SPU_CH_VOL_L(ch)=0;SPU_CH_VOL_R(ch)=0;SPU_CH_FREQ(ch)=0;
  SPU_CH_ADDR(ch)=getSPUAddr(0x1000);SPU_CH_LOOP_ADDR(ch)=getSPUAddr(0x1000);
  SPU_CH_ADSR1(ch)=0x000f;SPU_CH_ADSR2(ch)=0;SPU_CH_ADSR_VOL(ch)=0;
 }
 SPU_CTRL=0xc001;VSync(0);boot_trace(0x00800080);int at=0x1010;
 last_cell=-1;last_mode=TITLE;
 addresses[0]=at;if(!upload(sfx_heart,sizeof(sfx_heart),at))return;at+=sizeof(sfx_heart);
 addresses[1]=at;if(!upload(sfx_step,sizeof(sfx_step),at))return;at+=sizeof(sfx_step);
 addresses[2]=at;if(!upload(sfx_door,sizeof(sfx_door),at))return;at+=sizeof(sfx_door);
 addresses[3]=at;if(!upload(sfx_caught,sizeof(sfx_caught),at))return;
 SPU_CTRL=0xc001;SPU_MASTER_VOL_L=0x3500;SPU_MASTER_VOL_R=0x3500;VSync(0);sound_ready=1;pending_keys=0;
}
static void play(int id,int volume){
 int ch=id;SPU_KEY_OFF1=1u<<ch;SPU_CH_FREQ(ch)=getSPUSampleRate(11025);SPU_CH_ADDR(ch)=getSPUAddr(addresses[id]);SPU_CH_LOOP_ADDR(ch)=getSPUAddr(addresses[id]);
 SPU_CH_VOL_L(ch)=volume;SPU_CH_VOL_R(ch)=volume;SPU_CH_ADSR1(ch)=0x00ff;SPU_CH_ADSR2(ch)=0;pending_keys|=1u<<ch;
}
void sound_tick(const Game *g){
 if(!sound_ready)return;
 if(pending_keys){SPU_CTRL=0xc001;SPU_MASTER_VOL_L=0x3500;SPU_MASTER_VOL_R=0x3500;SPU_KEY_ON1=pending_keys;pending_keys=0;}
 int d=(g->mode==TITLE||g->mode==INTRO||g->mode==PAUSED||g->mode==CAUGHT||g->mode==CLEAR)?0:game_heart_distance(g);
 if(d){static const int periods[]={0,14,18,22,27,32,38};if(!last_heart||--heart_timer<=0){play(0,0x3000);heart_timer=periods[d];}}
 else if(last_heart){SPU_KEY_OFF1=1;pending_keys&=~1u;}
 last_heart=d;
 if(g->mode==EXPLORE&&last_mode==EXPLORE&&last_cell>=0){
   int x=g->x-last_x,z=g->z-last_z;step_distance+=(x<0?-x:x)+(z<0?-z:z);
   
   if(step_distance>=420){step_distance=0;play(1,0x1900);}
 }else step_distance=0;
 if(g->door_event!=last_door_event&&g->mode==EXPLORE)play(2,0x2100);
 last_door_event=g->door_event;
 if(g->mode==CAUGHT&&last_mode!=CAUGHT)play(3,0x3800);
 last_x=g->x;last_z=g->z;last_cell=g->cell;last_mode=g->mode;
}
