#include "../src/game.h"
#include "../src/actions.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
static Game g;
static int opp(int d){return(d+2)%4;}
static void at(int c){g.cell=c;g.region=cells[c].region;g.x=cells[c].x*CELL_SIZE;g.z=cells[c].z*CELL_SIZE;g.mode=EXPLORE;g.ghosts_count=0;g.hidden=0;}
static int target(int c,int act){for(int i=0;i<4;i++)if(targets[cells[c].target+i].action==act)return i;assert(0&&"missing target");return -1;}
static void inspect(int c,int act){at(c);game_inspect(&g,target(c,act));}
static void apply(int c,int tool,int act){at(c);game_use(&g,tool,target(c,act));}
static void choose(int c,int act,int opt){inspect(c,act);assert(g.mode==CHOICE);game_choose(&g,opt);}
static int item(int t){return (g.progress.inventory>>t)&1;}
static void new_game(void){game_init(&g);game_tick(&g,OK,OK);for(int i=0;i<6;i++)game_tick(&g,OK,OK);assert(g.mode==EXPLORE);assert(item(20)&&item(21));}
static void gate(int from,int d){at(from);g.angle=d*64;g.x+=(d==1?100:d==3?-100:0);g.z+=(d==2?100:d==0?-100:0);game_tick(&g,OK,OK);}
int main(void){
 int seen[5]={0},rooms[5]={0};for(int i=0;i<CELL_COUNT;i++){
  const Cell *c=&cells[i];seen[c->region]++;rooms[c->region]+=c->room;
  // Corner samples exercise signed floor division and hash collisions.
  for(int dz=-CELL_HALF;dz<CELL_HALF;dz+=CELL_SIZE-1)
   for(int dx=-CELL_HALF;dx<CELL_HALF;dx+=CELL_SIZE-1)
    assert(game_cell_at(c->x*CELL_SIZE+dx,c->z*CELL_SIZE+dz,c->region)==i);
  for(int d=0;d<4;d++){int n=c->next[d];if(n>=0){assert(cells[n].next[opp(d)]==i);assert(cells[n].region==c->region);assert(cells[n].wall[opp(d)]==c->wall[d]);}}
 }
 printf("cells %d/%d/%d/%d/%d; rooms %d/%d/%d/%d/%d\n",seen[0],seen[1],seen[2],seen[3],seen[4],rooms[0],rooms[1],rooms[2],rooms[3],rooms[4]);
 new_game();
 // Actual directional inputs move the camera by sub-cell increments.
 int x=g.x,z=g.z;game_tick(&g,UP,UP);assert(g.cell==80);assert(g.x!=x||g.z!=z);
 for(int i=0;i<20;i++)game_tick(&g,UP,0);assert(g.cell==80&&g.stamina==1000);
 at(80);g.angle=0;int wz=g.z;game_tick(&g,UP,UP);int walk=wz-g.z;
 at(80);g.angle=0;wz=g.z;game_tick(&g,UP|RUN,UP|RUN);assert(wz-g.z>walk&&g.stamina==995);
 at(80);g.angle=0;g.stamina=0;wz=g.z;game_tick(&g,UP|RUN,UP|RUN);assert(wz-g.z==walk&&g.stamina==0);
 g.stamina=1000;
 // A room entrance can be opened and closed from the same aimed position.
 at(80);g.angle=0;g.pitch=0;int d0=game_focus(&g);assert(d0==4);
 int adjoining=cells[80].next[0];assert(adjoining>=0&&!game_edge_open(&g,80,0));
 game_tick(&g,OK,OK);assert(game_edge_open(&g,80,0)&&game_edge_open(&g,adjoining,2));
 game_tick(&g,OK,OK);assert(!game_edge_open(&g,80,0)&&!game_edge_open(&g,adjoining,2));
 // Initial desk is a real gaze target, and a narrower corridor is collidable.
 g.angle=128;g.pitch=-8;assert(game_focus(&g)==0);
 assert(game_inside_space(80,cells[80].x*CELL_SIZE+600,cells[80].z*CELL_SIZE,105));
 assert(!game_inside_space(85,cells[85].x*CELL_SIZE+600,cells[85].z*CELL_SIZE+600,105));

 // Gates gated by items taken back to the safe hub.
 gate(84,1);assert(g.region==0);
 gate(82,0);assert(g.region==1);assert(g.ghosts_count==1);
 // Guest wing: cancel is quiet, every puzzle follows the GB path.
 inspect(3,ACT_TakeDrawerKey);assert(item(14));apply(1,14,ACT_InspectRoundTagDrawer);inspect(1,ACT_InspectRoundTagDrawer);assert(item(8));
 apply(5,8,ACT_InspectKeyBox);inspect(5,ACT_InspectKeyBox);assert(g.mode==CHOICE);game_choose(&g,0);game_choose(&g,2);game_choose(&g,1);inspect(5,ACT_InspectKeyBox);assert(item(3));
 inspect(4,ACT_InspectMatchShelf);assert(g.mode==CHOICE);unsigned f=g.progress.flags;game_choose(&g,1);assert(g.progress.flags==f);
 choose(4,ACT_InspectMatchShelf,0);choose(4,ACT_InspectMatchShelf,0);apply(4,3,ACT_GiveMatch);inspect(4,ACT_GiveMatch);assert(item(0));
 gate(318,2);assert(g.region==0&&g.progress.returned==1);gate(84,1);assert(g.region==2);
 choose(9,ACT_TakeBottle,0);inspect(9,ACT_TakeBottle);assert(item(4));apply(10,4,ACT_InspectRinse);game_choose(&g,0);
 inspect(7,ACT_TakeCloth);assert(item(6));choose(8,ACT_GiveOil,0);apply(8,6,ACT_GiveOil);choose(8,ACT_GiveOil,0);apply(8,4,ACT_GiveOil);assert(item(1));
 // Optional trade, keys unlock the two refuges without changing story items.
 inspect(10,ACT_ExchangePickup1);apply(216,11,ACT_ExchangeGuest1);assert(item(17));
 gate(319,3);assert(g.region==0&&g.progress.returned==3);gate(85,3);assert(g.region==3&&g.ghosts_count==2);
 inspect(24,ACT_TakeWeight);apply(13,7,ACT_OpenBolt);game_choose(&g,0);choose(13,ACT_OpenBolt,0);inspect(13,ACT_OpenBolt);assert(item(9));inspect(14,ACT_PrepareWick);apply(15,9,ACT_InspectLanternCabinet);choose(15,ACT_GiveLantern,0);apply(15,5,ACT_GiveLantern);assert(item(2));
 gate(320,1);assert(g.region==0&&g.progress.returned==7);game_checkpoint(&g);assert(g.saved);
 gate(86,2);assert(g.region==4&&g.ghosts_count==2);
 inspect(101,ACT_TakeShutterKey);apply(99,15,ACT_Puzzle7);choose(99,ACT_Puzzle7,0);choose(100,ACT_Puzzle8,0);inspect(97,ACT_InspectBells);game_choose(&g,1);game_choose(&g,0);game_choose(&g,1);
 inspect(97,ACT_OpenFinalLatch);assert(!game_locked(&g,98));
 apply(98,2,ACT_InspectRite);apply(98,1,ACT_InspectRite);apply(98,0,ACT_InspectRite);assert(g.mode==CLEAR);
 // Checkpoint retains progression, capture rolls back to start room.
 g.mode=CAUGHT;g.alert=0;game_tick(&g,0,OK);assert(g.mode==EXPLORE&&g.cell==80&&g.progress.returned==7);
 // Closet is a real safe mode; exit is manual.
 at(14);game_inspect(&g,target(14,ACT_HideInCloset));assert(g.hidden&&g.mode==HIDDEN);game_tick(&g,0,OK);assert(!g.hidden&&g.mode==EXPLORE);
 printf("All four chapters, gate locks, optional trade, cancellation, checkpoint, continuous movement and closet passed.\n");
 printf("Game state offsets: x=%zu z=%zu cell=%zu angle=%zu mode=%zu frame=%zu\n",offsetof(Game,x),offsetof(Game,z),offsetof(Game,cell),offsetof(Game,angle),offsetof(Game,mode),offsetof(Game,frame));
}
