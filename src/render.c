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
static uint16_t texpage,texclut[16],fontpages[10],fontclut;
static uint16_t texbuf[256*64];
static uint16_t fontbuf[256*64];
static int cx,cz,ss,cc,ps,pc;
static int polycount;
typedef struct {int x,y,z,u,v;} V;
static void *prim(int bucket,unsigned size){
 if(p+size>(uint8_t*)frame->pk+PACKETS)return 0;
 void *r=p;p+=size;addPrim(&frame->ot[bucket],r);return r;
}
static void rect(int x,int y,int w,int h,int r,int g,int b,int level){
 TILE *a=prim(level,sizeof(TILE));if(!a)return;setTile(a);setXY0(a,x,y);setWH(a,w,h);setRGB0(a,r,g,b);
}
static void hud_tri(int x0,int y0,int x1,int y1,int x2,int y2,int r,int g,int b,int level){
 POLY_F3 *a=prim(level,sizeof(POLY_F3));if(!a)return;
 setPolyF3(a);setXY3(a,x0,y0,x1,y1,x2,y2);setRGB0(a,r,g,b);
}
static void hud_disk(int x,int y,int radius,int r,int g,int b,int level){
 for(int a=0;a<256;a+=16){
  int n=(a+16)&255;
  int x0=x+((radius*turn_sin[a]+2048)>>12),y0=y-((radius*turn_sin[(a+64)&255]+2048)>>12);
  int x1=x+((radius*turn_sin[n]+2048)>>12),y1=y-((radius*turn_sin[(n+64)&255]+2048)>>12);
  hud_tri(x,y,x0,y0,x1,y1,r,g,b,level);
 }
}
/* A small four-letter rotating compass rose; shapes are native GPU geometry,
 * not an image added by the emulator. Labels rotate with the disc but stay upright. */
static void tiny_cardinal(int x,int y,int cardinal,int r,int g,int b){
 static const unsigned char rows[4][5]={{17,25,21,19,17},{31,16,30,16,31},{31,16,31,1,31},{17,17,21,21,10}};
 for(int j=0;j<5;j++)for(int i=0;i<5;i++)if(rows[cardinal][j]&(16>>i))rect(x-2+i,y-2+j,1,1,r,g,b,0);
}
static void compass(const Game *g){
 const int x=292,y=25;
 int nx,ny,ex,ey;
 game_compass_point(g->angle,0,12,&nx,&ny);
 game_compass_point(g->angle,1,4,&ex,&ey);
 /* Ordering table is last-in-first-out, so draw foreground first. */
 rect(x-1,1,3,3,225,208,162,0);
 hud_disk(x,y,2,222,213,190,0);
 hud_tri(x+nx,y+ny,x+ex,y+ey,x-ex,y-ey,226,88,73,0);
 hud_tri(x-nx,y-ny,x+ex,y+ey,x-ex,y-ey,186,185,171,0);
 for(int i=0;i<4;i++){
  int dx,dy;game_compass_point(g->angle,i,17,&dx,&dy);
  tiny_cardinal(x+dx,y+dy,i,i==0?239:188,i==0?115:185,i==0?90:169);
 }
 hud_disk(x,y,20,22,23,25,0);
 hud_disk(x,y,22,132,120,96,0);
 hud_disk(x,y,23,39,39,37,0);
}
static void crystal(const Game *g){
 const int x=291,y=130;
 CrystalMark marks[2];int n=game_crystal_marks(g,marks);
 for(int i=0;i<n;i++)if(marks[i].on){
  /* The same luminous colour makes overlapping marks a visual OR. */
  hud_disk(x+marks[i].x,y+marks[i].y,marks[i].radius,135,242,229,0);
 }
 rect(x-1,y-1,3,3,100,156,157,0);
 rect(x-1,y-19,3,2,89,155,160,0);
 rect(x-1,y+18,3,2,59,96,102,0);
 rect(x-19,y-1,2,3,59,96,102,0);
 rect(x+18,y-1,2,3,59,96,102,0);
 hud_disk(x,y,22,15,36,43,0);
 hud_disk(x,y,24,85,146,148,0);
 hud_disk(x,y,25,45,56,59,0);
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
 int index=glyph(u);if(index>=0&&index<2560&&u!=' '){int tx=(index&15)*16,ty=((index&255)>>4)*16;POLY_FT4 *a=prim(level,sizeof(POLY_FT4));if(!a)return;setPolyFT4(a);setRGB0(a,r,g,b);a->tpage=fontpages[index>>8];a->clut=fontclut;setUV4(a,tx,ty,tx+15,ty,tx,ty+15,tx+15,ty+15);setXY4(a,x,y,x+16,y,x,y+16,x+16,y+16);}
 x+=u<128?9:15;}
}
static V transform(int x,int y,int z,int u,int v){int a=x-cx,b=z-cz;int horiz=(a*ss-b*cc)>>12,vert=y-EYE_HEIGHT;return (V){(a*cc+b*ss)>>12,(vert*pc-horiz*ps)>>12,(vert*ps+horiz*pc)>>12,u,v};}
static int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
typedef struct {int x,y,u,v;} S;
/* Clip in camera space, not on an already projected screen. UVs carry
 * 8 fractional bits all the way to the native GPU packet. */
static int plane_distance(V p,int plane){
 switch(plane){
  case 0:return p.z-NEAR;
  case 1:return FAR-p.z;
  case 2:return 120*p.x+160*p.z;
  case 3:return 159*p.z-120*p.x;
  case 4:return 81*p.z-120*p.y;
  default:return 78*p.z+120*p.y;
 }
}
static V interpolate(V a,V b,int t,int scale){
 return (V){a.x+(b.x-a.x)*t/scale,a.y+(b.y-a.y)*t/scale,a.z+(b.z-a.z)*t/scale,
            a.u+(b.u-a.u)*t/scale,a.v+(b.v-a.v)*t/scale};
}
static int clip_plane(const V *src,int count,V *dest,int plane){
 int n=0;
 for(int i=0;i<count;i++){
  V a=src[i],b=src[(i+1)%count];
  int da=plane_distance(a,plane),db=plane_distance(b,plane);
  if(da>=0)dest[n++]=a;
  if((da<0)!=(db<0)){
   // Compute t in camera space. Shared edges use a canonical direction
   // to prevent integer rounding from opening seams.
   if(da<0){V tmp=a;a=b;b=tmp;int d=da;da=db;db=d;}
   int t=da<=524287?(da*4096)/(da-db):(int)((int64_t)da*4096/(da-db));
   dest[n++]=interpolate(a,b,t,4096);
  }
 }
 return n;
}
static S project(V p){
 int z=p.z<NEAR?NEAR:p.z;
 return (S){clamp(160+p.x*120/z,0,W-1),clamp(81-p.y*120/z,0,159),p.u,p.v};
}
static void polygon(const V *vertices,int mat,int light){
 /* Convex quads entirely inside a clip plane need no clipping there.
  * Reject off-screen sub-quads before copying or projecting anything. */
 unsigned clip=0;
 for(int plane=0;plane<6;plane++){
  int outside=0;
  for(int i=0;i<4;i++)outside+=plane_distance(vertices[i],plane)<0;
  if(outside==4)return;
  if(outside)clip|=1u<<plane;
 }
 V pts[2][12];int n=4,buf=0;const V *visible=vertices;
 if(clip){
  memcpy(pts[0],vertices,4*sizeof(V));
  for(int i=0;i<6;i++)if(clip&(1u<<i)){
   n=clip_plane(pts[buf],n,pts[buf^1],i);if(n<3)return;buf^=1;
  }
  visible=pts[buf];
 }
 S p0[12];int sum=0;
 for(int i=0;i<n;i++){p0[i]=project(visible[i]);sum+=visible[i].z;}
 int depth=clamp(12+sum/n/16,12,OT-1);
 if(polycount>=2100)return;
 if(n==4){
   POLY_FT4 *q=prim(depth,sizeof(POLY_FT4));if(!q)return;polycount++;
   S a=p0[0],b=p0[1],c=p0[3],d=p0[2];
   setPolyFT4(q);setRGB0(q,light,light,light);q->tpage=texpage;q->clut=texclut[mat];
   setXY4(q,a.x,a.y,b.x,b.y,c.x,c.y,d.x,d.y);
   setUV4(q,a.u>>8,a.v>>8,b.u>>8,b.v>>8,c.u>>8,c.v>>8,d.u>>8,d.v>>8);return;
 }
 for(int i=1;i<n-1;i++){
   if(polycount>=2100)return;
   POLY_FT3 *q=prim(depth,sizeof(POLY_FT3));if(!q)return;polycount++;
   S a0=p0[0],a1=p0[i],a2=p0[i+1];
   setPolyFT3(q);setRGB0(q,light,light,light);q->tpage=texpage;q->clut=texclut[mat];
   setXY3(q,a0.x,a0.y,a1.x,a1.y,a2.x,a2.y);setUV3(q,a0.u>>8,a0.v>>8,a1.u>>8,a1.v>>8,a2.u>>8,a2.v>>8);
 }
}
static inline int power_div(int a,int shift){return (a+(a<0?((1<<shift)-1):0))>>shift;}
static V gridlerp(V a,V b,int t,int shift){
 return (V){a.x+power_div((b.x-a.x)*t,shift),a.y+power_div((b.y-a.y)*t,shift),a.z+power_div((b.z-a.z)*t,shift),
            a.u+power_div((b.u-a.u)*t,shift),a.v+power_div((b.v-a.v)*t,shift)};
}
static V gridpoint(const V *q,int x,int y,int shift){
 V a=gridlerp(q[0],q[1],x,shift),b=gridlerp(q[3],q[2],x,shift);
 return gridlerp(a,b,y,shift);
}
static void quad(int x0,int y0,int z0,int x1,int y1,int z1,int x2,int y2,int z2,int x3,int y3,int z3,int mat,int shade){
 int u=(mat&3)*64*256,v=(mat>>2)*64*256,k=63*256;
 V src[4]={transform(x0,y0,z0,u,v+k),transform(x1,y1,z1,u+k,v+k),transform(x2,y2,z2,u+k,v),transform(x3,y3,z3,u,v)};
 int lo=src[0].z,hi=lo,sum=0;
 for(int i=0;i<4;i++){int z=src[i].z;if(z<lo)lo=z;if(z>hi)hi=z;sum+=z;}
 if(hi<NEAR||lo>FAR)return;
 for(int plane=2;plane<6;plane++){
  int any=0;for(int i=0;i<4;i++)any|=plane_distance(src[i],plane)>=0;if(!any)return;
 }
 int light=clamp(shade-clamp(sum/4,NEAR,FAR)/85,28,128);
 // PS1 uses affine texture interpolation. Subdivide only nearby surfaces
 // with large perspective depth differences. Keep the original UV region
 // and shade consistent across sub-polygons.
 int n=1;
 if(hi-lo>128&&lo<1800)n=2;
 if(hi-lo>240&&lo<700)n=4;
 if(n==1){polygon(src,mat,light);return;}
 V grid[5][5];
 for(int y=0;y<=n;y++)for(int x=0;x<=n;x++)grid[y][x]=gridpoint(src,x,y,n==2?1:2);
 for(int y=0;y<n;y++)for(int x=0;x<n;x++){
  V sub[4]={grid[y][x],grid[y][x+1],grid[y+1][x+1],grid[y+1][x]};
  polygon(sub,mat,light);
 }
}
static void floorrect(int x,int z,int wx,int wz,int y,int mat,int shade){
 quad(x-wx,y,z-wz,x+wx,y,z-wz,x+wx,y,z+wz,x-wx,y,z+wz,mat,shade);
}
static const int vx4[]={0,1,0,-1},vz4[]={-1,0,1,0};
static void wallpart(int x,int z,int d,int edge,int left,int right,int bottom,int top,int mat,int shade){
 int bx=x+vx4[d]*edge,bz=z+vz4[d]*edge,rx=vx4[(d+1)&3],rz=vz4[(d+1)&3];
 if((cx-bx)*vx4[d]+(cz-bz)*vz4[d]>0)return;
 quad(bx+rx*left,bottom,bz+rz*left,bx+rx*right,bottom,bz+rz*right,bx+rx*right,top,bz+rz*right,bx+rx*left,top,bz+rz*left,mat,shade);
}
static void wall_edge(const Game *g,int i,int x,int z,int d,int edge,int half){
 const Cell *c=&cells[i];int kind=c->wall[d],sh=d&1?90:110;
 if(!kind)return;
 #define WALL(l,r,b,t,m) wallpart(x,z,d,edge,(l),(r),(b),(t),(m),sh)
 if(kind==1||kind==6){
  if(c->closet==d){WALL(-half,-360,0,800,WOOD);WALL(360,half,0,800,WOOD);WALL(-360,360,0,690,CLOSET);WALL(-360,360,690,800,WOOD);}
  else if(kind==6){WALL(-half,half,0,230,WOOD);WALL(-half,-360,230,800,PLASTER);WALL(360,half,230,800,PLASTER);WALL(-360,360,230,650,SHOJI);WALL(-360,360,650,800,PLASTER);}
  else{WALL(-half,half,0,230,WOOD);WALL(-half,half,230,800,PLASTER);}
 }else{
  WALL(-half,-DOOR_HALF,0,800,WOOD);WALL(DOOR_HALF,half,0,800,WOOD);
  WALL(-DOOR_HALF,DOOR_HALF,700,800,PLASTER);
  if(!game_edge_open(g,i,d))WALL(-DOOR_HALF,DOOR_HALF,0,700,kind==2?FUSUMA:DOOR);
 }
 #undef WALL
}
static void cell_geometry(const Game *g,int i,int x,int z){
 const Cell *c=&cells[i];
 if(c->room){
  floorrect(x,z,CELL_HALF,CELL_HALF,0,TATAMI,110);floorrect(x,z,CELL_HALF,CELL_HALF,800,CEILING,79);
  for(int d=0;d<4;d++)wall_edge(g,i,x,z,d,CELL_HALF,CELL_HALF);
  return;
 }
 floorrect(x,z,HALL_HALF,HALL_HALF,0,FLOOR,110);floorrect(x,z,HALL_HALF,HALL_HALF,800,CEILING,79);
 for(int d=0;d<4;d++){
  if(!game_hall_arm(i,d)){wall_edge(g,i,x,z,d,HALL_HALF,HALL_HALF);continue;}
  int middle=(HALL_HALF+CELL_HALF)/2,len=(CELL_HALF-HALL_HALF)/2;
  int ax=x+vx4[d]*middle,az=z+vz4[d]*middle;
  int wx=(d&1)?len:HALL_HALF,wz=(d&1)?HALL_HALF:len;
  floorrect(ax,az,wx,wz,0,FLOOR,110);floorrect(ax,az,wx,wz,800,CEILING,79);
  for(int j=1;j<=3;j+=2){
   int s=(d+j)&3,shade=s&1?90:110;
   wallpart(ax,az,s,HALL_HALF,-len,len,0,230,WOOD,shade);
   wallpart(ax,az,s,HALL_HALF,-len,len,230,800,PLASTER,shade);
  }
  wall_edge(g,i,x,z,d,CELL_HALF,HALL_HALF);
 }
}
static void box(int x,int y,int z,int wx,int hy,int wz,int mat,int front){
 int a=x-wx,b=x+wx,c=z-wz,d=z+wz,t=y+hy;
 int inside=cx>=a&&cx<=b&&cz>=c&&cz<=d&&EYE_HEIGHT>=y&&EYE_HEIGHT<=t;
 if(inside||cz<=c)quad(a,y,c,b,y,c,b,t,c,a,t,c,front,110);
 if(inside||cx>=b)quad(b,y,c,b,y,d,b,t,d,b,t,c,mat,85);
 if(inside||cz>=d)quad(b,y,d,a,y,d,a,t,d,b,t,d,mat,95);
 if(inside||cx<=a)quad(a,y,d,a,y,c,a,t,c,a,t,d,mat,84);
 if(inside||EYE_HEIGHT>=t)quad(a,t,c,b,t,c,b,t,d,a,t,d,mat,96);
}
static void cylinder(int x,int y,int z,int radius,int h,int mat){
 static const int cx8[]={256,181,0,-181,-256,-181,0,181},cz8[]={0,181,256,181,0,-181,-256,-181};
 for(int i=0;i<8;i++){int j=(i+1)&7,a=x+radius*cx8[i]/256,b=z+radius*cz8[i]/256,c=x+radius*cx8[j]/256,d=z+radius*cz8[j]/256;
  quad(a,y,b,c,y,d,c,y+h,d,a,y+h,b,mat,100);
 }
 floorrect(x,z,radius*181/256,radius*181/256,y+h,mat,80);
}
static void draw_object(int cell,int t,const ObjectPose *p){
 int x=p->x,z=p->z,y=p->y,wx=p->wx,wz=p->wz,h=p->height;
 switch(p->kind){
 case OBJ_CLOSET:return; // real wall fixture already drawn
 case OBJ_SHOJI:
  if(p->dir>=0&&cells[cell].wall[p->dir]==6)return;
  box(x,y,z,wx,h,wz,SHOJI,SHOJI);break;
 case OBJ_SCROLL:
  box(x,y,z,wx,h,wz,PLASTER,PLASTER);
  box(x,y,z,wx+6,18,wz+6,WOOD,WOOD);box(x,y+h-18,z,wx+6,18,wz+6,WOOD,WOOD);break;
 case OBJ_DESK:
  for(int a=-1;a<=1;a+=2)for(int b=-1;b<=1;b+=2)box(x+a*(wx-27),0,z+b*(wz-27),25,h-45,25,WOOD,WOOD);
  box(x,h-45,z,wx,45,wz,WOOD,DESK);break;
 case OBJ_SHELF:box(x,0,z,wx,h,wz,WOOD,SHELF);break;
 case OBJ_PERSON:{
  const char *art=targets[cells[cell].target+t].art;int mat=strstr(art,"host")?HOST:GUEST;
  box(x,0,z,70,210,65,WOOD,WOOD);box(x,210,z,wx,310,wz,WOOD,mat);
  box(x,520,z,75,150,70,mat,mat);break;}
 case OBJ_CUP:
  box(x,0,z,wx,110,wz,WOOD,WOOD);cylinder(x,110,z,52,115,PLASTER);break;
 case OBJ_TRAY:
  box(x,0,z,wx,100,wz,WOOD,WOOD);box(x,100,z,wx,22,wz,WOOD,DESK);break;
 case OBJ_BUCKET:case OBJ_BASKET:cylinder(x,0,z,wx,h,WOOD);break;
 case OBJ_JAR:cylinder(x,0,z,wx,h-70,JAR);cylinder(x,h-70,z,wx/2,70,JAR);break;
 case OBJ_LANTERN:box(x,0,z,wx,h,wz,WOOD,LANTERN);break;
 case OBJ_ALTAR:box(x,0,z,wx,h,wz,WOOD,SHELF);break;
 case OBJ_BELLS:
  box(x,0,z,wx,100,wz,WOOD,WOOD);cylinder(x-90,100,z,55,140,JAR);cylinder(x+72,100,z,86,235,JAR);break;
 case OBJ_WIND:box(x,0,z,wx,h,wz,WOOD,SHOJI);break;
 default:box(x,0,z,wx,h,wz,WOOD,DESK);break;
 }
}
/* A closed door/wall occludes the entire room behind it. Only cells
 * connected through open passages can be visible. Preserve draw order. */
static uint8_t visible_cells[CELL_COUNT];
static void connected_cells(const Game *g){
 int16_t queue[CELL_COUNT];int head=0,tail=0;
 memset(visible_cells,0,sizeof(visible_cells));
 queue[tail++]=g->cell;visible_cells[g->cell]=1;
 while(head<tail){
  int i=queue[head++];
  for(int d=0;d<4;d++){
   int n=cells[i].next[d];
   if(n>=0&&!visible_cells[n]&&cells[n].region==g->region&&game_edge_open(g,i,d)){
    visible_cells[n]=1;queue[tail++]=n;
   }
  }
 }
}
static void render_world(const Game *g){
 cx=g->x;cz=g->z;ss=turn_sin[g->angle];cc=turn_sin[(g->angle+64)&255];ps=turn_sin[g->pitch&255];pc=turn_sin[(g->pitch+64)&255];polycount=0;
 connected_cells(g);
 for(int i=0;i<CELL_COUNT;i++){
   const Cell *c=&cells[i];if(!visible_cells[i])continue;
   int x=c->x*CELL_SIZE,z=c->z*CELL_SIZE;if(abs(x-cx)>FAR+CELL_HALF||abs(z-cz)>FAR+CELL_HALF)continue;
   int forward=((x-cx)*ss-(z-cz)*cc)>>12,lateral=((x-cx)*cc+(z-cz)*ss)>>12;
   if(forward < -1300||abs(lateral)>forward+2300)continue;
   cell_geometry(g,i,x,z);
   // Physical models are shared with gaze selection. Draw nearby rooms
   // as well as the current one, so objects are visible through open doors.
   if(c->room&&abs(x-cx)<3000&&abs(z-cz)<3000){
    ObjectPose p;for(int t=0;t<4;t++)if(game_target_pose(i,t,&p))draw_object(i,t,&p);
   }
 }
 for(int i=0;i<g->ghosts_count;i++){const Ghost *e=&g->ghosts[i];
  if(g->hidden&&e->cell!=g->cell)continue;
  int ax=e->x-cx,az=e->z-cz;if(abs(ax)>FAR+200||abs(az)>FAR+200)continue;
  if(((ax*ss-az*cc)>>12)<-300)continue;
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
 texpage=getTPage(0,0,320,0);
 memset(texbuf,0,sizeof(texbuf));
 for(int i=0;i<16;i++){
  const uint8_t *b=material_texels[i];int xx=(i&3)*16,yy=(i>>2)*64;for(int y=0;y<64;y++)for(int x=0;x<16;x++)texbuf[(yy+y)*64+xx+x]=b[y*32+x*2]|(b[y*32+x*2+1]<<8);
  RECT cr={320,(short)(256+i),16,1};LoadImage(&cr,(uint32_t*)material_palettes[i]);DrawSync(0);texclut[i]=getClut(320,256+i);
 }
 boot_trace(0x000080ff);
 RECT tr={320,0,64,256};LoadImage(&tr,(uint32_t*)texbuf);DrawSync(0);
 boot_trace(0x00ffff00);
 int pages=(font_count+255)/256;
 if(pages>10)pages=10;
 for(int page=0;page<pages;page++){
  memset(fontbuf,0,sizeof(fontbuf));
  for(int i=0;i<256&&page*256+i<font_count;i++){int xx=(i&15)*4,yy=(i>>4)*16;
   for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(font_bitmap[page*256+i][y*2+x/8]&(0x80>>(x&7)))fontbuf[(yy+y)*64+xx+x/4]|=1<<((x&3)*4);
  }
  int fx=384+64*page;RECT f={(short)fx,0,64,256};
  fontpages[page]=getTPage(0,0,fx,0);LoadImage(&f,(uint32_t*)fontbuf);DrawSync(0);
 }
 boot_trace(0x00ff0000);
 static uint16_t fc[16]={0,0x7fff};RECT fc_r={896,256,16,1};LoadImage(&fc_r,(uint32_t*)fc);DrawSync(0);fontclut=getClut(896,256);
 active=0;SetDispMask(1);
}
void render_frame(const Game *g){
 frame=&frames[active];p=(uint8_t*)frame->pk;ClearOTagR(frame->ot,OT);
 if(g->mode==TITLE){text(82,52,315,"黄泉津宿り",128,120,102,0);text(108,78,310,"PlayStation",110,98,85,0);
  const char *l[]={"初めから","続きから"};list(l,2,g->cursor);if(!g->saved)text(165,183,313,"記録なし",75,75,75,0);rect(0,0,320,240,15,8,8,10);}
 else if(g->mode==MAPVIEW)mapview(g);
 else if(g->mode==CAUGHT){image(80,8,160,146,GHOST,128,1);panel(g->alert?"悪霊に捕まった。":"悪霊に捕まった。\n×：記録からやり直す",-1);}
 else if(g->mode==CLEAR){text(24,70,315,"送り火が灯る。\n目を閉じて、ひと息。\n開くと、朝の光。\n終わり",128,123,105,0);rect(0,0,320,240,60,39,25,10);}
 else{
   render_world(g);
   if(g->hidden){rect(0,0,140,158,15,10,8,4);rect(180,0,140,158,15,10,8,4);}
   text(8,4,120,"体力",128,128,128,0);rect(44,6,g->stamina*76/1000,8,180,164,127,0);rect(44,6,76,8,25,19,18,2);
   compass(g);
   crystal(g);
   if(g->alert)text(100,104,314,"悪霊に見つかった！",128,65,65,0);
   if(g->noise)text(8,138,280,"物音を立てた！",128,94,55,0);
   switch(g->mode){
    case INTRO:panel(intro[g->intro],g->intro?HOST:-1);break;
    case DIALOG:panel(g->dialog?g->dialog:"",g->portrait);break;
    case COMMAND:{const char *l[]={"調べる","道具"};list(l,2,g->cursor);break;}
    case INSPECT:{const char *l[4];int n=game_target_count(g);for(int i=0;i<n;i++)l[i]=game_target_label(g,i);list(l,n,g->cursor);break;}
    case INVENTORY:{int it[22];const char*l[22];int n=game_items(g,it);for(int i=0;i<n;i++)l[i]=tool_labels[it[i]];list(l,n,g->cursor);break;}
    case USE_TARGET:{const char*l[5];int n=game_target_count(g);for(int i=0;i<n;i++)l[i]=game_target_label(g,i);l[n]="扉";list(l,n+1,g->cursor);break;}
    case CHOICE:{const char*l[4];int n=game_choice_count(g);for(int i=0;i<n;i++)l[i]=game_choice_label(g,i);list(l,n,g->cursor);break;}
    case HIDDEN:panel("押入れに隠れている。\n×で出る。",-1);break;
    case PAUSED:panel("ポーズ\nSTART：戻る",-1);break;
    default:{int f=game_focus(g);
   rect(157,81,7,1,f>=0?235:130,f>=0?215:130,f>=0?140:130,0);
   rect(160,78,1,7,f>=0?235:130,f>=0?215:130,f>=0?140:130,0);
   text(12,166,312,cells[g->cell].name,128,128,128,0);
   if(f>=0){text(12,186,312,"×：",128,128,128,0);text(42,186,312,game_focus_label(g,f),128,128,128,0);}else text(12,186,312,"×：調べる　○：ダッシュ",105,105,98,0);text(12,210,312,"□：道具　SELECT：地図",110,110,105,0);rect(6,160,308,75,22,19,18,2);rect(4,158,312,79,154,134,102,3);break;}
   }
 }
 DrawSync(0);VSync(2);PutDispEnv(&frames[active^1].disp);DrawOTagEnv(&frame->ot[OT-1],&frame->draw);active^=1;
}
