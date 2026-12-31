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
static int floorcell(int x){return x>=-CELL_HALF?(x+CELL_HALF)/CELL_SIZE:-((-x+CELL_HALF-1)/CELL_SIZE);}
/* Static map: one compact coordinate index replaces repeated full-map
 * scans in collision and each sample of ghost line of sight. */
#define CELL_HASH_SIZE 1024
static uint16_t cell_hash[CELL_HASH_SIZE];
static int cell_hash_ready;
static unsigned cell_slot(int x,int z,int r){
 return ((unsigned)x*73856093u^(unsigned)z*19349663u^(unsigned)r*83492791u)&(CELL_HASH_SIZE-1);
}
static void index_cells(void){
 for(int i=0;i<CELL_COUNT;i++){
  unsigned h=cell_slot(cells[i].x,cells[i].z,cells[i].region);
  while(cell_hash[h])h=(h+1)&(CELL_HASH_SIZE-1);
  cell_hash[h]=i+1;
 }
 cell_hash_ready=1;
}
int game_cell_at(int x,int z,int region){
 if(!cell_hash_ready)index_cells();
 int cx=floorcell(x),cz=floorcell(z);unsigned h=cell_slot(cx,cz,region);
 while(cell_hash[h]){
  int i=cell_hash[h]-1;
  if(cells[i].region==region&&cells[i].x==cx&&cells[i].z==cz)return i;
  h=(h+1)&(CELL_HASH_SIZE-1);
 }
 return -1;
}
int game_locked(const Game *g,int c){if(c<0)return 1; if(c==98&&!flag(g,ALTAR))return 1;for(int i=0;i<8;i++)if(locked[i]==c)return !g->progress.unlock[i];return 0;}
static int locked_index(int c){for(int i=0;i<8;i++)if(locked[i]==c)return i;return -1;}
int game_edge_open(const Game *g,int c,int d){int n=cells[c].next[d];if(n<0)return 0;if(game_locked(g,n))return 0;if(cells[c].wall[d]==0)return 1;return !!(g->door_open[c]&(1<<d));}
static void open_edge(Game *g,int c,int d){int n=cells[c].next[d];g->door_open[c]|=1<<d;if(n>=0)g->door_open[n]|=1<<((d+2)&3);}
static void close_edge(Game *g,int c,int d){int n=cells[c].next[d];g->door_open[c]&=~(1<<d);if(n>=0)g->door_open[n]&=~(1<<((d+2)&3));}
static void close_edges(Game *g){memset(g->door_open,0,sizeof(g->door_open));}
static void message(Game *g,const char *text){g->dialog=text;g->dialog_return=EXPLORE;g->mode=DIALOG;g->cursor=0;}
static void choice(Game *g,int id){g->choice=id;g->choice_step=0;g->cursor=0;g->mode=CHOICE;}
static void collect(Game *g,int tool,const char *text){if(has(g,tool)){message(g,"もう持っている。");return;}give(g,tool);message(g,text);}
static int direction(int angle){return ((angle+32)&255)/64;}
static int sqdist(int x,int z,int tx,int tz){int a=(tx-x)/48,b=(tz-z)/48;return a*a+b*b;}
int game_hall_arm(int c,int d){return cells[c].next[d]>=0||cells[c].portal[d]>=0;}
int game_inside_space(int c,int x,int z,int radius){
 if(c<0)return 0;int lx=x-centerx(c),lz=z-centerz(c);
 if(cells[c].room)return abs_i(lx)<=CELL_HALF&&abs_i(lz)<=CELL_HALF;
 int h=HALL_HALF-radius;if(abs_i(lx)<=h&&abs_i(lz)<=h)return 1;
 for(int d=0;d<4;d++)if(game_hall_arm(c,d)){
  int along=dx[d]*lx+dz[d]*lz,side=dx[(d+1)&3]*lx+dz[(d+1)&3]*lz;
  if(along>=0&&along<=CELL_HALF&&abs_i(side)<=h)return 1;
 }
 return 0;
}
static int compute_target_pose(int c,int t,ObjectPose *p){
 if(c<0||cells[c].target<0||t<0||t>=4)return 0;
 const char *art=targets[cells[c].target+t].art;int k=OBJ_BOX;
 if(strstr(art,"closet"))k=OBJ_CLOSET;else if(strstr(art,"shoji"))k=OBJ_SHOJI;
 else if(strstr(art,"scroll")||strstr(art,"notice"))k=OBJ_SCROLL;
 else if(strstr(art,"desk"))k=OBJ_DESK;
 else if(strstr(art,"shelf")||strstr(art,"cabinet")||strstr(art,"drawer"))k=OBJ_SHELF;
 else if(strstr(art,"teacup")||strstr(art,"cup"))k=OBJ_CUP;
 else if(strstr(art,"basket"))k=OBJ_BASKET;else if(strstr(art,"tray"))k=OBJ_TRAY;
 else if(strstr(art,"bucket"))k=OBJ_BUCKET;else if(strstr(art,"jar"))k=OBJ_JAR;
 else if(strstr(art,"lantern"))k=OBJ_LANTERN;else if(strstr(art,"person:"))k=OBJ_PERSON;
 else if(strstr(art,"altar")||strstr(art,"stand"))k=OBJ_ALTAR;
 else if(strstr(art,"bells"))k=OBJ_BELLS;else if(strstr(art,"windbreak"))k=OBJ_WIND;
 int entry=0;for(int i=0;i<4;i++)if(game_hall_arm(c,i)){entry=i;break;}
 int front=(entry+2)&3,left=(front+3)&3;
 static const int ahead[]={480,310,310,-400},across[]={0,460,-460,460};
 int x=centerx(c)+dx[front]*ahead[t]+dx[left]*across[t];
 int z=centerz(c)+dz[front]*ahead[t]+dz[left]*across[t];
 *p=(ObjectPose){x,z,0,360,140,140,k,-1};
 if(k==OBJ_CLOSET||k==OBJ_SHOJI||k==OBJ_SCROLL){
  int d=-1;
  if(k==OBJ_CLOSET)d=cells[c].closet;
  if(k==OBJ_SHOJI)for(int i=0;i<4;i++)if(cells[c].wall[i]==6&&i!=cells[c].closet){d=i;break;}
  if(d<0||d>3)for(int i=0;i<4;i++){int cand=(front+t+i)&3;if(cand!=entry&&cand!=cells[c].closet&&cells[c].wall[cand]&& !game_hall_arm(c,cand)){d=cand;break;}}
  if(d<0||d>3)d=(entry+1)&3;
  int lateral=k==OBJ_SCROLL?310:0;
  p->x=centerx(c)+dx[d]*(CELL_HALF-14)+dx[(d+1)&3]*lateral;
  p->z=centerz(c)+dz[d]*(CELL_HALF-14)+dz[(d+1)&3]*lateral;
  p->dir=d;p->wx=(d&1)?18:(k==OBJ_SCROLL?105:360);p->wz=(d&1)?(k==OBJ_SCROLL?105:360):18;
  p->y=k==OBJ_CLOSET?0:270;p->height=k==OBJ_CLOSET?690:k==OBJ_SCROLL?380:380;
 }else switch(k){
 case OBJ_DESK:p->wx=205;p->wz=145;p->height=350;break;
 case OBJ_SHELF:p->wx=170;p->wz=105;p->height=610;break;
 case OBJ_PERSON:p->wx=115;p->wz=90;p->height=670;break;
 case OBJ_CUP:case OBJ_TRAY:p->wx=115;p->wz=115;p->height=225;break;
 case OBJ_BUCKET:case OBJ_BASKET:p->wx=140;p->wz=140;p->height=200;break;
 case OBJ_LANTERN:p->wx=100;p->wz=100;p->height=320;break;
 case OBJ_JAR:p->wx=180;p->wz=180;p->height=420;break;
 case OBJ_ALTAR:p->wx=180;p->wz=150;p->height=400;break;
 case OBJ_BELLS:p->wx=180;p->wz=110;p->height=385;break;
 case OBJ_WIND:p->wx=190;p->wz=65;p->height=480;break;
 default:p->wx=140;p->wz=110;p->height=220;break;
 }
 return 1;
}
/* Furniture is immutable. Classify artwork and calculate its pose once,
 * then reuse the same coordinates for rendering, collision and selection. */
static ObjectPose target_poses[ROOM_COUNT*4];
static uint8_t pose_ready[ROOM_COUNT*4];
int game_target_pose(int c,int t,ObjectPose *p){
 if(c<0||cells[c].target<0||t<0||t>=4)return 0;
 int i=cells[c].target+t;
 if(!pose_ready[i]){if(!compute_target_pose(c,t,&target_poses[i]))return 0;pose_ready[i]=1;}
 *p=target_poses[i];return 1;
}
static int ray_box(const Game *g,int x,int y,int z,int wx,int hy,int wz){
 int ps=turn_sin[g->pitch&255],pc=turn_sin[(g->pitch+64)&255];
 int v[3]={turn_sin[g->angle]*pc/4096,ps,-turn_sin[(g->angle+64)&255]*pc/4096};
 int base[3]={g->x,EYE_HEIGHT,g->z},mn[3]={x-wx,y,z-wz},mx[3]={x+wx,y+hy,z+wz};
 int lo=0,hi=1440;
 for(int i=0;i<3;i++){
  if(!v[i]){if(base[i]<mn[i]||base[i]>mx[i])return -1;continue;}
  int a=(mn[i]-base[i])*4096/v[i],b=(mx[i]-base[i])*4096/v[i];if(a>b){int tmp=a;a=b;b=tmp;}
  if(a>lo)lo=a;if(b<hi)hi=b;if(lo>hi)return -1;
 }
 return lo;
}
int game_focus(const Game *g){
 int c=g->cell,best=-1,dist=1441;
 for(int d=0;d<4;d++)if(cells[c].portal[d]>=0||(cells[c].wall[d]>=2&&cells[c].next[d]>=0)){
  int x=centerx(c)+dx[d]*CELL_HALF,z=centerz(c)+dz[d]*CELL_HALF;
  int k=ray_box(g,x,0,z,(d&1)?30:DOOR_HALF,700,(d&1)?DOOR_HALF:30);
  if(k>=0&&k<dist){dist=k;best=4+d;}
 }
 ObjectPose p;for(int i=0;i<4;i++)if(game_target_pose(c,i,&p)){
  int k=ray_box(g,p.x,p.y,p.z,p.wx,p.height,p.wz);
  if(k>=0&&k<dist){dist=k;best=i;}
 }
 return best;
}
const char *game_focus_label(const Game *g,int f){
 if(f<0)return "";
 if(f<4)return game_target_label(g,f);
 int d=f-4;if(cells[g->cell].portal[d]>=0)return "移動する";
 return game_edge_open(g,g->cell,d)?"扉を閉める":"扉を開ける";
}
static void position(Game *g,int c,int a){g->cell=c;g->region=cells[c].region;g->x=centerx(c);g->z=centerz(c);g->angle=a&255;g->pitch=0;}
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
  for(int k=1;k<=steps;k++){int nx=x+a*k/steps,nz=z+b*k/steps;int c=game_cell_at(nx,nz,r);if(c<0||!game_inside_space(c,nx,nz,0))return 0;if(c!=prev){int d=-1;for(int i=0;i<4;i++)if(cells[prev].next[i]==c)d=i;if(d<0||!game_edge_open(g,prev,d))return 0;if(cells[prev].wall[d]&&abs_i((d&1)?nz-centerz(prev):nx-centerx(prev))>320)return 0;prev=c;}}return 1;}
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
  for(int d=0;d<4;d++)if(cells[e->cell].next[d]==e->next&&!game_edge_open(g,e->cell,d)){
   int along=dx[d]*(e->x-centerx(e->cell))+dz[d]*(e->z-centerz(e->cell));
   if(along>CELL_HALF-190)open_edge(g,e->cell,d);
  }
  int tx=centerx(e->next),tz=centerz(e->next),a=tx-e->x,b=tz-e->z;
  int speed=e->mode==CHASE||e->mode==SEARCH?76:27;
  if(abs_i(a)+abs_i(b)<=speed){e->x=tx;e->z=tz;e->cell=e->next;e->next=-1;}
  else if(a)e->x+=a>0?speed:-speed;else e->z+=b>0?speed:-speed;
}
static int try_move(Game *g,int x,int z){
  int c=g->cell,n=game_cell_at(x,z,g->region);
  if(n<0||!game_inside_space(n,x,z,105))return 0;
  if(n!=c){int d=-1;for(int j=0;j<4;j++)if(cells[c].next[j]==n)d=j;if(d<0||!game_edge_open(g,c,d))return 0;if(cells[c].wall[d]&&abs_i(d&1?z-centerz(c):x-centerx(c))>260)return 0;}
  // Keep the camera away from solid walls, including doorway jambs.
  int lx=x-centerx(n),lz=z-centerz(n);
  for(int d=0;d<4;d++){int along=dx[d]*lx+dz[d]*lz,side=dx[(d+1)&3]*lx+dz[(d+1)&3]*lz;if(along>CELL_HALF-162&&(!game_edge_open(g,n,d)||(cells[n].wall[d]&&abs_i(side)>260)))return 0;}
  ObjectPose p;for(int i=0;i<4;i++)if(game_target_pose(n,i,&p)&&p.dir<0){
   if(abs_i(x-p.x)<p.wx+65&&abs_i(z-p.z)<p.wz+65)return 0;
  }
  g->x=x;g->z=z;g->cell=n;return 1;
}
int game_nearest_door(const Game *g,int *dir){int f=game_focus(g);if(f<4)return -1;int d=f-4,c=g->cell;if(dir)*dir=d;return cells[c].portal[d]>=0?cells[c].portal[d]:cells[c].next[d];}
static int door(Game *g){int d,n=game_nearest_door(g,&d);if(n<0)return 0;int c=g->cell;
 if(cells[c].portal[d]>=0){if((g->progress.returned&cells[c].need[d])!=cells[c].need[d]){message(g,"まだ封印されている。\n母屋へ道具を持ち帰ろう。");return 1;}
    if(cells[n].region==0)g->progress.returned|=g->progress.inventory&7;
    position(g,n,g->angle);int nd=-1;for(int i=0;i<4;i++)if(cells[n].portal[i]==c)nd=i;
    if(nd>=0){g->x-=dx[nd]*220;g->z-=dz[nd]*220;}close_edges(g);init_ghosts(g);g->door_event++;return 1;}
 if(game_locked(g,n)){message(g,"扉に鍵がかかっている。");return 1;}
 if(game_edge_open(g,c,d)){
   int x=centerx(c)+dx[d]*CELL_HALF,z=centerz(c)+dz[d]*CELL_HALF;
   if(abs_i(g->x-x)<180&&abs_i(g->z-z)<180)return 1;
   for(int i=0;i<g->ghosts_count;i++)if(abs_i(g->ghosts[i].x-x)<180&&abs_i(g->ghosts[i].z-z)<180)return 1;
   close_edge(g,c,d);
 }else open_edge(g,c,d);
 g->door_event++;return 1;
}
int game_target_count(const Game *g){return cells[g->cell].room?4:0;}
const char *game_target_label(const Game *g,int idx){if(cells[g->cell].target<0||idx<0||idx>3)return "扉";return targets[cells[g->cell].target+idx].label;}
static int select_art(const char *a){if(!a)return -1;if(!strncmp(a,"person:host",11))return 10;if(!strncmp(a,"person:",7))return 11;if(strstr(a,"desk"))return 13;if(strstr(a,"jar"))return 14;if(strstr(a,"lantern"))return 15;if(strstr(a,"closet"))return 6;if(strstr(a,"shoji"))return 7;if(strstr(a,"shelf")||strstr(a,"cabinet")||strstr(a,"drawer")||strstr(a,"box"))return 12;return -1;}
void game_inspect(Game *g,int t){if(cells[g->cell].target<0||t<0||t>3){message(g,"調べる物はない。");return;}const Target *a=&targets[cells[g->cell].target+t];g->portrait=select_art(a->art);
  switch(a->action){
    case ACT_HideInCloset:g->hidden=1;g->mode=HIDDEN;g->portrait=-1;g->angle=((cells[g->cell].closet+2)&3)*64;g->x=centerx(g->cell)+dx[cells[g->cell].closet]*360;g->z=centerz(g->cell)+dz[cells[g->cell].closet]*(CELL_HALF-150);g->x=centerx(g->cell)+dx[cells[g->cell].closet]*(CELL_HALF-150);g->pitch=0;return;
    case ACT_InspectDiary:choice(g,P_SAVE);return;
    case ACT_InspectHost:message(g,host_text[(g->progress.returned==7)?3:(g->progress.returned&2)?2:(g->progress.returned&1)?1:0]);return;
    case ACT_TakeDrawerKey:if(flag(g,DRAWER))message(g,"鍵はもう使った。");else collect(g,14,"籠の中に鍵がある。\n引き出しの鍵を取った。");break;
    case ACT_InspectRoundTagDrawer:if(!flag(g,DRAWER))message(g,"引き出しに鍵が\nかかっている。");else if(flag(g,TAG))message(g,"丸の札はもう使った。");else collect(g,8,"引き出しに丸の札があった。");break;
    case ACT_InspectKeyBox:if(!flag(g,TAG))message(g,"鍵箱に丸い穴がある。\n丸の札は16番の客室に。");else if(!flag(g,KEYBOX)){choice(g,P_KNOBS);return;}else if(flag(g,BOX))message(g,"箱の鍵はもう使った。");else collect(g,3,"箱の鍵を取った。");break;
    case ACT_InspectMatchShelf:if(!flag(g,SHELF1)){choice(g,P_SHELF1);return;}if(!flag(g,SHELF2)){choice(g,P_SHELF2);return;}message(g,"棚はもうずらしてある。");break;
    case ACT_GiveMatch:if(!flag(g,SHELF2))message(g,"箱は棚の裏だ。");else if(!flag(g,BOX))message(g,"縞模様の箱には鍵がかかっている。");else collect(g,0,"マッチを取った。\n母屋へ持ち帰ろう。");break;
    case ACT_TakeBottle:if(!flag(g,CUPBOARD)){choice(g,P_CUPBOARD);return;}if(has(g,1))message(g,"もう空っぽだ。");else collect(g,4,"戸棚の中に空き瓶があった。");break;
    case ACT_InspectRinse:message(g,"桶に水が張ってある。\n瓶をすすげそうだ。");break;
    case ACT_TakeCloth:if(flag(g,FILTER))message(g,"手拭いはもう使った。");else collect(g,6,"籠の中にきれいな手拭いがあった。");break;
    case ACT_GiveOil:if(!flag(g,SPOUT)){choice(g,P_SPOUT);return;}if(!flag(g,FILTER))message(g,"手拭いを挟めそうだ。");else if(!flag(g,VALVE)){choice(g,P_VALVE);return;}else message(g,"きれいな瓶で汲めそうだ。");break;
    case ACT_TakeWeight:if(flag(g,WEIGHT))message(g,"重りはもう使った。");else collect(g,7,"道具箱の中に重りがあった。");break;
    case ACT_OpenBolt:if(!flag(g,WEIGHT))message(g,"戸棚が重い。\n大きな重りをかけよう。");else if(!flag(g,LIFT)){choice(g,P_LIFT);return;}else if(flag(g,CABINET))message(g,"蔵の鍵はもう使った。");else collect(g,9,"蔵の鍵を取った。");break;
    case ACT_PrepareWick:if(has(g,2))message(g,"芯はもう使った。");else collect(g,5,"机から切り揃えた\n灯籠の芯を取った。");break;
    case ACT_InspectLanternCabinet:message(g,flag(g,CABINET)?"戸棚は開いている。":"戸棚には鍵がかかっている。");break;
    case ACT_GiveLantern:if(!flag(g,CABINET))message(g,"まず戸棚を開けよう。");else if(!flag(g,LID)){choice(g,P_LID);return;}else message(g,"灯籠に芯がない。");break;
    case ACT_InspectStarLantern:message(g,"星印の灯籠は飾りだ。");break;
    case ACT_TakeShutterKey:if(flag(g,SHOJIKEY))message(g,"鍵はもう使った。");else collect(g,15,"棚に鍵がある。\n障子の鍵を取った。");break;
    case ACT_Puzzle7:if(!flag(g,SHOJIKEY))message(g,"障子に鍵がかかっている。");else if(!flag(g,SHOJI)){choice(g,P_SHOJI);return;}else message(g,"東の障子は開いている。");break;
    case ACT_Puzzle8:if(!flag(g,SHOJI))message(g,"まず障子を開けよう。");else if(!flag(g,WIND)){choice(g,P_WIND);return;}else message(g,"風除けは立ててある。");break;
    case ACT_InspectBells:if(!flag(g,WIND))message(g,"風除けの支度がまだだ。");else if(!flag(g,BELLS)){choice(g,P_BELLS);return;}else message(g,"鐘の音は遠ざかった。");break;
    case ACT_OpenFinalLatch:if(flag(g,SHOJI)&&flag(g,WIND)&&flag(g,BELLS)){setflag(g,ALTAR);message(g,"封印が解けた。\n送り火の間に入れる。");}else message(g,"障子、風除け、鐘。\n三つの支度がまだだ。");break;
    case ACT_InspectRite:message(g,!flag(g,STAND)?"灯籠を置く台だ。":!flag(g,FILL)?"灯油を入れるところだ。":"マッチで火を灯そう。");break;
    case ACT_ExchangeGuest0:case ACT_ExchangeGuest1:case ACT_ExchangeGuest2:case ACT_ExchangeGuest3:{int k=a->action-ACT_ExchangeGuest0;const char *m[]={"おにぎりが食べたい。\n部屋の鍵と交換しよう。","石鹸が欲しい。\n部屋の鍵と交換しよう。","枕が欲しい。\n部屋の鍵と交換しよう。","おにぎりが食べたい。\n部屋の鍵と交換しよう。"};message(g,has(g,k+16)?"ありがとう。 助かったよ。":m[k]);break;}
    case ACT_ExchangePickup0:case ACT_ExchangePickup1:case ACT_ExchangePickup2:case ACT_ExchangePickup3:{int k=a->action-ACT_ExchangePickup0;const char *m[]={"おにぎりを取った。","石鹸を取った。","枕を取った。","おにぎりを取った。"};if(g->progress.pickups&BIT(k))message(g,"もう何もない。");else{g->progress.pickups|=BIT(k);collect(g,10+k,m[k]);}break;}
    default:message(g,a->text[0]?a->text:"特に何もない。");break;
  }
  noise(g,0);
}
int game_items(const Game *g,int *items){int n=0;for(int i=0;i<22;i++)if(has(g,i))items[n++]=i;return n;}
void game_use(Game *g,int tool,int t){if(tool<0||tool>=22||!has(g,tool)){message(g,"道具がない。");return;}
 if(tool==20){message(g,"悪霊の方向に丸が光る。\n近いほど丸が大きく、\n点滅が速くなる。");return;}
 if(tool==21){message(g,"SELECTで今いる建物の\n地図が開く。");return;}
 if(t<0||cells[g->cell].target<0){int d,n=game_nearest_door(g,&d),k=locked_index(n);if(k>=0&&tool==16+(k%4)){g->progress.unlock[k]=1;open_edge(g,g->cell,d);g->door_event++;message(g,"部屋の鍵を開けた。");return;}message(g,"ここには使えない。");noise(g,0);return;}
 const Target *a=&targets[cells[g->cell].target+t];g->portrait=select_art(a->art);int act=a->action;
 if(tool==14&&act==ACT_InspectRoundTagDrawer){use(g,14);setflag(g,DRAWER);message(g,"引き出しの鍵を開けた。");}
 else if(tool==8&&act==ACT_InspectKeyBox){use(g,8);setflag(g,TAG);message(g,"丸の札を差した。\n鍵箱の覆いが外れた。");}
 else if(tool==3&&act==ACT_GiveMatch&&flag(g,SHELF2)){use(g,3);setflag(g,BOX);message(g,"縞模様の箱を開けた。\nもう一度調べてみよう。");}
 else if(tool==4&&act==ACT_InspectRinse){choice(g,P_RINSE);return;}
 else if(tool==6&&act==ACT_GiveOil&&flag(g,SPOUT)){use(g,6);setflag(g,FILTER);message(g,"手拭いを挟んだ。");}
 else if(tool==4&&act==ACT_GiveOil&&flag(g,RINSE)&&flag(g,VALVE)){use(g,4);give(g,1);message(g,"瓶に灯油を汲んだ。\n母屋へ持ち帰ろう。");}
 else if(tool==7&&act==ACT_OpenBolt){choice(g,P_WEIGHT);return;}
 else if(tool==9&&act==ACT_InspectLanternCabinet){use(g,9);setflag(g,CABINET);message(g,"戸棚の鍵を開けた。");}
 else if(tool==5&&act==ACT_GiveLantern&&flag(g,CABINET)&&flag(g,LID)){use(g,5);give(g,2);message(g,"芯を付けて灯籠を取った。\n母屋へ戻ろう。");}
 else if(tool==15&&act==ACT_Puzzle7){use(g,15);setflag(g,SHOJIKEY);message(g,"障子の鍵を開けた。");}
 else if(tool==2&&act==ACT_InspectRite&&flag(g,ALTAR)){setflag(g,STAND);message(g,"西の台に灯籠を置いた。");}
 else if(tool==1&&act==ACT_InspectRite&&flag(g,STAND)){setflag(g,FILL);message(g,"印まで灯油を入れた。");}
 else if(tool==0&&act==ACT_InspectRite&&flag(g,FILL)&&g->progress.returned==7){g->mode=CLEAR;return;}
 else if(act>=ACT_ExchangeGuest0&&act<=ACT_ExchangeGuest3&&tool==10+act-ACT_ExchangeGuest0){use(g,tool);give(g,16+act-ACT_ExchangeGuest0);message(g,"ありがとう。\n押入れのある部屋の鍵だよ。");}
 else message(g,"ここには使えない。");
 noise(g,0);
}
int game_choice_count(const Game *g){return g->choice==P_KNOBS?4:(g->choice==P_WIND||g->choice==P_BELLS)?3:2;}
const char *game_choice_label(const Game *g,int i){if(i==game_choice_count(g)-1)return "何もしない";switch(g->choice){
 case P_KNOBS:return (const char*[]){"左のつまみ","真ん中のつまみ","右のつまみ"}[i];
 case P_BELLS:return i?"小さい鐘":"大きい鐘";
 case P_WIND:return i?"西に立てる":"東に立てる";
 case P_SPOUT:return "蓋を外す";case P_LIFT:return "持ち上げる";case P_SHOJI:return "開く";case P_RINSE:return "瓶をすすぐ";case P_VALVE:return "栓を開く";case P_WEIGHT:return "重りをかける";case P_LID:return "蓋を開ける";case P_SHELF1:return "棚をずらす";case P_SHELF2:return "もう一度ずらす";case P_CUPBOARD:return "扉を開ける";case P_SAVE:return "記録する";default:return "実行する";}}
void game_choose(Game *g,int option){if(option==game_choice_count(g)-1){g->mode=EXPLORE;g->portrait=-1;return;}int f=-1,loud=0;const char *m="できた。";
 switch(g->choice){
 case P_KNOBS:{int seq[]={0,2,1};if(option!=seq[g->choice_step]){g->choice_step=0;message(g,"違うようだ。\n手がかりを探そう。");noise(g,0);return;}if(++g->choice_step<3){noise(g,0);return;}f=KEYBOX;m="鍵箱の蓋が開いた。";break;}
 case P_BELLS:{int seq[]={1,0,1};noise(g,option==0);if(option!=seq[g->choice_step]){message(g,"違うようだ。");return;}if(++g->choice_step<3)return;f=BELLS;m="鐘の音が遠ざかる。";break;}
 case P_WIND:if(option){message(g,"風を防げない。");break;}f=WIND;m="東に風除けを立てた。";break;
 case P_SPOUT:f=SPOUT;loud=1;m="蓋を外した。";break;case P_LIFT:f=LIFT;loud=1;m="戸棚を持ち上げた。\n中に鍵が見える。";break;
 case P_SHOJI:f=SHOJI;m="東の障子を開けた。";break;case P_RINSE:f=RINSE;loud=1;m="水で瓶をすすいだ。";break;
 case P_VALVE:f=VALVE;loud=1;m="栓を開いた。";break;case P_WEIGHT:f=WEIGHT;loud=1;use(g,7);m="重りをかけた。";break;
 case P_LID:f=LID;m="蓋を外した。";break;case P_SHELF1:f=SHELF1;loud=1;m="棚を少しずらした。";break;
 case P_SHELF2:f=SHELF2;loud=1;m="縞模様の箱に手が届く。";break;case P_CUPBOARD:f=CUPBOARD;loud=1;m="戸棚を開けた。";break;
 case P_SAVE:game_checkpoint(g);g->request_save=1;message(g,"日記帳に記録した。");return;}
 if(f>=0)setflag(g,f);message(g,m);if(g->choice!=P_BELLS)noise(g,loud);
}
/* Rotating compass and crystal share the same north-up world coordinates:
 * angle 0 faces north (-z), 64 faces east (+x). HUD up is always forward. */
static int round_div(int n,int d){return n<0?-((-n+d/2)/d):(n+d/2)/d;}
void game_compass_point(int angle,int cardinal,int radius,int *x,int *y){
 int a=(cardinal*64-angle)&255;
 *x=round_div(radius*turn_sin[a],4096);
 *y=-round_div(radius*turn_sin[(a+64)&255],4096);
}
static int root_u32(unsigned n){
 unsigned r=0,b=1u<<30;
 while(b>n)b>>=2;
 while(b){if(n>=r+b){n-=r+b;r=(r>>1)+b;}else r>>=1;b>>=2;}
 return (int)r;
}
int game_crystal_marks(const Game *g,CrystalMark marks[2]){
 const int limit=10*CELL_SIZE,radial=15;
 const int rates[10]={0,8,12,17,27,32,38,45,54,64};
 int count=0,s=turn_sin[g->angle&255],c=turn_sin[(g->angle+64)&255];
 for(int i=0;i<g->ghosts_count&&i<2;i++){
  const Ghost *e=&g->ghosts[i];
  int a=e->x-g->x,b=e->z-g->z;
  if(abs_i(a)>=limit||abs_i(b)>=limit)continue;
  unsigned d2=(unsigned)(a*a+b*b);if(d2>=(unsigned)(limit*limit))continue;
  int distance=root_u32(d2),range=1;
  while(range<9&&d2>(unsigned)(range*CELL_SIZE)*(range*CELL_SIZE))range++;
  CrystalMark m={0,0,8-round_div(distance*6,limit),rates[range],0};
  m.on=((g->frame/m.period)&1)==0;
  if(distance){
   int norm=distance+((unsigned)(distance*distance)<d2);
   int denom=norm*4096;
   m.x=round_div((a*c+b*s)*radial,denom);
   m.y=-round_div((a*s-b*c)*radial,denom);
  }
  marks[count++]=m;
 }
 return count;
}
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
 else if(g->mode==INSPECT){int n=game_target_count(g);cursor(g,edge,n);if(edge&OK){if(n)game_inspect(g,g->cursor);else message(g,"調べる物はない。");}else if(edge&BACK)g->mode=EXPLORE;}
 else if(g->mode==INVENTORY){int it[22],n=game_items(g,it);cursor(g,edge,n);if((edge&OK)&&n){g->tool=it[g->cursor];if(g->tool>=20)game_use(g,g->tool,-1);else{g->mode=USE_TARGET;g->cursor=0;}}else if(edge&BACK)g->mode=EXPLORE;}
 else if(g->mode==USE_TARGET){int n=game_target_count(g)+1;cursor(g,edge,n);if(edge&OK)game_use(g,g->tool,g->cursor==n-1?-1:g->cursor);else if(edge&BACK){g->mode=INVENTORY;g->cursor=0;}}
 else if(g->mode==EXPLORE){
   if(edge&MAP){g->mode=MAPVIEW;g->map_cell=g->cell;}
   else if(edge&TOOLS){g->mode=INVENTORY;g->cursor=0;}
   else if(edge&OK){int f=game_focus(g);if(f>=4)door(g);else if(f>=0)game_inspect(g,f);}
   else {int turn=((held&RIGHT)?3:0)-((held&LEFT)?3:0);if(g->look_x)turn=g->look_x>0?(g->look_x*4+126)/127:(g->look_x*4-126)/127;g->angle=(g->angle+turn)&255;
     int tilt=((held&LOOK_UP)?2:0)-((held&LOOK_DOWN)?2:0);
     if(g->look_y)tilt=g->look_y>0?(g->look_y*2+126)/127:(g->look_y*2-126)/127;
     g->pitch+=tilt;if(g->pitch>44)g->pitch=44;if(g->pitch<-44)g->pitch=-44;
     int f=g->move_y?g->move_y:(((held&UP)?127:0)-((held&DOWN)?127:0));
     int s=g->move_x?g->move_x:(((held&STRAFE_R)?127:0)-((held&STRAFE_L)?127:0));int moving=0;
     int dash=(held&RUN)&&g->stamina>0;
     if(f||s){int speed=dash?96:52,af=abs_i(f),as=abs_i(s);
       int norm=(af>as?af+as*3/8:as+af*3/8);if(norm<127)norm=127;
       int vx=((f*turn_sin[g->angle]+s*turn_sin[(g->angle+64)&255])*speed/norm)>>12;
       int vz=((-f*turn_sin[(g->angle+64)&255]+s*turn_sin[g->angle])*speed/norm)>>12;
       int oldx=g->x,oldz=g->z;try_move(g,g->x+vx,g->z);try_move(g,g->x,g->z+vz);moving=(oldx!=g->x||oldz!=g->z);}
     if(moving&&dash){g->rest=0;g->stamina-=5;if(g->stamina<0)g->stamina=0;}
     else if(!(held&RUN)&&++g->rest>36){g->stamina+=8;if(g->stamina>1000)g->stamina=1000;}
   }
 }
 for(int i=0;i<g->ghosts_count&&g->mode!=CAUGHT;i++)ghost_tick(g,&g->ghosts[i]);
}
