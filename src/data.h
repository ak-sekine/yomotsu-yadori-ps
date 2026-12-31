#pragma once
#include <stdint.h>
#define CELL_COUNT 322
#define ROOM_COUNT 87
#define CELL_SIZE 1536
#define CELL_HALF (CELL_SIZE/2)
#define HALL_HALF 460
#define DOOR_HALF 330
#define EYE_HEIGHT 415
#define NONE (-1)
typedef struct { int16_t x,z; int16_t next[4],portal[4]; uint8_t wall[4],need[4],region,room,closet,lock,guest; int16_t target; const char *name; } Cell;
typedef struct {const char *label; uint8_t action; const char *art; const char *text;} Target;
extern const Cell cells[CELL_COUNT];
extern const Target targets[ROOM_COUNT*4];
extern const char *tool_labels[22];
extern const char *intro[6];
extern const char *host_text[4];
extern const int16_t spawn[5];
extern const uint8_t font_bitmap[][32];
extern const uint16_t font_chars[];
extern const int font_count;
extern const uint8_t *material_texels[];
extern const uint16_t material_palettes[][16];
extern const int16_t turn_sin[256];
