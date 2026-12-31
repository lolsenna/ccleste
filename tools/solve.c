/* Brute force room checker: searches for a way out of each room using the real game code.
 *
 * build: gcc -O2 -I. -DTILEMAP_FILE='"tilemap.h"' tools/solve.c -o solve -lm
 * usage: ./solve [-d2] [-b] [-v] [-t] [-D draw every frame, needed for the big chest] [-m frames per input] [-f frames] [-c states per frame] [-k states per bucket] [room ...]     (rooms are level numbers 0-30)
 *   -d2  the player has two dashes (after the big chest)
 *   -b   also check that the strawberries in the room can be collected
 *   -v   print the winning inputs
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "celeste.c"
#include TILEMAP_FILE

static int btns;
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

/* ---- compact snapshots: objects without their particle arrays, no smoke ---- */
#define HEAD ((int)offsetof(OBJ, particles))
#define TAIL_OFF ((int)offsetof(OBJ, particle_count))
#define SEG (HEAD + (int)sizeof(OBJ) - TAIL_OFF)
typedef struct {
	int n, s_djump, s_restart, s_freeze; bool s_key, s_paused; VECI s_room;
	bool got[FRUIT_COUNT];
} Head;
#define SNAP_MAX (sizeof(Head) + 30*SEG)

static int snap_size(const unsigned char* s) { return sizeof(Head) + ((const Head*)s)->n * SEG; }

static int save(unsigned char* out) {
	Head* h = (Head*)out; unsigned char* p = out + sizeof(Head); h->n = 0;
	for (int i = 0; i < MAX_OBJECTS; i++) {
		OBJ* o = &objects[i];
		if (!o->active || o->type == OBJ_SMOKE || o->type == OBJ_LIFEUP || o->type == OBJ_ROOM_TITLE) continue;
		memcpy(p, o, HEAD); memcpy(p + HEAD, (char*)o + TAIL_OFF, sizeof(OBJ) - TAIL_OFF);
		p += SEG; h->n++;
	}
	h->s_djump = max_djump[0]; h->s_restart = cur_inst->restart_delay[0]; h->s_freeze = freeze;
	h->s_key = has_key[0]; h->s_paused = pause_player; h->s_room = room;
	memcpy(h->got, got_fruit, sizeof h->got);
	return sizeof(Head) + h->n * SEG;
}
static void restore(const unsigned char* in) {
	const Head* h = (const Head*)in; const unsigned char* p = in + sizeof(Head);
	for (int i = 0; i < MAX_OBJECTS; i++) objects[i].active = false;
	for (int i = 0; i < h->n; i++, p += SEG) {
		OBJ* o = &objects[i];
		memcpy(o, p, HEAD); memcpy((char*)o + TAIL_OFF, p + HEAD, sizeof(OBJ) - TAIL_OFF);
	}
	max_djump[0] = h->s_djump; cur_inst->restart_delay[0] = h->s_restart; freeze = h->s_freeze;
	has_key[0] = h->s_key; pause_player = h->s_paused; room = h->s_room;
	memcpy(got_fruit, h->got, sizeof h->got);
}

/* ---- beam search buckets: states that are close together count as the same ---- */
static unsigned long long fnv(unsigned long long h, const void* d, int n) {
	const unsigned char* p = d; while (n--) { h ^= *p++; h *= 1099511628211ULL; } return h;
}
static unsigned long long bucket_key(void) {
	unsigned long long x = 1469598103934665603ULL;
	int v;
	for (int i = 0; i < MAX_OBJECTS; i++) {
		OBJ* o = &objects[i];
		if (!o->active || o->type == OBJ_SMOKE || o->type == OBJ_LIFEUP || o->type == OBJ_ROOM_TITLE) continue;
		if (o->type == OBJ_PLAYER) {
			v = (int)o->x >> 1; x = fnv(x, &v, 4); v = (int)o->y >> 1; x = fnv(x, &v, 4);
			v = o->djump; x = fnv(x, &v, 4); v = o->grace > 0; x = fnv(x, &v, 4); v = o->dash_time > 0; x = fnv(x, &v, 4);
			v = o->spd.y < -0.3f ? 0 : o->spd.y > 0.3f ? 2 : 1; x = fnv(x, &v, 4);
			v = o->spd.x < -0.5f ? 0 : o->spd.x > 0.5f ? 2 : 1; x = fnv(x, &v, 4);
		} else {
			v = o->type; x = fnv(x, &v, 4); v = (int)o->x >> 2; x = fnv(x, &v, 4); v = (int)o->y >> 2; x = fnv(x, &v, 4);
			v = o->state; x = fnv(x, &v, 4); v = o->delay >> 2; x = fnv(x, &v, 4); v = o->hide_in > 0; x = fnv(x, &v, 4);
			v = o->timer > 0; x = fnv(x, &v, 4);
		}
	}
	v = has_key; x = fnv(x, &v, 4); x = fnv(x, got_fruit, sizeof got_fruit); v = freeze > 0; x = fnv(x, &v, 4);
	return x | 1;
}
typedef struct { unsigned long long key; unsigned stamp; int count; } Slot;
static Slot* slots; static unsigned long long slot_mask; static unsigned stamp;
static int bucket_take(unsigned long long k, int limit) {
	unsigned long long i = k & slot_mask;
	while (slots[i].stamp == stamp && slots[i].key != k) i = (i+1) & slot_mask;
	if (slots[i].stamp != stamp) { slots[i].stamp = stamp; slots[i].key = k; slots[i].count = 0; }
	return slots[i].count++ < limit;
}

typedef struct { int dx, dy, jump, dash; } Input;
static Input move_set[16]; static int ninputs;
static void init_inputs(void) {
	for (int dx = -1; dx <= 1; dx++) for (int j = 0; j < 2; j++) move_set[ninputs++] = (Input){dx, 0, j, 0};
	for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) move_set[ninputs++] = (Input){dx, dy, 0, 1};
}
static int to_btns(Input i) {
	return (i.dx < 0) << k_left | (i.dx > 0) << k_right | (i.dy < 0) << k_up | (i.dy > 0) << k_down | i.jump << k_jump | i.dash << k_dash;
}

static OBJ* find_player(void) {
	for (int i = 0; i < MAX_OBJECTS; i++) if (objects[i].active && objects[i].type == OBJ_PLAYER) return &objects[i];
	return NULL;
}


/* every input is held for `macro` frames, which models a human who can't hit single frames.
 * returns 0 dead, 1 still alive, 2 left the room, 3 got a strawberry */
static int macro = 1, with_draw = 0;
static int run_input(int rx, int ry, int goal, int level) {
	for (int i = 0; i < macro; i++) {
		Celeste_P8_update();
		if (with_draw) Celeste_P8_draw();
		if (room.x != rx || room.y != ry) return 2;
		if (cur_inst->restart_delay[0] > 0 || !find_player()) return 0;
		if (goal == 1 && got_fruit[level]) return 3;
	}
	return 1;
}
static unsigned rng_state = 12345;
static unsigned rnd32(void) { rng_state = rng_state*1664525u + 1013904223u; return rng_state >> 8; }

/* distance through open cells to the goal, used to rank states */
static int dist[16][16];
static int ent(int rx, int ry, int x, int y) { return TILE_ENTITY(tilemap_data[(rx*16+x) + (ry*16+y)*TILEMAP_W]); }
static void make_dist(int rx, int ry, int goal) {
	int qx[256], qy[256], n = 0, h = 0;
	for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) dist[y][x] = 9999;
	for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
		int e = ent(rx, ry, x, y);
		int hit = goal == 0 ? (y == 0 && e != ENT_SOLID && e != ENT_ICE)
		                    : (e == ENT_STRAWBERRY || e == ENT_FLY_STRAWBERRY || e == ENT_KEY || e == ENT_CHEST);
		if (hit) { dist[y][x] = 0; qx[n] = x; qy[n++] = y; }
	}
	while (h < n) {
		int x = qx[h], y = qy[h++];
		static const int d[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
		for (int k = 0; k < 4; k++) {
			int nx = x+d[k][0], ny = y+d[k][1];
			if (nx < 0 || ny < 0 || nx > 15 || ny > 15 || dist[ny][nx] <= dist[y][x]+1) continue;
			int e = ent(rx, ry, nx, ny);
			if (e == ENT_SOLID || e == ENT_ICE || e == ENT_SPIKE_UP || e == ENT_SPIKE_DOWN || e == ENT_SPIKE_LEFT || e == ENT_SPIKE_RIGHT) continue;
			dist[ny][nx] = dist[y][x]+1; qx[n] = nx; qy[n++] = ny;
		}
	}
}
static int score_player(OBJ* p) {
	int tx = (int)(p->x+4) >> 3, ty = (int)(p->y+4) >> 3;
	if (tx < 0) tx = 0; if (tx > 15) tx = 15; if (ty < 0) return -100; if (ty > 15) ty = 15;
	return dist[ty][tx]*8 + (((int)(p->y+4)) & 7);
}

typedef struct { unsigned long long key; int score; unsigned par; unsigned char in; } Cand;
static int cand_cmp(const void* a, const void* b) {
	const Cand *x = a, *y = b; return x->score != y->score ? x->score - y->score : (x->key < y->key ? -1 : x->key > y->key);
}

/* goal 0: leave through the top. goal 1: collect a strawberry. returns frames or -1 */
static int search(int rx, int ry, int djump, int goal, int verbose, int maxframes, long cap, int per_bucket) {
	for (int i = 0; i < MAX_OBJECTS; i++) objects[i].active = false;
	max_djump[0] = djump; has_key[0] = false; cur_inst->restart_delay[0] = 0; pause_player = false; freeze = 0;
	memset(got_fruit, 0, sizeof got_fruit);
	load_room(rx, ry);
	int spawn = 0;
	for (; spawn < 200 && !find_player(); spawn++) { btns = 0; Celeste_P8_set_input(0, 0); Celeste_P8_update(); }
	if (!find_player()) { puts("no player spawn"); return -1; }
	make_dist(rx, ry, goal);

	int level = rx % 8 + ry*8;
	size_t arena = (size_t)cap * (sizeof(Head) + 12*SEG) + SNAP_MAX;
	unsigned char *cur = malloc(arena), *nxt = malloc(arena), *tmp = malloc(SNAP_MAX);
	long *poff = malloc(sizeof(long)*(cap+2)), *noff = malloc(sizeof(long)*(cap+2));
	long ccap = cap*ninputs + 16; Cand* cands = malloc(sizeof(Cand)*ccap); Cand* sel = malloc(sizeof(Cand)*cap);
	unsigned char** lay_in = calloc(maxframes+1, sizeof(void*)); unsigned** lay_par = calloc(maxframes+1, sizeof(void*));
	long ncur = 1; int sz = save(tmp); memcpy(cur, tmp, sz); poff[0] = 0; poff[1] = sz;
	int result = -1; unsigned wi = 0, wp = 0;
	for (int f = 0; f < maxframes/macro && ncur && result < 0; f++) {
		long nc = 0;
		for (long n = 0; n < ncur && result < 0; n++) {
			const unsigned char* s = cur + poff[n];
			restore(s); OBJ* pl = find_player(); int dj = pl ? pl->djump : 0;
			for (int k = 0; k < ninputs; k++) {
				if (move_set[k].dash && dj <= 0) continue;
				restore(s); btns = to_btns(move_set[k]); Celeste_P8_set_input(0, btns);
				int st = run_input(rx, ry, goal, level);
				if (st == 2 && goal == 0) { result = (f+1)*macro; wi = k; wp = n; break; }
				if (st == 3) { result = (f+1)*macro; wi = k; wp = n; break; }
				if (st != 1) continue;
				OBJ* p = find_player();
				if (nc >= ccap) continue;
				cands[nc++] = (Cand){bucket_key(), score_player(p) + (int)(rnd32() % 5), (unsigned)n, (unsigned char)k};
			}
		}
		if (result >= 0) { lay_in[f] = malloc(1); lay_par[f] = malloc(4); lay_in[f][0] = wi; lay_par[f][0] = wp; }
		else {
			qsort(cands, nc, sizeof(Cand), cand_cmp);
			long ns = 0, explore = cap/4; /* a quarter of the beam is random, to keep alternatives alive */
			stamp++;
			for (long i = 0; i < nc && ns < cap - explore; i++) if (bucket_take(cands[i].key, per_bucket)) sel[ns++] = cands[i];
			for (long tries = 0; tries < explore*4 && ns < cap; tries++) {
				long i = rnd32() % nc; if (cands[i].score >= 0x7fffffff) continue;
				if (bucket_take(cands[i].key, per_bucket+2)) { sel[ns++] = cands[i]; cands[i].score = 0x7fffffff; }
			}
			lay_in[f] = malloc(ns+1); lay_par[f] = malloc((ns+1)*sizeof(unsigned));
			long nn = 0; noff[0] = 0;
			for (long i = 0; i < ns; i++) {
				restore(cur + poff[sel[i].par]); btns = to_btns(move_set[sel[i].in]); Celeste_P8_set_input(0, btns); run_input(rx, ry, goal, level);
				int sz2 = save(tmp);
				if (noff[nn] + sz2 > (long)arena - (long)SNAP_MAX) break;
				memcpy(nxt + noff[nn], tmp, sz2); noff[nn+1] = noff[nn] + sz2;
				lay_in[f][nn] = sel[i].in; lay_par[f][nn] = sel[i].par; nn++;
			}
			ncur = nn; memcpy(poff, noff, sizeof(long)*(nn+1));
			unsigned char* t2 = cur; cur = nxt; nxt = t2;
			if (getenv("PROG")) fprintf(stderr, "f%d nodes %ld best %d\n", f, nn, sel[0].score);
		}
		if (result >= 0) {
			if (verbose) {
				char* path = malloc(maxframes*8); int len = 0; int stack[1000], sp = 0; long idx = wp;
				stack[sp++] = wi;
				for (int ff = f-1; ff >= 0; ff--) { stack[sp++] = lay_in[ff][idx]; idx = lay_par[ff][idx]; }
				for (int i = sp-1; i >= 0; i--) len += sprintf(path+len, "%d,", to_btns(move_set[stack[i]]));
				printf("  inputs after the %d frame spawn: %s\n", spawn, path); free(path);
			}
			break;
		}
	}
	for (int f = 0; f < maxframes; f++) { free(lay_in[f]); free(lay_par[f]); }
	free(lay_in); free(lay_par); free(cur); free(nxt); free(tmp); free(poff); free(noff); free(cands); free(sel);
	return result;
}

/* thorough mode: breadth first, every coarse state is expanded once (a few per bucket) */
static int search_bfs(int rx, int ry, int djump, int goal, int verbose, int maxframes, long cap, int per_bucket) {
	for (int i = 0; i < MAX_OBJECTS; i++) objects[i].active = false;
	max_djump[0] = djump; has_key[0] = false; cur_inst->restart_delay[0] = 0; pause_player = false; freeze = 0;
	memset(got_fruit, 0, sizeof got_fruit);
	load_room(rx, ry);
	int spawn = 0;
	for (; spawn < 200 && !find_player(); spawn++) { btns = 0; Celeste_P8_set_input(0, 0); Celeste_P8_update(); }
	if (!find_player()) { puts("no player spawn"); return -1; }
	int level = rx % 8 + ry*8;
	size_t arena = (size_t)cap * (sizeof(Head) + 8*SEG) + SNAP_MAX;
	unsigned char *cur = malloc(arena), *nxt = malloc(arena), *tmp = malloc(SNAP_MAX);
	long *poff = malloc(sizeof(long)*(cap+2)), *noff = malloc(sizeof(long)*(cap+2));
	unsigned char** lay_in = calloc(maxframes+1, sizeof(void*)); unsigned** lay_par = calloc(maxframes+1, sizeof(void*));
	stamp++;
	long ncur = 1; int sz = save(tmp); memcpy(cur, tmp, sz); poff[0] = 0; poff[1] = sz;
	int result = -1; unsigned wi = 0, wp = 0; int f;
	for (f = 0; f < maxframes/macro && ncur && result < 0; f++) {
		long nn = 0; noff[0] = 0;
		lay_in[f] = malloc(cap); lay_par[f] = malloc(cap*sizeof(unsigned));
		for (long n = 0; n < ncur && result < 0; n++) {
			const unsigned char* s = cur + poff[n];
			restore(s); OBJ* pl = find_player(); int dj = pl ? pl->djump : 0;
			for (int k = 0; k < ninputs; k++) {
				if (move_set[k].dash && dj <= 0) continue;
				restore(s); btns = to_btns(move_set[k]); Celeste_P8_set_input(0, btns);
				int st = run_input(rx, ry, goal, level);
				if (st == 2 && goal == 0) { result = (f+1)*macro; wi = k; wp = n; break; }
				if (st == 3) { result = (f+1)*macro; wi = k; wp = n; break; }
				if (st != 1) continue;
				if (nn >= cap || !bucket_take(bucket_key(), per_bucket)) continue;
				int sz2 = save(tmp);
				if (noff[nn] + sz2 > (long)arena - (long)SNAP_MAX) continue;
				memcpy(nxt + noff[nn], tmp, sz2); noff[nn+1] = noff[nn] + sz2;
				lay_in[f][nn] = k; lay_par[f][nn] = n; nn++;
			}
		}
		if (result >= 0) {
			lay_in[f][0] = wi; lay_par[f][0] = wp;
			if (verbose) {
				char* path = malloc(maxframes*8); int len = 0; int stack[2000], sp = 0; long idx = wp;
				stack[sp++] = wi;
				for (int ff = f-1; ff >= 0; ff--) { stack[sp++] = lay_in[ff][idx]; idx = lay_par[ff][idx]; }
				for (int i = sp-1; i >= 0; i--) len += sprintf(path+len, "%d,", to_btns(move_set[stack[i]]));
				printf("  inputs after the %d frame spawn: %s\n", spawn, path); free(path);
			}
			break;
		}
		ncur = nn; memcpy(poff, noff, sizeof(long)*(nn+1));
		unsigned char* t2 = cur; cur = nxt; nxt = t2;
		if (getenv("PROG")) fprintf(stderr, "f%d nodes %ld\n", f, nn);
	}
	for (int g = 0; g <= f && g < maxframes; g++) { free(lay_in[g]); free(lay_par[g]); }
	free(lay_in); free(lay_par); free(cur); free(nxt); free(tmp); free(poff); free(noff);
	return result;
}

static int thorough;
int main(int argc, char** argv) {
	int bonly = 0, djump = 1, berries = 0, verbose = 0, rooms[40], nr = 0, maxf = 360; long cap = 3000; int per = 2;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-d2")) djump = 2; else if (!strcmp(argv[i], "-b")) berries = 1; else if (!strcmp(argv[i], "-B")) { berries = 1; bonly = 1; }
		else if (!strcmp(argv[i], "-v")) verbose = 1; else if (!strcmp(argv[i], "-t")) { thorough = 1; cap = 150000; per = 3; } else if (!strcmp(argv[i], "-f")) maxf = atoi(argv[++i]); else if (!strcmp(argv[i], "-m")) macro = atoi(argv[++i]); else if (!strcmp(argv[i], "-D")) with_draw = 1;
		else if (!strcmp(argv[i], "-c")) cap = atol(argv[++i]); else if (!strcmp(argv[i], "-k")) per = atoi(argv[++i]); else rooms[nr++] = atoi(argv[i]);
	}
	if (!nr) for (int i = 0; i < 31; i++) rooms[nr++] = i;
	Celeste_P8_set_call_func(cb); Celeste_P8_set_rndseed(1); Celeste_P8_init();
	slot_mask = (1ULL << 20) - 1; slots = calloc(slot_mask+1, sizeof(Slot));
	init_inputs();
	for (int i = 0; i < nr; i++) {
		int r = rooms[i]; int f = bonly ? 0 : (thorough ? search_bfs : search)(r % 8, r / 8, djump, 0, verbose, maxf, cap, per);
		if (!bonly) printf("room %2d: %s", r, f < 0 ? "NO EXIT FOUND" : "ok"); else printf("room %2d: ", r);
		if (f >= 0 && !bonly) printf(" (%d frames, %.1fs)", f, f/30.0);
		if (berries) {
			int has = 0; for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
				int e = TILE_ENTITY(tilemap_data[(r%8*16+x) + (r/8*16+y)*TILEMAP_W]); if (e == ENT_STRAWBERRY || e == ENT_FLY_STRAWBERRY || e == ENT_CHEST) has = 1; }
			if (has) { int b = (thorough ? search_bfs : search)(r % 8, r / 8, djump, 1, 0, maxf+240, cap, per); printf(", berry %s", b < 0 ? "UNREACHABLE" : "ok"); if (b >= 0) printf(" (%d frames)", b); }
		}
		puts(""); fflush(stdout);
	}
	return 0;
}
