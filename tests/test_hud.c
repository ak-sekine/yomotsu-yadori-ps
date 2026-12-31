#include "../src/game.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static void ghost(Game *g,int i,int x,int z){g->ghosts[i].x=g->x+x;g->ghosts[i].z=g->z+z;}
int main(void){
 Game g;game_init(&g);g.x=0;g.z=0;g.ghosts_count=2;g.frame=0;
 CrystalMark m[2];int x,y;
 game_compass_point(0,0,17,&x,&y);assert(x==0&&y==-17);
 game_compass_point(64,0,17,&x,&y);assert(x==-17&&y==0);
 game_compass_point(128,0,17,&x,&y);assert(x==0&&y==17);
 game_compass_point(192,0,17,&x,&y);assert(x==17&&y==0);
 game_compass_point(32,0,17,&x,&y);assert(x==-12&&y==-12);
 game_compass_point(32,1,17,&x,&y);assert(x==12&&y==-12);
 // Opposite directions shown simultaneously, not a nearest-only indicator.
 ghost(&g,0,0,-CELL_SIZE);ghost(&g,1,5*CELL_SIZE,0);
 assert(game_crystal_marks(&g,m)==2);
 assert(m[0].x==0&&m[0].y==-15&&m[1].x==15&&m[1].y==0);
 assert(m[0].radius>m[1].radius&&m[0].period<m[1].period&&m[0].on&&m[1].on);
 // Non-cardinal angles and continuous camera rotation.
 ghost(&g,1,2*CELL_SIZE,-CELL_SIZE);
 assert(game_crystal_marks(&g,m)==2&&m[1].x>m[1].y*-1&&m[1].x>0&&m[1].y<0);
 g.angle=32;assert(game_crystal_marks(&g,m)==2);
 assert(m[0].x==-11&&m[0].y==-11&&m[1].x>0&&m[1].y<0);
 g.angle=64;assert(game_crystal_marks(&g,m)==2&&m[0].x==-15&&m[0].y==0);
 // Same direction means equivalent locations but independent timed marks.
 g.angle=0;ghost(&g,1,0,-5*CELL_SIZE);g.frame=8;
 assert(game_crystal_marks(&g,m)==2&&m[0].x==m[1].x&&m[0].y==m[1].y&&!m[0].on&&m[1].on);
 g.frame=32;assert(game_crystal_marks(&g,m)==2&&m[0].on&&!m[1].on);
 // No detection at exactly ten cells.
 ghost(&g,1,10*CELL_SIZE,0);assert(game_crystal_marks(&g,m)==1);
 ghost(&g,1,10*CELL_SIZE-1,0);assert(game_crystal_marks(&g,m)==2&&m[1].radius==2);
 // Dot geometry remains inside the crystal disc for every view and direction.
 for(int a=0;a<256;a++){
  g.angle=a;
  for(int dx=-3;dx<=3;dx++)for(int dz=-3;dz<=3;dz++){
   ghost(&g,0,dx,dz);assert(game_crystal_marks(&g,m)==2);
   assert(m[0].x*m[0].x+m[0].y*m[0].y<=16*16&&m[0].radius<=8);
  }
 }
 g.ghosts_count=0;assert(game_crystal_marks(&g,m)==0);
 puts("Compass 256 headings; continuous crystal bearings, two independent pulses, radius and 10-cell limit passed.");
}
