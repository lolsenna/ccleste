/* Plays two copies of the game against each other over UDP on this machine, with simulated lag and packet loss, and
 * checks that both end up with exactly the same game state on every frame.
 *
 * build (see tools/nettest.sh):  gcc -O1 -I. -I<GekkoNet>/GekkoLib/include -DCELESTE_TEST_HOOKS -DTILEMAP_FILE='"tilemap.h"' \
 *                                    tools/nettest.c <libGekkoNet.a> -lstdc++ -lm -o nettest
 * run:  nettest <role 1|2> <my port> <other port> <frames> <loss %> <latency ms> <jitter ms> <log file> */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>

#include "celeste.c"
#include TILEMAP_FILE
#include "coop.c"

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

/* ---- network.h over UDP, with lag and loss ---- */
static int sent_n, recv_n;
static int sock = -1, role_, loss_pct, latency_ms, jitter_ms;
static struct sockaddr_in remote;
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec*1000.0 + t.tv_nsec/1e6; }
typedef struct { double due; int size; unsigned char data[2048]; } Delayed;
static Delayed queue[512]; static int qn;
static unsigned lcg = 12345;
static int rnd100(void) { lcg = lcg*1664525u + 1013904223u; return (lcg >> 16) % 100; }

static void flush_due(void) {
	double t = now_ms();
	for (int i = 0; i < qn; ) {
		if (queue[i].due <= t) {
			sendto(sock, queue[i].data, queue[i].size, 0, (struct sockaddr*)&remote, sizeof remote);
			queue[i] = queue[--qn];
		} else i++;
	}
}
bool network_init(void) { return true; }
bool network_is_connected(void) { return true; }
int network_get_role(void) { return role_; }
double network_random(void) { return 0.5; }
bool network_send(const void* data, int size) {
	if (rnd100() < loss_pct || qn >= 512 || size > 2048) return true; /* lost */
	queue[qn].due = now_ms() + latency_ms + (jitter_ms ? rnd100() * jitter_ms / 100.0 : 0);
	queue[qn].size = size; memcpy(queue[qn].data, data, size); qn++; sent_n++;
	flush_due();
	return true;
}
int network_receive(void* buffer, int max_size) {
	flush_due();
	int n = (int)recv(sock, buffer, max_size, 0);
	if (n > 0) recv_n++;
	return n > 0 ? n : 0;
}

/* ---- the buttons of the local player: held for a few frames at a time, and now and then a trip to the next room ---- */
static int script(int pid, int frame) {
	static unsigned s[2] = {1, 7}; static int held[2], timer[2];
	if (--timer[pid] <= 0) { s[pid] = s[pid]*1664525u + 1013904223u + frame; held[pid] = (s[pid] >> 8) & 0x3F; timer[pid] = 4 + ((s[pid] >> 20) & 7); }
	int b = held[pid];
	if (frame > 60 && (frame + pid*37) % 140 == 0) b |= 0x40;
	return b;
}

static unsigned cs_log[100000];
static int max_frame;
static void hook(int frame, unsigned cs) { if (frame >= 0 && frame < 100000) { cs_log[frame] = cs; if (frame > max_frame) max_frame = frame; } }

int main(int argc, char** argv) {
	if (argc < 9) { fprintf(stderr, "usage: nettest role myport otherport frames loss%% latency jitter log\n"); return 2; }
	role_ = atoi(argv[1]); int myport = atoi(argv[2]), otherport = atoi(argv[3]), nframes = atoi(argv[4]);
	loss_pct = atoi(argv[5]); latency_ms = atoi(argv[6]); jitter_ms = atoi(argv[7]);
	lcg += role_ * 977;
	sock = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in me = {0}; me.sin_family = AF_INET; me.sin_port = htons(myport); me.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(sock, (struct sockaddr*)&me, sizeof me)) { perror("bind"); return 2; }
	fcntl(sock, F_SETFL, O_NONBLOCK);
	remote = me; remote.sin_port = htons(otherport);

	Celeste_P8_set_call_func(cb);
	coop_save_hook = hook;
	coop_start(role_ - 1);
	int pid = coop_local_player();

	double start = now_ms(); int tick = 0, extra = 0, sim_frames = 0;
	while (extra < 200) {
		static double due_t; if (!due_t) due_t = start; due_t += (1000.0/30.0) * (coop_frames_ahead() > 0.5f ? 1.04 : 1.0); double due = due_t;
		while (now_ms() < due) usleep(500);
		tick++;
		if (getenv("NETDEBUG") && tick % 30 == 0) fprintf(stderr, "role %d tick %d synced %d frame %d sent %d recv %d status '%s'\n", role_, tick, coop_synced(), max_frame, sent_n, recv_n, coop_status());
		if (coop_frame(max_frame >= nframes + 30 ? 0 : script(pid, max_frame))) sim_frames++;
		if (max_frame >= nframes + 30) extra++;
		if (tick > nframes * 12) { fprintf(stderr, "role %d: gave up at frame %d (status '%s')\n", role_, max_frame, coop_status()); break; }
	}
	FILE* f = fopen(argv[8], "w");
	for (int i = 0; i <= nframes; i++) fprintf(f, "%d %08x\n", i, cs_log[i]);
	fclose(f);
	printf("role %d: %d frames, %d simulated (%d replayed), rollbacks %d, status '%s', player levels %d %d\n", role_, max_frame, sim_frames, sim_frames - max_frame, coop_rollbacks(), coop_status(), Celeste_P8_player_level(0), Celeste_P8_player_level(1));
	return 0;
}
