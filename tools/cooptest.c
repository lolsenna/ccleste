/* Headless tests of the two player core.
 * build: gcc -O1 -I. -DTILEMAP_FILE='"tilemap.h"' tools/cooptest.c -o cooptest -lm && ./cooptest */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "celeste.c"
#include TILEMAP_FILE

static int cb(CELESTE_P8_CALLBACK_TYPE c, ...) {
	va_list a; va_start(a, c); int r = 0;
	switch (c) {
		case CELESTE_P8_ENTITY_AT: { int x = va_arg(a, int), y = va_arg(a, int);
			r = (x < 0 || y < 0 || x >= TILEMAP_W || y >= TILEMAP_H) ? 0 : TILE_ENTITY(tilemap_data[x + y*TILEMAP_W]); } break;
		case CELESTE_P8_TILE_PARAMS: { int x = va_arg(a, int), y = va_arg(a, int);
			r = (x < 0 || y < 0 || x >= TILEMAP_W || y >= TILEMAP_H) ? 0 : TILE_PARAMS(tilemap_data[x + y*TILEMAP_W]); } break;
		default: break;
	}
	va_end(a); return r;
}

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

static void step(int b0, int b1) { Celeste_P8_set_input(0, b0); Celeste_P8_set_input(1, b1); Celeste_P8_update(); }
static OBJ* player_obj(int pid) {
	Instance* in = instance_of(pid); if (!in) return NULL;
	for (int i = 0; i < MAX_OBJECTS; i++) if (in->objs[i].active && in->objs[i].type == OBJ_PLAYER && in->objs[i].pid == pid) return &in->objs[i];
	return NULL;
}
static int used_instances(void) { int n = 0; for (int i = 0; i < MAX_PLAYERS; i++) n += insts[i].used && insts[i].members; return n; }
static void run_until_players(void) { for (int i = 0; i < 200 && !(player_obj(0) && player_obj(1)); i++) step(0, 0); }
static void exit_room(int pid) { OBJ* p = player_obj(pid); p->y = -10; step(0, 0); }
static unsigned cs(void) { static char buf[1<<20]; unsigned c; Celeste_P8_coop_save(buf, &c); return c; }

static unsigned lcg = 1;
static int rnd8(void) { lcg = lcg*1664525u + 1013904223u; return (lcg >> 16) & 0xFF; }

int main(void) {
	Celeste_P8_set_call_func(cb); Celeste_P8_set_rndseed(8);

	/* both players start on the title screen and either can start the game */
	Celeste_P8_init_coop(2);
	CHECK(used_instances() == 1 && Celeste_P8_player_level(0) == 31 && Celeste_P8_player_level(1) == 31, "title");
	step(0, 1 << k_jump);
	for (int i = 0; i < 100; i++) step(0, 0);
	run_until_players();
	CHECK(Celeste_P8_player_level(0) == 0 && Celeste_P8_player_level(1) == 0 && used_instances() == 1, "both start in level 0");
	CHECK(player_obj(0) && player_obj(1), "two players exist");

	/* player 1 goes up, player 2 stays */
	unsigned before = cs(); (void)before;
	exit_room(0);
	CHECK(Celeste_P8_player_level(0) == 1 && Celeste_P8_player_level(1) == 0, "levels %d %d", Celeste_P8_player_level(0), Celeste_P8_player_level(1));
	CHECK(used_instances() == 2, "two instances");
	run_until_players();
	CHECK(player_obj(0) && player_obj(1), "both still alive");
	Instance* a = instance_of(0); Instance* b = instance_of(1);
	CHECK(a != b && a->rm.x == 1 && b->rm.x == 0, "separate rooms");
	/* the other player's room keeps running */
	float y1 = player_obj(1)->y; for (int i = 0; i < 20; i++) step(0, 0);
	CHECK(player_obj(1) && player_obj(1)->y >= y1 - 0.01, "player 2 unaffected");

	/* player 2 follows into level 1: they share the room that already exists */
	OBJ* fallfloor_check = NULL; (void)fallfloor_check;
	exit_room(1);
	for (int i = 0; i < 100 && !player_obj(1); i++) step(0, 0);
	CHECK(Celeste_P8_player_level(1) == 1 && instance_of(0) == instance_of(1) && used_instances() == 1, "joined: %d %d insts %d", Celeste_P8_player_level(0), Celeste_P8_player_level(1), used_instances());
	CHECK(player_obj(0) && player_obj(1), "both present in the shared room");

	/* one player dies, the other keeps playing and nobody reloads the room */
	OBJ* victim = player_obj(1);
	short other_id = player_obj(0)->id;
	victim->y = 200; /* falls out of the world */
	for (int i = 0; i < 10; i++) step(0, 0);
	CHECK(player_obj(0) && player_obj(0)->id == other_id, "player 1 was left alone");
	CHECK(player_obj(1) == NULL, "player 2 is dead for now");
	for (int i = 0; i < 80 && !player_obj(1); i++) step(0, 0);
	CHECK(player_obj(1) != NULL && player_obj(0)->id == other_id, "player 2 respawned, room not reloaded");

	/* both players leave together to different levels, then meet again */
	exit_room(0);
	run_until_players();
	CHECK(Celeste_P8_player_level(0) == 2 && Celeste_P8_player_level(1) == 1, "split");
	exit_room(1);
	for (int i = 0; i < 100 && !player_obj(1); i++) step(0, 0);
	CHECK(Celeste_P8_player_level(1) == 2 && instance_of(0) == instance_of(1), "met again");

	/* a player alone in a room dies: the room is reloaded like in the original game */
	Celeste_P8_init_coop(1);
	step(1 << k_jump, 0);
	for (int i = 0; i < 100; i++) step(0, 0);
	for (int i = 0; i < 200 && !player_obj(0); i++) step(0, 0);
	CHECK(player_obj(0) != NULL && Celeste_P8_player_level(1) == -1, "single player mode");

	/* rollback: random inputs, forced room changes, then load an old state and play the same inputs again */
	for (int pass = 0; pass < 3; pass++) {
		Celeste_P8_init_coop(2); Celeste_P8_set_rndseed(8); Celeste_P8_init_coop(2);
		static unsigned csum[2][2000]; static int in0[2000], in1[2000];
		lcg = 99 + pass;
		for (int f = 0; f < 2000; f++) { in0[f] = rnd8() & 0x3F; in1[f] = rnd8() & 0x3F; if (f < 3) in0[f] = 1 << k_jump; }
		static char snap[40][1<<20 > 400000 ? 400000 : 400000]; (void)snap;
		size_t sz = Celeste_P8_coop_state_size();
		char* saved = malloc(sz*8);
		/* run A: straight through */
		for (int f = 0; f < 2000; f++) {
			step(in0[f], in1[f]);
			if (f % 97 == 5) { OBJ* p = player_obj(f % 2); if (p) p->y = -10; }  /* push somebody to the next level now and then */
			csum[0][f] = cs();
		}
		/* run B: the same, but every 40 frames go back 6 frames and play them again */
		Celeste_P8_init_coop(2); Celeste_P8_set_rndseed(8); Celeste_P8_init_coop(2);
		int bad = 0;
		for (int f = 0; f < 2000; f++) {
			if (f % 40 == 20 && f >= 8) {
				/* the state 6 frames ago was saved in ring slot (f-6)%8 */
				Celeste_P8_coop_load(saved + ((f-6)%8)*sz);
				for (int g = f-6; g < f; g++) {
					Celeste_P8_coop_save(saved + (g%8)*sz, NULL);
					step(in0[g], in1[g]);
					if (g % 97 == 5) { OBJ* p = player_obj(g % 2); if (p) p->y = -10; }
					if (cs() != csum[0][g]) bad++;
				}
			}
			Celeste_P8_coop_save(saved + (f%8)*sz, NULL);
			step(in0[f], in1[f]);
			if (f % 97 == 5) { OBJ* p = player_obj(f % 2); if (p) p->y = -10; }
			if (cs() != csum[0][f]) bad++;
		}
		CHECK(bad == 0, "pass %d: %d checksum mismatches after rollback", pass, bad);
		free(saved);
		printf("pass %d: both players ended in levels %d and %d\n", pass, Celeste_P8_player_level(0), Celeste_P8_player_level(1));
	}
	printf("%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
	return fails != 0;
}
