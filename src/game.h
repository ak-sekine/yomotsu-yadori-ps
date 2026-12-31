#pragma once
#include "data.h"
enum {UP=1,DOWN=2,LEFT=4,RIGHT=8,OK=16,BACK=32,TOOLS=64,MAP=128,RUN=256,PAUSE=512,STRAFE_L=1024,STRAFE_R=2048,LOOK_UP=4096,LOOK_DOWN=8192};
enum {NORTH,EAST,SOUTH,WEST};
enum {TITLE,INTRO,EXPLORE,COMMAND,INSPECT,INVENTORY,USE_TARGET,DIALOG,CHOICE,MAPVIEW,HIDDEN,CAUGHT,CLEAR,PAUSED};
enum {PATROL=1,ALERT,CHASE,SEARCH,HEAR};
typedef struct { uint32_t inventory, flags, pickups; uint8_t returned, unlock[8]; } Progress;
typedef struct {int cell,target,next,x,z,angle,mode,timer,seen;} Ghost;
typedef struct {Progress progress, checkpoint; int saved; uint8_t door_open[CELL_COUNT]; int x,z,cell,angle,stamina,rest,mode,cursor,scroll,tool,choice,choice_step,dialog_return,intro,hidden,frame,alert,noise,region,map_cell,request_save,portrait; const char *dialog; Ghost ghosts[2]; int ghosts_count; uint32_t rng;int pitch,door_event;int move_x,move_y,look_x,look_y;} Game;
enum {OBJ_CLOSET,OBJ_SHOJI,OBJ_SCROLL,OBJ_DESK,OBJ_SHELF,OBJ_CUP,OBJ_BASKET,OBJ_TRAY,OBJ_BUCKET,OBJ_JAR,OBJ_LANTERN,OBJ_PERSON,OBJ_BOX,OBJ_ALTAR,OBJ_BELLS,OBJ_NOTICE,OBJ_WIND};
typedef struct {int x,z,y,height,wx,wz,kind,dir;} ObjectPose;
int game_hall_arm(int cell,int dir);
int game_inside_space(int cell,int x,int z,int radius);
int game_target_pose(int cell,int target,ObjectPose *p);
int game_focus(const Game *g); /* -1:none, 0..3:target, 4..7:door */
const char *game_focus_label(const Game *g,int focus);
void game_init(Game *g);
void game_tick(Game *g,unsigned held,unsigned edge);
void game_inspect(Game *g,int target);
void game_use(Game *g,int tool,int target);
void game_choose(Game *g,int option);
int game_edge_open(const Game *g,int c,int dir);
int game_locked(const Game *g,int cell);
int game_cell_at(int x,int z,int region);
int game_nearest_door(const Game *g,int *dir);
int game_items(const Game *g,int *items);
typedef struct {int x,y,radius,period,on;} CrystalMark;
/* HUD offsets in pixels, relative to the centre of the compass/crystal. */
void game_compass_point(int angle,int cardinal,int radius,int *x,int *y);
int game_crystal_marks(const Game *g,CrystalMark marks[2]);
int game_heart_distance(const Game *g);
int game_target_count(const Game *g);
const char *game_target_label(const Game *g,int idx);
const char *game_choice_label(const Game *g,int idx);
int game_choice_count(const Game *g);
void game_checkpoint(Game *g);
int game_visible(const Game *g,int x,int z,int tx,int tz);
