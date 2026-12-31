#ifndef CELESTE_H_
#define CELESTE_H_

#ifdef __cplusplus
#define _Bool bool
extern "C" {
#endif

typedef enum {
	CELESTE_P8_MUSIC, CELESTE_P8_SPR, CELESTE_P8_BTN, CELESTE_P8_SFX,
	CELESTE_P8_PAL, CELESTE_P8_PAL_RESET, CELESTE_P8_CIRCFILL, CELESTE_P8_PRINT,
	CELESTE_P8_RECTFILL, CELESTE_P8_LINE, CELESTE_P8_ENTITY_AT, CELESTE_P8_CAMERA,
	CELESTE_P8_MAP, CELESTE_P8_TILE_PARAMS
} CELESTE_P8_CALLBACK_TYPE;

typedef _Bool Celeste_P8_bool_t;
typedef int (*Celeste_P8_cb_func_t) (CELESTE_P8_CALLBACK_TYPE calltype, ...);

extern void Celeste_P8_set_call_func(Celeste_P8_cb_func_t func);
extern void Celeste_P8_set_rndseed(unsigned seed);
extern void Celeste_P8_init(void);               //one player, like the original game
extern void Celeste_P8_update(void);
extern void Celeste_P8_draw(void);

//two player co-op: every player has their own room. players that are in the same level share it
#define CELESTE_P8_MAX_PLAYERS 2
extern void Celeste_P8_init_coop(int num_players);
extern void Celeste_P8_set_input(int player, int buttons); //bit n is button n: left, right, up, down, jump, dash
extern void Celeste_P8_set_view(int player);     //Celeste_P8_draw() draws the room this player is in
extern int  Celeste_P8_context_players(void);    //inside a callback: bit mask of the players in the room that is being simulated
extern int  Celeste_P8_player_level(int player); //level 0-31 the player is in, or -1

//rollback: all of the gameplay state (not the background clouds and particles) and a checksum of it
size_t Celeste_P8_coop_state_size(void);
void Celeste_P8_coop_save(void* st, unsigned* checksum);
void Celeste_P8_coop_load(const void* st);

extern void Celeste_P8__DEBUG(void); //debug functionality

//state functionality
size_t Celeste_P8_get_state_size(void);
void Celeste_P8_save_state(void* st);
void Celeste_P8_load_state(const void* st);

#ifdef __cplusplus
} //extern "C"
#endif

#endif
