#include "render.h"
#include "boot_trace.h"
#include <psxgpu.h>
#include <psxetc.h>
#include <string.h>
#include <stdlib.h>
#define W 320
#define H 240
#define OT 512
#define PACKETS (96*1024)
#define NEAR 32
#define FAR 6500
enum {PLASTER,WOOD,FLOOR,TATAMI,FUSUMA,DOOR,CLOSET,SHOJI,CEILING,GHOST,HOST,GUEST,SHELF,DESK,JAR,LANTERN};
typedef struct {DISPENV disp;DRAWENV draw;uint32_t ot[OT];uint32_t pk[PACKETS/4];} Frame;
static Frame frames[2];
static Frame *frame;
static uint8_t *p;
static int active;
static uint16_t texpage,texclut[16],fontpage,fontclut;
static uint16_t texbuf[256*64];
static uint16_t fontbuf[256*64];
static int cx,cz,ss,cc;
static int polycount;
typedef struct {int x,y,z,u,v;} V;
static void *prim(int bucket,unsigned size){
 if(p+size>(uint8_t*)frame->pk+PACKETS)return 0;
 void *r=p;p+=size;addPrim(&frame->ot[bucket],r);return r;
}
static void rect(int x,int y,int w,int h,int r,int g,int b,int level){
 TILE *a=prim(level,sizeof(TILE));if(!a)return;setTile(a);setXY0(a,x,y);setWH(a,w,h);setRGB0(a,r,g,b);
}
static void image(int x,int y,int w,int h,int mat,int bright,int level){
 POLY_FT4 *a=prim(level,sizeof(POLY_FT4));if(!a)return;setPolyFT4(a);setRGB0(a,bright,bright,bright);a->tpage=texpage;a->clut=texclut[mat];
 int u=(mat&3)*64,v=(mat>>2)*64;setUV4(a,u,v,u+63,v,u,v+63,u+63,v+63);
 setXY4(a,x,y,x+w,y,x,y+h,x+w,y+h);
}
static unsigned rune(const char **s){unsigned n=(unsigned char)*(*s)++;if(n<128)return n;if(n<224){unsigned b=(unsigned char)*(*s)++;return ((n&31)<<6)|(b&63);}unsigned b=(unsigned char)*(*s)++,c=(unsigned char)*(*s)++;return ((n&15)<<12)|((b&63)<<6)|(c&63);}
static int glyph(unsigned u){int a=0,b=font_count-1;while(a<=b){int m=(a+b)/2;if(font_chars[m]==u)return m;if(font_chars[m]<u)a=m+1;else b=m-1;}return -1;}
static void text(int x,int y,int max,const char *s,int r,int g,int b,int level){
 int start=x,rows=0;
 while(*s&&rows<5){unsigned u=rune(&s);if(u==10){x=start;y+=16;rows++;continue;}if(x+14>max){x=start;y+=16;rows++;if(rows>=5)break;}
 int index=glyph(u);if(index>=0&&u!=' '){int tx=(index&15)*16,ty=(index>>4)*16;POLY_FT4 *a=prim(level,sizeof(POLY_FT4));if(!a)return;setPolyFT4(a);setRGB0(a,r,g,b);a->tpage=fontpage;a->clut=fontclut;setUV4(a,tx,ty,tx+15,ty,tx,ty+15,tx+15,ty+15);setXY4(a,x,y,x+16,y,x,y+16,x+16,y+16);}
 x+=u<128?9:15;}
}
static V transform(int x,int y,int z,int u,int v){int a=x-cx,b=z-cz;return (V){(a*cc+b*ss)>>12,y-415,(a*ss-b*cc)>>12,u,v};}
static V cut(V a,V b){int d=b.z-a.z,n=NEAR-a.z;return (V){a.x+(b.x-a.x)*n/d,a.y+(b.y-a.y)*n/d,NEAR,a.u+(b.u-a.u)*n/d,a.v+(b.v-a.v)*n/d};}
static int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
typedef struct {int x,y,u,v;} S;
static S project(V p){return (S){160+p.x*120/p.z,81-p.y*120/p.z,p.u*256,p.v*256};}
static int coordinate(S a,int axis){return axis?a.y:a.x;}
static S clipedge(S a,S b,int axis,int bound){
 int d=coordinate(b,axis)-coordinate(a,axis),n=bound-coordinate(a,axis);
 return (S){a.x+(b.x-a.x)*n/d,a.y+(b.y-a.y)*n/d,a.u+(b.u-a.u)*n/d,a.v+(b.v-a.v)*n/d};
}
static int clip_plane(S *src,int count,S *dest,int axis,int bound,int lower){
 int n=0;for(int i=0;i<count;i++){S a=src[i],b=src[(i+1)%count];int ai=lower?coordinate(a,axis)>=bound:coordinate(a,axis)<=bound,bi=lower?coordinate(b,axis)>=bound:coordinate(b,axis)<=bound;if(ai)dest[n++]=a;if(ai!=bi)dest[n++]=clipedge(a,b,axis,bound);}return n;
}
static void polygon(V *vertices,int count,int mat,int light,int depth){
 S p0[12],p1[12];
 for(int i=0;i<count;i++)p0[i]=project(vertices[i]);
 int n=clip_plane(p0,count,p1,0,0,1);if(n<3)return;
 n=clip_plane(p1,n,p0,0,W-1,0);if(n<3)return;
 n=clip_plane(p0,n,p1,1,0,1);if(n<3)return;
 n=clip_plane(p1,n,p0,1,159,0);if(n<3)return;
 if(n==4){
   POLY_FT4 *q=prim(depth,sizeof(POLY_FT4));if(!q)return;polycount++;
   S a=p0[0],b=p0[1],c=p0[3],d=p0[2];
   setPolyFT4(q);setRGB0(q,light,light,light);q->tpage=texpage;q->clut=texclut[mat];
   setXY4(q,a.x,a.y,b.x,b.y,c.x,c.y,d.x,d.y);
   setUV4(q,a.u>>8,a.v>>8,b.u>>8,b.v>>8,c.u>>8,c.v>>8,d.u>>8,d.v>>8);return;
 }
 for(int i=1;i<n-1;i++){
   if(polycount>2100)return;
   POLY_FT3 *q=prim(depth,sizeof(POLY_FT3));if(!q)return;polycount++;
   S a0=p0[0],a1=p0[i],a2=p0[i+1];
   setPolyFT3(q);setRGB0(q,light,light,light);q->tpage=texpage;q->clut=texclut[mat];setXY3(q,a0.x,a0.y,a1.x,a1.y,a2.x,a2.y);setUV3(q,a0.u>>8,a0.v>>8,a1.u>>8,a1.v>>8,a2.u>>8,a2.v>>8);
 }
}
static void quad(int x0,int y0,int z0,int x1,int y1,int z1,int x2,int y2,int z2,int x3,int y3,int z3,int mat,int shade){
 int u=(mat&3)*64,v=(mat>>2)*64;
 V src[4]={transform(x0,y0,z0,u,v+63),transform(x1,y1,z1,u+63,v+63),transform(x2,y2,z2,u+63,v),transform(x3,y3,z3,u,v)},out[6];
 int count=0,total=0;
 for(int i=0;i<4;i++){V a=src[i],b=src[(i+1)&3];if(a.z>=NEAR)out[count++]=a;if((a.z>=NEAR)!=(b.z>=NEAR))out[count++]=cut(a,b);}
 if(count<3)return;
 for(int i=0;i<count;i++)total+=out[i].z;
 int d=total/count;if(d>FAR)return;int light=clamp(shade-d/85,28,128);
 int depth=clamp(12+d/16,12,OT-1);
 polygon(out,count,mat,light,depth);
}
static void floorquad(int x,int z,int y,int mat,int shade){
 quad(x-512,y,z-512,x+512,y,z-512,x+512,y,z+512,x-512,y,z+512,mat,shade);
}
static void wallpart(int x,int z,int d,int left,int right,int bottom,int top,int mat,int shade){
 static const int dx[]={0,1,0,-1},dz[]={-1,0,1,0};
 int bx=x+dx[d]*512,bz=z+dz[d]*512,rx=dx[(d+1)&3],rz=dz[(d+1)&3];
 quad(bx+rx*left,bottom,bz+rz*left,bx+rx*right,bottom,bz+rz*right,bx+rx*right,top,bz+rz*right,bx+rx*left,top,bz+rz*left,mat,shade);
}
static void box(int x,int y,int z,int wx,int hy,int wz,int mat,int front){
 int a=x-wx,b=x+wx,c=z-wz,d=z+wz,t=y+hy;
 quad(a,y,c,b,y,c,b,t,c,a,t,c,front,110);
 quad(b,y,c,b,y,d,b,t,d,b,t,c,mat,85);
 quad(b,y,d,a,y,d,a,t,d,b,t,d,mat,95);
 quad(a,y,d,a,y,c,a,t,c,a,t,d,mat,84);
 quad(a,t,c,b,t,c,b,t,d,a,t,d,mat,96);
}
static void render_world(const Game *g){
 cx=g->x;cz=g->z;ss=turn_sin[g->angle];cc=turn_sin[(g->angle+64)&255];polycount=0;
 for(int i=0;i<CELL_COUNT;i++){
   const Cell *c=&cells[i];if(c->region!=g->region)continue;
   int x=c->x*1024,z=c->z*1024;if(abs(x-cx)>FAR||abs(z-cz)>FAR)continue;
   int forward=((x-cx)*ss-(z-cz)*cc)>>12,lateral=((x-cx)*cc+(z-cz)*ss)>>12;
   if(forward < -1000||abs(lateral)>forward+1700)continue;
   floorquad(x,z,0,c->room?TATAMI:FLOOR,110);floorquad(x,z,800,CEILING,79);
   for(int d=0;d<4;d++){
      int kind=c->wall[d];if(!kind)continue;
      // Draw only interior-facing walls. Open doors are a gap between jambs.
      if((d==0&&cz<z-512)||(d==1&&cx>x+512)||(d==2&&cz>z+512)||(d==3&&cx<x-512))continue;
      int sh=d&1?90:110;
      if(kind==1||kind==6){
        if(c->closet==d){wallpart(x,z,d,-512,-360,0,800,WOOD,sh);wallpart(x,z,d,360,512,0,800,WOOD,sh);wallpart(x,z,d,-360,360,0,690,CLOSET,sh);wallpart(x,z,d,-360,360,690,800,WOOD,sh);}
        else if(kind==6){wallpart(x,z,d,-512,512,0,230,WOOD,sh);wallpart(x,z,d,-512,-340,230,800,PLASTER,sh);wallpart(x,z,d,340,512,230,800,PLASTER,sh);wallpart(x,z,d,-340,340,230,640,SHOJI,sh);wallpart(x,z,d,-340,340,640,800,PLASTER,sh);}
        else {wallpart(x,z,d,-512,512,0,230,WOOD,sh);wallpart(x,z,d,-512,512,230,800,PLASTER,sh);}
      }else{
        wallpart(x,z,d,-512,-330,0,800,WOOD,sh);wallpart(x,z,d,330,512,0,800,WOOD,sh);wallpart(x,z,d,-330,330,700,800,PLASTER,sh);
        if(!game_edge_open(g,i,d))wallpart(x,z,d,-330,330,0,700,kind==2?FUSUMA:DOOR,sh);
      }
   }
   // A few world-space objects in room interiors, positioned away from doors.
   if(c->room&&i==g->cell){
     int d=0;for(int j=0;j<4;j++)if(c->next[j]>=0){d=j;break;}
     int rx=(d==0?1:d==2?-1:0),rz=(d==1?1:d==3?-1:0);
     box(x+rx*250,0,z+rz*250,115,160,115,WOOD,DESK);
     if(c->guest)box(x-rx*250,0,z-rz*250,95,420,80,WOOD,i==81?HOST:GUEST);
   }
 }
 for(int i=0;i<g->ghosts_count;i++){const Ghost *e=&g->ghosts[i];
  if(g->hidden&&e->cell!=g->cell)continue;
  if(!game_visible(g,g->x,g->z,e->x,e->z))continue;
  box(e->x,150,e->z,95,450,65,WOOD,GHOST);
  box(e->x,600,e->z,85,180,70,GHOST,GHOST);
  box(e->x-105,230,e->z,35,270,35,WOOD,WOOD);box(e->x+105,230,e->z,35,270,35,WOOD,WOOD);
  box(e->x-45,0,e->z,36,170,45,WOOD,WOOD);box(e->x+45,0,e->z,36,170,45,WOOD,WOOD);
 }
}
static void panel(const char *s,int portrait){
 text(12,168,312,s,128,128,128,0);
 if(portrait>=0)image(237,80,72,72,portrait,122,1);
 rect(6,160,308,75,22,19,18,2);
 rect(4,158,312,79,154,134,102,3);
}
static void list(const char **items,int n,int cursor){
 int base=n>4?cursor/4*4:0;
 for(int i=base;i<n&&i<base+4;i++){
  text(25,167+(i-base)*16,311,items[i],128,128,128,0);
  if(i==cursor)rect(12,171+(i-base)*16,7,7,230,198,126,0);
 }
 if(base+4<n)text(296,218,315,"V",128,128,128,0);
 if(base>0)text(296,164,315,"^",128,128,128,0);
 rect(6,160,308,75,22,19,18,2);rect(4,158,312,79,154,134,102,3);
}
static void mapview(const Game *g){
 int minx=1000,maxx=-1000,minz=1000,maxz=-1000;
 for(int i=0;i<CELL_COUNT;i++)if(cells[i].region==g->region){if(cells[i].x<minx)minx=cells[i].x;if(cells[i].x>maxx)maxx=cells[i].x;if(cells[i].z<minz)minz=cells[i].z;if(cells[i].z>maxz)maxz=cells[i].z;}
 int sz=g->region==0?30:12;while((maxx-minx+1)*sz>288||(maxz-minz+1)*sz>174)sz--;
 int ox=(W-(maxx-minx+1)*sz)/2-minx*sz,oz=(184-(maxz-minz+1)*sz)/2-minz*sz+8;
 text(12,210,308,cells[g->map_cell].name,128,128,128,0);
 for(int i=0;i<CELL_COUNT;i++)if(cells[i].region==g->region){
  int x=ox+cells[i].x*sz,y=oz+cells[i].z*sz;
  if(i==g->cell){int d=((g->angle+32)&255)/64;rect(x+sz/2-1,y+sz/2-1,3,3,255,200,80,0);rect(x+sz/2-1+(d==1?2:d==3?-2:0),y+sz/2-1+(d==2?2:d==0?-2:0),3,3,255,200,80,0);}
  if(i==g->map_cell){rect(x,y,sz,1,245,185,92,0);rect(x,y+sz-1,sz,1,245,185,92,0);rect(x,y,1,sz,245,185,92,0);rect(x+sz-1,y,1,sz,245,185,92,0);}
  for(int d=0;d<4;d++)if(cells[i].wall[d]){int v=cells[i].wall[d],gap=v>=2&&v<=5;
   if(d==0||d==2){int yy=y+(d==2?sz-1:0);rect(x,yy,gap?sz/3:sz,1,60,47,40,1);if(gap)rect(x+sz*2/3,yy,sz-sz*2/3,1,60,47,40,1);}
   else{int xx=x+(d==1?sz-1:0);rect(xx,y,1,gap?sz/3:sz,60,47,40,1);if(gap)rect(xx,y+sz*2/3,1,sz-sz*2/3,60,47,40,1);}}
  rect(x,y,sz-1,sz-1,game_locked(g,i)?80:cells[i].room?152:192,game_locked(g,i)?72:cells[i].room?132:180,game_locked(g,i)?60:cells[i].room?96:153,2);
 }
 rect(0,0,320,240,17,16,14,4);
}
void render_init(void){
 ResetGraph(0);
 for(int i=0;i<2;i++){SetDefDrawEnv(&frames[i].draw,0,i*240,W,H);SetDefDispEnv(&frames[i].disp,0,i*240,W,H);setRGB0(&frames[i].draw,6,5,5);frames[i].draw.isbg=1;frames[i].draw.dtd=1;ClearOTagR(frames[i].ot,OT);}
 #ifdef YOMOTSU_BOOT_TRACE
 PutDispEnv(&frames[0].disp);PutDrawEnv(&frames[0].draw);SetDispMask(1);
 #endif
 boot_trace(0x000000ff);
 texpage=getTPage(0,0,320,0);fontpage=getTPage(0,0,896,0);
 memset(texbuf,0,sizeof(texbuf));
 for(int i=0;i<16;i++){
  const uint8_t *b=material_texels[i];int xx=(i&3)*16,yy=(i>>2)*64;for(int y=0;y<64;y++)for(int x=0;x<16;x++)texbuf[(yy+y)*64+xx+x]=b[y*32+x*2]|(b[y*32+x*2+1]<<8);
  RECT cr={320,(short)(256+i),16,1};LoadImage(&cr,(uint32_t*)material_palettes[i]);DrawSync(0);texclut[i]=getClut(320,256+i);
 }
 boot_trace(0x000080ff);
 RECT tr={320,0,64,256};LoadImage(&tr,(uint32_t*)texbuf);DrawSync(0);
 boot_trace(0x00ffff00);
 memset(fontbuf,0,sizeof(fontbuf));for(int i=0;i<font_count&&i<256;i++){int xx=(i&15)*4,yy=(i>>4)*16;
  for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(font_bitmap[i][y*2+x/8]&(0x80>>(x&7)))fontbuf[(yy+y)*64+xx+x/4]|=1<<((x&3)*4);}
 RECT f={896,0,64,256};LoadImage(&f,(uint32_t*)fontbuf);DrawSync(0);
 boot_trace(0x00ff0000);
 static uint16_t fc[16]={0,0x7fff};RECT fc_r={896,256,16,1};LoadImage(&fc_r,(uint32_t*)fc);DrawSync(0);fontclut=getClut(896,256);
 active=0;SetDispMask(1);
}
void render_frame(const Game *g){
 frame=&frames[active];p=(uint8_t*)frame->pk;ClearOTagR(frame->ot,OT);
 if(g->mode==TITLE){text(82,52,315,"黄泉津宿り",128,120,102,0);text(108,78,310,"PlayStation",110,98,85,0);
  const char *l[]={"はじめから","つづきから"};list(l,2,g->cursor);if(!g->saved)text(165,183,313,"きろくなし",75,75,75,0);rect(0,0,320,240,15,8,8,10);}
 else if(g->mode==MAPVIEW)mapview(g);
 else if(g->mode==CAUGHT){image(80,8,160,146,GHOST,128,1);panel(g->alert?"あくりょうに つかまった。":"あくりょうに つかまった。\n○：きろくから やりなおす",-1);}
 else if(g->mode==CLEAR){text(24,70,315,"おくりびが ともる。\nめを とじて、ひといき。\nひらくと、あさの ひかり。\nおわり",128,123,105,0);rect(0,0,320,240,60,39,25,10);}
 else{
   render_world(g);
   if(g->hidden){rect(0,0,140,158,15,10,8,4);rect(180,0,140,158,15,10,8,4);}
   text(8,4,120,"たいりょく",128,128,128,0);rect(73,6,g->stamina*76/1000,8,180,164,127,0);rect(73,6,76,8,25,19,18,2);
   static const char *dirs[]={"きた","ひがし","みなみ","にし"};
   text(255,4,319,dirs[((g->angle+32)&255)/64],128,128,128,0);
   int mask=game_crystal(g);for(int i=0;i<4;i++)rect(286+(i&1)*12,126+(i>>1)*12,10,10,mask&(1<<i)?160:22,mask&(1<<i)?230:31,mask&(1<<i)?245:37,0);
   rect(282,122,30,30,75,80,82,2);
   if(g->alert)text(100,104,314,"あくりょうに みつかった！",128,65,65,0);
   if(g->noise)text(8,138,280,"ものおとを たてた！",128,94,55,0);
   switch(g->mode){
    case INTRO:panel(intro[g->intro],g->intro?HOST:-1);break;
    case DIALOG:panel(g->dialog?g->dialog:"",g->portrait);break;
    case COMMAND:{const char *l[]={"しらべる","どうぐ"};list(l,2,g->cursor);break;}
    case INSPECT:{const char *l[4];int n=game_target_count(g);for(int i=0;i<n;i++)l[i]=game_target_label(g,i);list(l,n,g->cursor);break;}
    case INVENTORY:{int it[22];const char*l[22];int n=game_items(g,it);for(int i=0;i<n;i++)l[i]=tool_labels[it[i]];list(l,n,g->cursor);break;}
    case USE_TARGET:{const char*l[5];int n=game_target_count(g);for(int i=0;i<n;i++)l[i]=game_target_label(g,i);l[n]="とびら";list(l,n+1,g->cursor);break;}
    case CHOICE:{const char*l[4];int n=game_choice_count(g);for(int i=0;i<n;i++)l[i]=game_choice_label(g,i);list(l,n,g->cursor);break;}
    case HIDDEN:panel("おしいれに かくれている。\n○で でる。",-1);break;
    case PAUSED:panel("ポーズ\nSTART：もどる",-1);break;
    default:text(12,166,312,cells[g->cell].name,128,128,128,0);text(12,186,312,"○：しらべる／とびら",105,105,98,0);text(12,210,312,"□：どうぐ　SELECT：ちず",110,110,105,0);rect(6,160,308,75,22,19,18,2);rect(4,158,312,79,154,134,102,3);break;
   }
 }
 DrawSync(0);VSync(2);PutDispEnv(&frames[active^1].disp);DrawOTagEnv(&frame->ot[OT-1],&frame->draw);active^=1;
}
