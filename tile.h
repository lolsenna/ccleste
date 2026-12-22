#ifndef CCLESTE_TILE_H
#define CCLESTE_TILE_H

#include <stdint.h>

/* Each map cell is a uint64_t. Fields are listed from the most significant byte,
 * so they read left to right in a hex literal:
 *
 *   0x AA XX YY EE LL RRRRRR
 *      |  |  |  |  |  '----- reserved (3 bytes), keep 0
 *      |  |  |  |  '-------- draw layer (enum tile_layer)
 *      |  |  |  '----------- entity     (enum tile_entity)
 *      |  |  '-------------- y in the atlas, in tiles
 *      |  '----------------- x in the atlas, in tiles
 *      '-------------------- atlas id
 *
 * The atlas fields and layer only affect how the cell looks. The entity alone
 * decides how it behaves. */

#define TILE_MAKE(atlas, x, y, entity, layer)           \
	(((uint64_t)(uint8_t)(atlas)  << 56) |              \
	 ((uint64_t)(uint8_t)(x)      << 48) |              \
	 ((uint64_t)(uint8_t)(y)      << 40) |              \
	 ((uint64_t)(uint8_t)(entity) << 32) |              \
	 ((uint64_t)(uint8_t)(layer)  << 24))

#define TILE_ATLAS(t)  ((int)(((t) >> 56) & 0xFF))
#define TILE_X(t)      ((int)(((t) >> 48) & 0xFF))
#define TILE_Y(t)      ((int)(((t) >> 40) & 0xFF))
#define TILE_ENTITY(t) ((int)(((t) >> 32) & 0xFF))
#define TILE_LAYER(t)  ((int)(((t) >> 24) & 0xFF))

/* these values are stored in the map: only ever add new ones at the end */
enum tile_entity {
	ENT_EMPTY = 0,       /* no behaviour (air or decoration) */
	ENT_SOLID,
	ENT_ICE,             /* solid and slippery */
	ENT_ONE_WAY,         /* can be landed on, passable from below and the sides */
	ENT_SPIKE_UP,        /* direction the spikes point */
	ENT_SPIKE_DOWN,
	ENT_SPIKE_LEFT,
	ENT_SPIKE_RIGHT,
	/* everything below spawns an object when the room loads */
	ENT_PLAYER_SPAWN,
	ENT_CRUMBLE,
	ENT_FAKE_WALL,       /* 2x2, placed at its top left cell */
	ENT_SPRING,
	ENT_BALLOON,
	ENT_STRAWBERRY,
	ENT_FLY_STRAWBERRY,
	ENT_KEY,
	ENT_CHEST,
	ENT_PLATFORM_LEFT,   /* moving platform */
	ENT_PLATFORM_RIGHT,
	ENT_MESSAGE,
	ENT_BIG_CHEST,       /* 2 wide, placed at its left cell */
	ENT_FLAG,
	ENT_ZIP_MOVER,       /* adjacent cells form one rectangular block */
	ENT_COUNT
};

/* Zip movers only: how far the block travels, in tiles (signed), stored in the
 * first two reserved bytes of its top left cell. */
#define TILE_TARGET(dx, dy) (((uint64_t)(uint8_t)(dx) << 16) | ((uint64_t)(uint8_t)(dy) << 8))
#define TILE_PARAMS(t)      ((int)(((t) >> 8) & 0xFFFF))

/* pass to map() to draw only zip mover cells; static passes skip them */
#define LAYER_MOVER 255

enum tile_layer {
	LAYER_NONE = 0,      /* not drawn (air, object spawners) */
	LAYER_BACKGROUND,    /* behind platforms and the big chest */
	LAYER_TERRAIN,       /* in front of them, behind other objects */
	LAYER_FOREGROUND     /* in front of objects */
};

#endif
