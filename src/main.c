#include "game.h"
#include "render.h"
#include "sound.h"
#include "boot_trace.h"
#include <psxpad.h>
#include <psxapi.h>
#include <psxetc.h>
#include <string.h>
#include <stdio.h>
static uint8_t pad[2][34];
static Game game;
static unsigned prev;
#define SAVE_NAME "bu00:YOMOTSU_PS_001"
#define SAVE_MAGIC 0x594f4d31u
typedef struct {uint32_t magic,check;Progress data;} Save;
static unsigned checksum(const Progress *p){const uint8_t *b=(const uint8_t*)p;unsigned n=0x811c9dc5;for(unsigned i=0;i<sizeof(*p);i++)n=(n^b[i])*16777619u;return n;}
static uint8_t cardbuffer[8192] __attribute__((aligned(4)));
static void read_card(void){
 int fd=open(SAVE_NAME,1);if(fd<0)return;
 int got=read(fd,cardbuffer,sizeof(cardbuffer));close(fd);if(got!=sizeof(cardbuffer))return;
 Save s;memcpy(&s,cardbuffer+512,sizeof(s));
 if(s.magic==SAVE_MAGIC&&s.check==checksum(&s.data)){game.checkpoint=s.data;game.saved=1;}
}
static int write_card(void){
 memset(cardbuffer,0,sizeof(cardbuffer));cardbuffer[0]='S';cardbuffer[1]='C';cardbuffer[2]=0x11;cardbuffer[3]=1;
 // Standard one-frame memory card title and icon, plain ASCII label.
 static const uint8_t title[]={0x89,0xa9,0x90,0xf2,0x92,0xc3,0x8f,0x68,0x82,0xe8};memcpy(cardbuffer+4,title,sizeof(title));
 cardbuffer[98]=0xff;cardbuffer[99]=0x7f;
 for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(x==y||x+y==15)cardbuffer[128+y*8+x/2]|=1<<((x&1)*4);
 Save s={SAVE_MAGIC,checksum(&game.checkpoint),game.checkpoint};memcpy(cardbuffer+512,&s,sizeof(s));
 int fd=open(SAVE_NAME,3);if(fd<0)fd=open(SAVE_NAME,0x10203);if(fd<0)return 0;
 int got=write(fd,cardbuffer,sizeof(cardbuffer));close(fd);return got==sizeof(cardbuffer);
}
static unsigned buttons(void){
 PADTYPE *p=(PADTYPE*)pad[0];if(p->stat||(p->type!=4&&p->type!=5&&p->type!=7))return 0;unsigned b=(uint16_t)~p->btn;
 unsigned out=0;
 if(b&PAD_UP)out|=UP;if(b&PAD_DOWN)out|=DOWN;if(b&PAD_LEFT)out|=LEFT;if(b&PAD_RIGHT)out|=RIGHT;
 if(b&PAD_CIRCLE)out|=OK;if(b&PAD_CROSS)out|=BACK;if(b&PAD_SQUARE)out|=TOOLS;if(b&PAD_SELECT)out|=MAP;
 if(b&PAD_R1)out|=RUN;if(b&PAD_START)out|=PAUSE;if(b&PAD_L1)out|=STRAFE_L;if(b&PAD_R2)out|=STRAFE_R;
 if(p->type==5||p->type==7){if(p->ls_y<90)out|=UP;if(p->ls_y>166)out|=DOWN;if(p->ls_x<90)out|=STRAFE_L;if(p->ls_x>166)out|=STRAFE_R;if(p->rs_x<90)out|=LEFT;if(p->rs_x>166)out|=RIGHT;}
 return out;
}
int main(void){
 render_init();boot_trace(0x00ffffff);sound_init();boot_trace(0x0000ffff);game_init(&game);memset(pad,0xff,sizeof(pad));InitPAD(pad[0],34,pad[1],34);StartPAD();ChangeClearPAD(0);
 boot_trace(0x00ff00ff);InitCARD(1);StartCARD();_bu_init();boot_trace(0x008080ff);read_card();boot_trace(0x0000ff80);
 for(;;){unsigned b=buttons();game_tick(&game,b,b&~prev);prev=b;
  if(game.request_save){game.request_save=0;if(!write_card())game.dialog="にっきちょうに きろくした。\nカードには かきこめなかった。";}
  sound_tick(&game);render_frame(&game);
 }
 return 0;
}
