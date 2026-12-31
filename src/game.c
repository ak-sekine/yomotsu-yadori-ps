#include "game.h"
#include "actions.h"
#include <string.h>
#include <stdlib.h>
#define BIT(n) (1u<<(n))
enum {DRAWER=0,TAG,KEYBOX,SHELF1,SHELF2,BOX,CUPBOARD,RINSE,SPOUT,FILTER,VALVE,WEIGHT,LIFT,CABINET,LID,SHOJIKEY,SHOJI,WIND,BELLS,ALTAR,STAND,FILL};
enum {P_KNOBS=2,P_SPOUT=3,P_LIFT=5,P_SHOJI=7,P_WIND=8,P_BELLS=9,P_RINSE=13,P_VALVE=14,P_WEIGHT=15,P_LID=16,P_SHELF1=17,P_SHELF2=18,P_CUPBOARD=19,P_SAVE=20};
static const int dx[4]={0,1,0,-1}, dz[4]={-1,0,1,0};
static const int locked[8]={162,189,249,315,131,218,283,313};
static int abs_i(int n){return n<0?-n:n;}
static uint32_t random32(Game *g){uint32_t x=g->rng;x^=x<<13;x^=x>>17;x^=x<<5;return g->rng=x;}
static int has(const Game *g,int t){return !!(g->progress.inventory&BIT(t));}
static int flag(const Game *g,int t){return !!(g->progress.flags&BIT(t));}
static void setflag(Game *g,int t){g->progress.flags|=BIT(t);}
static void give(Game *g,int t){g->progress.inventory|=BIT(t);}
static void use(Game *g,int t){g->progress.inventory&=~BIT(t);}
static int centerx(int cell){return cells[cell].x*CELL_SIZE;}
static int centerz(int cell){return cells[cell].z*CELL_SIZE;}
static int floorcell(int x){return x>=-512?(x+512)/1024:-((-x+511)/1024);}
int game_cell_at(int x,int z,int region){int cx=floorcell(x),cz=floorcell(z);for(int i=0;i<CELL_COUNT;i++)if(cells[i].region==region&&cells[i].x==cx&&cells[i].z==cz)return i;return -1;}
int game_locked(const Game *g,int c){if(c<0)return 1; if(c==98&&!flag(g,ALTAR))return 1;for(int i=0;i<8;i++)if(locked[i]==c)return !g->progress.unlock[i];return 0;}
static int locked_index(int c){for(int i=0;i<8;i++)if(locked[i]==c)return i;return -1;}
int game_edge_open(const Game *g,int c,int d){int n=cells[c].next[d];if(n<0)return 0;if(game_locked(g,n))return 0;if(cells[c].wall[d]==0)return 1;return !!(g->door_open[c]&(1<<d));}
static void open_edge(Game *g,int c,int d){int n=cells[c].next[d];g->door_open[c]|=1<<d;if(n>=0)g->door_open[n]|=1<<((d+2)&3);}
static void close_edges(Game *g){memset(g->door_open,0,sizeof(g->door_open));}
static void message(Game *g,const char *text){g->dialog=text;g->dialog_return=EXPLORE;g->mode=DIALOG;g->cursor=0;}
static void choice(Game *g,int id){g->choice=id;g->choice_step=0;g->cursor=0;g->mode=CHOICE;}
static void collect(Game *g,int tool,const char *text){if(has(g,tool)){message(g,"もう もっている。");return;}give(g,tool);message(g,text);}
static int direction(int angle){return ((angle+32)&255)/64;}
static int sqdist(int x,int z,int tx,int tz){int a=(tx-x)/32,b=(tz-z)/32;return a*a+b*b;}
static void position(Game *g,int c,int a){g->cell=c;g->region=cells[c].region;g->x=centerx(c);g->z=centerz(c);g->angle=a&255;}
static void init_ghosts(Game *g){g->ghosts_count=g->region==0?0:g->region>=3?2:1;
  for(int i=0;i<g->ghosts_count;i++){int c=spawn[g->region];if(i){for(int k=CELL_COUNT-1;k>=0;k--)if(cells[k].region==g->region&&!cells[k].room){c=k;break;}}
    g->ghosts[i]=(Ghost){.cell=c,.target=-1,.next=-1,.x=centerx(c),.z=centerz(c),.angle=0,.mode=PATROL};}}
static void start(Game *g,int resume){Progress p=g->checkpoint;int saved=g->saved;uint32_t rng=g->rng;memset(g,0,sizeof(*g));g->rng=rng?rng:0x13579u;g->checkpoint=p;g->saved=saved;g->stamina=1000;g->portrait=-1;
  position(g,80,0);int entry=-1;for(int d=0;d<4;d++)if(cells[80].next[d]>=0)entry=d;if(entry>=0)g->angle=((entry+2)&3)*64;
  if(resume&&saved){g->progress=p;g->mode=EXPLORE;}else{give(g,20);give(g,21);g->mode=INTRO;g->intro=0;g->portrait=10;}init_ghosts(g);}
void game_init(Game *g){memset(g,0,sizeof(*g));g->rng=0x31415927u;g->mode=TITLE;g->stamina=1000;position(g,80,0);g->portrait=-1;}
void game_checkpoint(Game *g){g->checkpoint=g->progress;g->saved=1;}
static int passable(const Game *g,int c,int d){int n=cells[c].next[d];return n>=0&&cells[n].region==g->region&&!game_locked(g,n);}
int game_visible(const Game *g,int x,int z,int tx,int tz){int a=tx-x,b=tz-z;int steps=(abs_i(a)+abs_i(b))/96+1;int r=g->region,prev=game_cell_at(x,z,r);if(prev<0)return 0;
  for(int k=1;k<=steps;k++){int nx=x+a*k/steps,nz=z+b*k/steps;int c=game_cell_at(nx,nz,r);if(c<0)return 0;if(c!=prev){int d=-1;for(int i=0;i<4;i++)if(cells[prev].next[i]==c)d=i;if(d<0||!game_edge_open(g,prev,d))return 0;if(cells[prev].wall[d]&&abs_i((d&1)?nz-centerz(prev):nx-centerx(prev))>320)return 0;prev=c;}}return 1;}
static int next_path(const Game *g,int from,int to){if(from==to)return -1;int16_t q[CELL_COUNT],first[CELL_COUNT];for(int i=0;i<CELL_COUNT;i++)first[i]=-2;int head=0,tail=0;q[tail++]=from;first[from]=-1;while(head<tail){const int c=q[head++];for(int d=0;d<4;d++)if(passable(g,c,d)){int n=cells[c].next[d];if(first[n]!=-2)continue;first[n]=c==from?n:first[c];if(n==to)return first[n];q[tail++]=n;}}return -1;}
static int patrol_goal(Game *g,int c){int16_t candidates[ROOM_COUNT];int n=0;for(int i=0;i<CELL_COUNT;i++)if(cells[i].region==g->region&&cells[i].room&&i!=c&&!game_locked(g,i))candidates[n++]=i;return n?candidates[random32(g)%n]:c;}
static int search_goal(Game *g,int c){int16_t a[CELL_COUNT];int count=0;for(int i=0;i<CELL_COUNT;i++)if(i!=c&&cells[i].region==g->region&&!game_locked(g,i)){
 int dx0=abs_i(cells[i].x-cells[c].x),dz0=abs_i(cells[i].z-cells[c].z);if(dx0+dz0>5)continue;
 int links=0;for(int d=0;d<4;d++)links+=passable(g,i,d);if(cells[i].room||links!=2||(cells[i].next[0]>=0&&cells[i].next[1]>=0)||(cells[i].next[1]>=0&&cells[i].next[2]>=0)||(cells[i].next[2]>=0&&cells[i].next[3]>=0)||(cells[i].next[3]>=0&&cells[i].next[0]>=0))a[count++]=i;}
 return count?a[random32(g)%count]:patrol_goal(g,c);
}
static int ghost_angle(int a,int b,int c,int d){int x=c-a,z=d-b;return abs_i(x)>abs_i(z)?(x>0?64:192):(z>0?128:0);}
static int ghost_seen(Game *g,Ghost *e){if(g->hidden)return 0;int x=g->x-e->x,z=g->z-e->z;if(sqdist(e->x,e->z,g->x,g->z)>160*160)return 0;int fo=x*turn_sin[e->angle]-z*turn_sin[(e->angle+64)&255],side=x*turn_sin[(e->angle+64)&255]+z*turn_sin[e->angle];return fo>0&&abs_i(side)<fo&&game_visible(g,e->x,e->z,g->x,g->z);}
static void detect(Game *g,Ghost *e){e->target=g->cell;e->seen=1;if(e->mode==PATROL||e->mode==HEAR){e->mode=ALERT;e->timer=60;g->alert=60;}else if(e->mode!=ALERT)e->mode=CHASE;}
static void noise(Game *g,int loud){for(int i=0;i<g->ghosts_count;i++){Ghost *e=&g->ghosts[i];int d=sqdist(e->x,e->z,g->x,g->z);if(d>192*192||(!loud&&random32(g)%1000>=94))continue;g->noise=60;if(e->mode!=PATROL)continue;if(d<=64*64){detect(g,e);}else{int target=g->cell;if(cells[target].room){for(int j=0;j<4;j++)if(cells[target].next[j]>=0){target=cells[target].next[j];break;}}e->target=target;e->mode=HEAR;e->timer=0;}}}
static void ghost_tick(Game *g,Ghost *e){
  int seen=ghost_seen(g,e);if(seen)detect(g,e);
  else if(e->seen){e->seen=0;if(!g->hidden)e->target=g->cell;}
  if(!g->hidden&&sqdist(e->x,e->z,g->x,g->z)<12*12&&e->cell==g->cell){g->mode=CAUGHT;g->alert=45;g->portrait=9;return;}
  if(e->mode==ALERT){if(--e->timer<=0)e->mode=CHASE;return;}
  if(e->timer>0&&e->mode==HEAR){if(--e->timer==0)e->mode=PATROL;return;}
  if(e->mode==CHASE&&seen&&e->cell==g->cell){int x=g->x-e->x,z=g->z-e->z,scale=abs_i(x)>abs_i(z)?abs_i(x):abs_i(z);if(scale>0){int step=scale<76?scale:76;e->x+=x*step/scale;e->z+=z*step/scale;}return;}
  if(e->next<0){
    if(e->target<0||e->cell==e->target){
      if(e->mode==CHASE){e->mode=SEARCH;e->timer=3;e->target=-1;}
      if(e->mode==HEAR){e->timer=40;e->target=-1;return;}
      if(e->mode==SEARCH){if(--e->timer<0)e->mode=PATROL;}
      e->target=e->mode==SEARCH?search_goal(g,e->cell):patrol_goal(g,e->cell);
    }
    e->next=next_path(g,e->cell,e->target);
    if(e->next<0){e->target=-1;return;}
    for(int d=0;d<4;d++)if(cells[e->cell].next[d]==e->next)open_edge(g,e->cell,d);
    e->angle=ghost_angle(e->x,e->z,centerx(e->next),centerz(e->next));
  }
  int tx=centerx(e->next),tz=centerz(e->next),a=tx-e->x,b=tz-e->z;
  int speed=e->mode==CHASE||e->mode==SEARCH?76:27;
  if(abs_i(a)+abs_i(b)<=speed){e->x=tx;e->z=tz;e->cell=e->next;e->next=-1;}
  else if(a)e->x+=a>0?speed:-speed;else e->z+=b>0?speed:-speed;
}
static int try_move(Game *g,int x,int z){
  int c=g->cell,n=game_cell_at(x,z,g->region);
  if(n<0)return 0;
  if(n!=c){int d=-1;for(int j=0;j<4;j++)if(cells[c].next[j]==n)d=j;if(d<0||!game_edge_open(g,c,d))return 0;if(cells[c].wall[d]&&abs_i(d&1?z-centerz(c):x-centerx(c))>260)return 0;}
  // Keep the camera away from solid walls, including doorway jambs.
  int lx=x-centerx(n),lz=z-centerz(n);
  for(int d=0;d<4;d++){int along=dx[d]*lx+dz[d]*lz,side=dx[(d+1)&3]*lx+dz[(d+1)&3]*lz;if(along>350&&(!game_edge_open(g,n,d)||(cells[n].wall[d]&&abs_i(side)>260)))return 0;}
  g->x=x;g->z=z;g->cell=n;return 1;
}
int game_nearest_door(const Game *g,int *dir){int c=g->cell;int lx=g->x-centerx(c),lz=g->z-centerz(c),d=direction(g->angle);if(dir)*dir=d;if(dx[d]*lx+dz[d]*lz<10)return -1;if(cells[c].portal[d]>=0)return cells[c].portal[d];if(cells[c].wall[d]>=2&&cells[c].next[d]>=0)return cells[c].next[d];return -1;}
static int door(Game *g){int d,n=game_nearest_door(g,&d);if(n<0)return 0;int c=g->cell;if(cells[c].portal[d]>=0){if((g->progress.returned&cells[c].need[d])!=cells[c].need[d]){message(g,"まだ ふういんされている。\nおもやへ どうぐを もちかえろう。");return 1;}
    if(cells[n].region==0)g->progress.returned|=g->progress.inventory&7;
    position(g,n,g->angle);int nd=-1;for(int i=0;i<4;i++)if(cells[n].portal[i]==c)nd=i;
    if(nd>=0){g->x-=dx[nd]*220;g->z-=dz[nd]*220;}close_edges(g);init_ghosts(g);return 1;}
  if(game_locked(g,n)){message(g,"とびらに かぎが かかっている。");return 1;}if(game_edge_open(g,c,d))return 0;open_edge(g,c,d);return 1;}
int game_target_count(const Game *g){return cells[g->cell].room?4:0;}
const char *game_target_label(const Game *g,int idx){if(cells[g->cell].target<0||idx<0||idx>3)return "とびら";return targets[cells[g->cell].target+idx].label;}
static int select_art(const char *a){if(!a)return -1;if(!strncmp(a,"person:host",11))return 10;if(!strncmp(a,"person:",7))return 11;if(strstr(a,"desk"))return 13;if(strstr(a,"jar"))return 14;if(strstr(a,"lantern"))return 15;if(strstr(a,"closet"))return 6;if(strstr(a,"shoji"))return 7;if(strstr(a,"shelf")||strstr(a,"cabinet")||strstr(a,"drawer")||strstr(a,"box"))return 12;return -1;}
void game_inspect(Game *g,int t){if(cells[g->cell].target<0||t<0||t>3){message(g,"しらべる ものは ない。");return;}const Target *a=&targets[cells[g->cell].target+t];g->portrait=select_art(a->art);
  switch(a->action){
    case ACT_HideInCloset:g->hidden=1;g->mode=HIDDEN;g->portrait=-1;g->angle=((cells[g->cell].closet+2)&3)*64;g->x=centerx(g->cell)+dx[cells[g->cell].closet]*360;g->z=centerz(g->cell)+dz[cells[g->cell].closet]*360;return;
    case ACT_InspectDiary:choice(g,P_SAVE);return;
    case ACT_InspectHost:message(g,host_text[(g->progress.returned==7)?3:(g->progress.returned&2)?2:(g->progress.returned&1)?1:0]);return;
    case ACT_TakeDrawerKey:if(flag(g,DRAWER))message(g,"かぎは もう つかった。");else collect(g,14,"かごの なかに かぎが ある。\nひきだしの かぎを とった。");break;
    case ACT_InspectRoundTagDrawer:if(!flag(g,DRAWER))message(g,"ひきだしに かぎが\nかかっている。");else if(flag(g,TAG))message(g,"まるの ふだは もう つかった。");else collect(g,8,"ひきだしに まるの ふだが あった。");break;
    case ACT_InspectKeyBox:if(!flag(g,TAG))message(g,"かぎばこに まるい あなが ある。\nまるの ふだは 16ばんの きゃくしつに。");else if(!flag(g,KEYBOX)){choice(g,P_KNOBS);return;}else if(flag(g,BOX))message(g,"はこの かぎは もう つかった。");else collect(g,3,"はこの かぎを とった。");break;
    case ACT_InspectMatchShelf:if(!flag(g,SHELF1)){choice(g,P_SHELF1);return;}if(!flag(g,SHELF2)){choice(g,P_SHELF2);return;}message(g,"たなは もう ずらしてある。");break;
    case ACT_GiveMatch:if(!flag(g,SHELF2))message(g,"はこは たなの うらだ。");else if(!flag(g,BOX))message(g,"しまの はこには かぎが かかっている。");else collect(g,0,"マッチを とった。\nおもやへ もちかえろう。");break;
    case ACT_TakeBottle:if(!flag(g,CUPBOARD)){choice(g,P_CUPBOARD);return;}if(has(g,1))message(g,"もう からっぽだ。");else collect(g,4,"とだなの なかに あきびんが あった。");break;
    case ACT_InspectRinse:message(g,"おけに みずが はってある。\nびんを すすげそうだ。");break;
    case ACT_TakeCloth:if(flag(g,FILTER))message(g,"てぬぐいは もう つかった。");else collect(g,6,"かごの なかに きれいな てぬぐいが あった。");break;
    case ACT_GiveOil:if(!flag(g,SPOUT)){choice(g,P_SPOUT);return;}if(!flag(g,FILTER))message(g,"てぬぐいを はさめそうだ。");else if(!flag(g,VALVE)){choice(g,P_VALVE);return;}else message(g,"きれいな びんで くめそうだ。");break;
    case ACT_TakeWeight:if(flag(g,WEIGHT))message(g,"おもりは もう つかった。");else collect(g,7,"どうぐばこの なかに おもりが あった。");break;
    case ACT_OpenBolt:if(!flag(g,WEIGHT))message(g,"とだなが おもい。\nおおきい おもりを かけよう。");else if(!flag(g,LIFT)){choice(g,P_LIFT);return;}else if(flag(g,CABINET))message(g,"くらの かぎは もう つかった。");else collect(g,9,"くらの かぎを とった。");break;
    case ACT_PrepareWick:if(has(g,2))message(g,"しんは もう つかった。");else collect(g,5,"つくえから きりそろえた\nとうろうの しんを とった。");break;
    case ACT_InspectLanternCabinet:message(g,flag(g,CABINET)?"とだなは あいている。":"とだなには かぎが かかっている。");break;
    case ACT_GiveLantern:if(!flag(g,CABINET))message(g,"まず とだなを あけよう。");else if(!flag(g,LID)){choice(g,P_LID);return;}else message(g,"とうろうに しんが ない。");break;
    case ACT_InspectStarLantern:message(g,"ほしの とうろうは かざりだ。");break;
    case ACT_TakeShutterKey:if(flag(g,SHOJIKEY))message(g,"かぎは もう つかった。");else collect(g,15,"たなに かぎが ある。\nしょうじの かぎを とった。");break;
    case ACT_Puzzle7:if(!flag(g,SHOJIKEY))message(g,"しょうじに かぎが かかっている。");else if(!flag(g,SHOJI)){choice(g,P_SHOJI);return;}else message(g,"ひがしの しょうじは あいている。");break;
    case ACT_Puzzle8:if(!flag(g,SHOJI))message(g,"まず しょうじを あけよう。");else if(!flag(g,WIND)){choice(g,P_WIND);return;}else message(g,"かざよけは たててある。");break;
    case ACT_InspectBells:if(!flag(g,WIND))message(g,"かざよけの したくが まだだ。");else if(!flag(g,BELLS)){choice(g,P_BELLS);return;}else message(g,"かねの おとは とおざかった。");break;
    case ACT_OpenFinalLatch:if(flag(g,SHOJI)&&flag(g,WIND)&&flag(g,BELLS)){setflag(g,ALTAR);message(g,"ふういんが とけた。\nおくりびの まに はいれる。");}else message(g,"しょうじ、かざよけ、かね。\nみっつの したくが まだだ。");break;
    case ACT_InspectRite:message(g,!flag(g,STAND)?"とうろうを おく だいだ。":!flag(g,FILL)?"とうゆを いれる ところだ。":"マッチで ひを ともそう。");break;
    case ACT_ExchangeGuest0:case ACT_ExchangeGuest1:case ACT_ExchangeGuest2:case ACT_ExchangeGuest3:{int k=a->action-ACT_ExchangeGuest0;const char *m[]={"おにぎりが たべたい。\nへやの かぎと こうかんしよう。","せっけんが ほしい。\nへやの かぎと こうかんしよう。","まくらが ほしい。\nへやの かぎと こうかんしよう。","おにぎりが たべたい。\nへやの かぎと こうかんしよう。"};message(g,has(g,k+16)?"ありがとう。 たすかったよ。":m[k]);break;}
    case ACT_ExchangePickup0:case ACT_ExchangePickup1:case ACT_ExchangePickup2:case ACT_ExchangePickup3:{int k=a->action-ACT_ExchangePickup0;const char *m[]={"おにぎりを とった。","せっけんを とった。","まくらを とった。","おにぎりを とった。"};if(g->progress.pickups&BIT(k))message(g,"もう なにも ない。");else{g->progress.pickups|=BIT(k);collect(g,10+k,m[k]);}break;}
    default:message(g,a->text[0]?a->text:"とくに なにも ない。");break;
  }
  noise(g,0);
}
int game_items(const Game *g,int *items){int n=0;for(int i=0;i<22;i++)if(has(g,i))items[n++]=i;return n;}
void game_use(Game *g,int tool,int t){if(tool<0||tool>=22||!has(g,tool)){message(g,"どうぐが ない。");return;}
 if(tool==20){message(g,"あくりょうの いる ほうが ひかる。\nちかいほど てんめつが はやい。");return;}
 if(tool==21){message(g,"SELECTで いまいる たてものの\nちずが ひらく。");return;}
 if(t<0||cells[g->cell].target<0){int d,n=game_nearest_door(g,&d),k=locked_index(n);if(k>=0&&tool==16+(k%4)){g->progress.unlock[k]=1;open_edge(g,g->cell,d);message(g,"へやの かぎを あけた。");return;}message(g,"ここには つかえない。");noise(g,0);return;}
 const Target *a=&targets[cells[g->cell].target+t];g->portrait=select_art(a->art);int act=a->action;
 if(tool==14&&act==ACT_InspectRoundTagDrawer){use(g,14);setflag(g,DRAWER);message(g,"ひきだしの かぎを あけた。");}
 else if(tool==8&&act==ACT_InspectKeyBox){use(g,8);setflag(g,TAG);message(g,"まるの ふだを さした。\nかぎばこの おおいが はずれた。");}
 else if(tool==3&&act==ACT_GiveMatch&&flag(g,SHELF2)){use(g,3);setflag(g,BOX);message(g,"しまの はこを あけた。\nもういちど しらべてみよう。");}
 else if(tool==4&&act==ACT_InspectRinse){choice(g,P_RINSE);return;}
 else if(tool==6&&act==ACT_GiveOil&&flag(g,SPOUT)){use(g,6);setflag(g,FILTER);message(g,"てぬぐいを はさんだ。");}
 else if(tool==4&&act==ACT_GiveOil&&flag(g,RINSE)&&flag(g,VALVE)){use(g,4);give(g,1);message(g,"びんに とうゆを くんだ。\nおもやへ もちかえろう。");}
 else if(tool==7&&act==ACT_OpenBolt){choice(g,P_WEIGHT);return;}
 else if(tool==9&&act==ACT_InspectLanternCabinet){use(g,9);setflag(g,CABINET);message(g,"とだなの かぎを あけた。");}
 else if(tool==5&&act==ACT_GiveLantern&&flag(g,CABINET)&&flag(g,LID)){use(g,5);give(g,2);message(g,"しんを つけて とうろうを とった。\nおもやへ もどろう。");}
 else if(tool==15&&act==ACT_Puzzle7){use(g,15);setflag(g,SHOJIKEY);message(g,"しょうじの かぎを あけた。");}
 else if(tool==2&&act==ACT_InspectRite&&flag(g,ALTAR)){setflag(g,STAND);message(g,"にしの だいに とうろうを おいた。");}
 else if(tool==1&&act==ACT_InspectRite&&flag(g,STAND)){setflag(g,FILL);message(g,"しるしまで とうゆを いれた。");}
 else if(tool==0&&act==ACT_InspectRite&&flag(g,FILL)&&g->progress.returned==7){g->mode=CLEAR;return;}
 else if(act>=ACT_ExchangeGuest0&&act<=ACT_ExchangeGuest3&&tool==10+act-ACT_ExchangeGuest0){use(g,tool);give(g,16+act-ACT_ExchangeGuest0);message(g,"ありがとう。\nおしいれの ある へやの かぎだよ。");}
 else message(g,"ここには つかえない。");
 noise(g,0);
}
int game_choice_count(const Game *g){return g->choice==P_KNOBS?4:(g->choice==P_WIND||g->choice==P_BELLS)?3:2;}
const char *game_choice_label(const Game *g,int i){if(i==game_choice_count(g)-1)return "なにもしない";switch(g->choice){
 case P_KNOBS:return (const char*[]){"ひだりの つまみ","まんなかの つまみ","みぎの つまみ"}[i];
 case P_BELLS:return i?"ちいさい かね":"おおきい かね";
 case P_WIND:return i?"にしに たてる":"ひがしに たてる";
 case P_SPOUT:return "ふたを はずす";case P_LIFT:return "もちあげる";case P_SHOJI:return "ひらく";case P_RINSE:return "びんを すすぐ";case P_VALVE:return "せんを ひらく";case P_WEIGHT:return "おもりを かける";case P_LID:return "ふたを あける";case P_SHELF1:return "たなを ずらす";case P_SHELF2:return "もういちど ずらす";case P_CUPBOARD:return "とびらを あける";case P_SAVE:return "きろくする";default:return "じっこうする";}}
void game_choose(Game *g,int option){if(option==game_choice_count(g)-1){g->mode=EXPLORE;g->portrait=-1;return;}int f=-1,loud=0;const char *m="できた。";
 switch(g->choice){
 case P_KNOBS:{int seq[]={0,2,1};if(option!=seq[g->choice_step]){g->choice_step=0;message(g,"ちがうようだ。\nてがかりを さがそう。");noise(g,0);return;}if(++g->choice_step<3){noise(g,0);return;}f=KEYBOX;m="かぎばこの ふたが あいた。";break;}
 case P_BELLS:{int seq[]={1,0,1};noise(g,option==0);if(option!=seq[g->choice_step]){message(g,"ちがうようだ。");return;}if(++g->choice_step<3)return;f=BELLS;m="かねの おとが とおざかる。";break;}
 case P_WIND:if(option){message(g,"かぜを ふせげない。");break;}f=WIND;m="ひがしに かざよけを たてた。";break;
 case P_SPOUT:f=SPOUT;loud=1;m="ふたを はずした。";break;case P_LIFT:f=LIFT;loud=1;m="とだなを もちあげた。\nなかに かぎが みえる。";break;
 case P_SHOJI:f=SHOJI;m="ひがしの しょうじを あけた。";break;case P_RINSE:f=RINSE;loud=1;m="みずで びんを すすいだ。";break;
 case P_VALVE:f=VALVE;loud=1;m="せんを ひらいた。";break;case P_WEIGHT:f=WEIGHT;loud=1;use(g,7);m="おもりを かけた。";break;
 case P_LID:f=LID;m="ふたを はずした。";break;case P_SHELF1:f=SHELF1;loud=1;m="たなを すこし ずらした。";break;
 case P_SHELF2:f=SHELF2;loud=1;m="しまの はこに てが とどく。";break;case P_CUPBOARD:f=CUPBOARD;loud=1;m="とだなを あけた。";break;
 case P_SAVE:game_checkpoint(g);g->request_save=1;message(g,"にっきちょうに きろくした。");return;}
 if(f>=0)setflag(g,f);message(g,m);if(g->choice!=P_BELLS)noise(g,loud);
}
int game_crystal(const Game *g){int mask=0;for(int i=0;i<g->ghosts_count;i++){const Ghost *e=&g->ghosts[i];int a=e->x-g->x,b=e->z-g->z,d=sqdist(e->x,e->z,g->x,g->z);if(d>=320*320)continue;int range=1;while(range<9&&d>range*range*1024)range++;int rates[]={0,8,12,17,27,32,38,45,54,64};if((g->frame/rates[range])&1)continue;
 int f=(a*turn_sin[g->angle]-b*turn_sin[(g->angle+64)&255])>>12,r=(a*turn_sin[(g->angle+64)&255]+b*turn_sin[g->angle])>>12;
 if(abs_i(f)<abs_i(r)/3)f=0;if(abs_i(r)<abs_i(f)/3)r=0;
 if((f>=0&&r<=0)||e->cell==g->cell)mask|=1;if((f>=0&&r>=0)||e->cell==g->cell)mask|=2;if((f<=0&&r<=0)||e->cell==g->cell)mask|=4;if((f<=0&&r>=0)||e->cell==g->cell)mask|=8;
 }return mask;}
int game_heart_distance(const Game *g){int best=192*192+1;for(int i=0;i<g->ghosts_count;i++){int d=sqdist(g->ghosts[i].x,g->ghosts[i].z,g->x,g->z);if(d<best)best=d;}for(int i=1;i<=6;i++)if(best<=i*i*1024)return i;return 0;}
static void cursor(Game *g,unsigned edge,int count){if(count<=0)return;if(edge&UP)g->cursor=(g->cursor+count-1)%count;if(edge&DOWN)g->cursor=(g->cursor+1)%count;}
void game_tick(Game *g,unsigned held,unsigned edge){
 g->frame++;
 if(g->mode==TITLE){cursor(g,edge,2);if(edge&OK){if(!g->cursor)start(g,0);else if(g->saved)start(g,1);}return;}
 if(g->mode==INTRO){if(edge&(OK|BACK)){if(++g->intro>=6){g->mode=EXPLORE;g->portrait=-1;}}return;}
 if(g->mode==CLEAR){if(edge&OK){g->mode=TITLE;g->cursor=0;}return;}
 if(g->mode==CAUGHT){if(g->alert>0)g->alert--;else if(edge&OK)start(g,g->saved);return;}
 if(g->mode==PAUSED){if(edge&(PAUSE|BACK))g->mode=EXPLORE;return;}
 if(edge&PAUSE){g->mode=PAUSED;return;}
 if(g->alert>0)g->alert--;
 if(g->noise>0)g->noise--;
 if(g->mode==MAPVIEW){if(edge&(MAP|BACK))g->mode=EXPLORE;else {int d=(edge&UP)?0:(edge&RIGHT)?1:(edge&DOWN)?2:(edge&LEFT)?3:-1;if(d>=0){int n=cells[g->map_cell].next[d];if(n>=0)g->map_cell=n;}}}
 else if(g->mode==HIDDEN){if(edge&OK){g->mode=EXPLORE;g->hidden=0;g->x=centerx(g->cell);g->z=centerz(g->cell);}}
 else if(g->mode==DIALOG){if(edge&(OK|BACK)){g->mode=EXPLORE;g->portrait=-1;}}
 else if(g->mode==CHOICE){cursor(g,edge,game_choice_count(g));if(edge&OK)game_choose(g,g->cursor);else if(edge&BACK){g->mode=EXPLORE;g->portrait=-1;}}
 else if(g->mode==COMMAND){cursor(g,edge,2);if(edge&OK){g->mode=g->cursor?INVENTORY:INSPECT;g->cursor=0;}else if(edge&BACK)g->mode=EXPLORE;}
 else if(g->mode==INSPECT){int n=game_target_count(g);cursor(g,edge,n);if(edge&OK){if(n)game_inspect(g,g->cursor);else message(g,"しらべる ものは ない。");}else if(edge&BACK)g->mode=EXPLORE;}
 else if(g->mode==INVENTORY){int it[22],n=game_items(g,it);cursor(g,edge,n);if((edge&OK)&&n){g->tool=it[g->cursor];if(g->tool>=20)game_use(g,g->tool,-1);else{g->mode=USE_TARGET;g->cursor=0;}}else if(edge&BACK)g->mode=EXPLORE;}
 else if(g->mode==USE_TARGET){int n=game_target_count(g)+1;cursor(g,edge,n);if(edge&OK)game_use(g,g->tool,g->cursor==n-1?-1:g->cursor);else if(edge&BACK){g->mode=INVENTORY;g->cursor=0;}}
 else if(g->mode==EXPLORE){
   if(edge&MAP){g->mode=MAPVIEW;g->map_cell=g->cell;}
   else if(edge&TOOLS){g->mode=INVENTORY;g->cursor=0;}
   else if(edge&OK){if(!door(g)){g->mode=COMMAND;g->cursor=0;}}
   else {int turn=((held&RIGHT)?1:0)-((held&LEFT)?1:0);g->angle=(g->angle+turn*3)&255;
     int f=((held&UP)?1:0)-((held&DOWN)?1:0),s=((held&STRAFE_R)?1:0)-((held&STRAFE_L)?1:0);int moving=0;
     if((f||s)&&g->stamina>0){int speed=(held&RUN)?64:40;int vx=((f*turn_sin[g->angle]+s*turn_sin[(g->angle+64)&255])*speed)>>12;int vz=((-f*turn_sin[(g->angle+64)&255]+s*turn_sin[g->angle])*speed)>>12;
       if(f&&s){vx=vx*181/256;vz=vz*181/256;}int oldx=g->x,oldz=g->z;try_move(g,g->x+vx,g->z);try_move(g,g->x,g->z+vz);moving=(oldx!=g->x||oldz!=g->z);
       if(moving){g->rest=0;g->stamina-=held&RUN?5:2;if(g->stamina<0)g->stamina=0;}}
     if(!moving&&++g->rest>36){g->stamina+=8;if(g->stamina>1000)g->stamina=1000;}
   }
 }
 for(int i=0;i<g->ghosts_count&&g->mode!=CAUGHT;i++)ghost_tick(g,&g->ghosts[i]);
}
