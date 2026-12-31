#include "coop.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gekkonet.h>

#include "celeste.h"
#include "network.h"

/* frames the local buttons are held back, which means the other player's buttons arrive in time more often */
#ifndef COOP_INPUT_DELAY
#define COOP_INPUT_DELAY 2
#endif
/* how many frames the game may guess the other player's buttons before it waits */
#ifndef COOP_PREDICTION
#define COOP_PREDICTION 8
#endif
#define MAX_PACKET 65536
#define MAX_PACKETS_PER_POLL 64

static GekkoSession* sess;
static int local_handle = -1, remote_handle = -1, local_pid;
static bool started, resim;
static int rollbacks;
static int last_frame;
static char status[96];

void (*coop_save_hook)(int frame, unsigned checksum);

/* ---- GekkoNet transport: every packet goes through network_send / network_receive ------------------------ */

static const char peer_address[4] = { 'p', 'e', 'e', 'r' };
static unsigned char packet_buffer[MAX_PACKET];

static void adapter_send(GekkoNetAddress* addr, const char* data, int length) {
	(void)addr; /* there is only one other machine */
	network_send(data, length);
}

static GekkoNetResult* packets[MAX_PACKETS_PER_POLL];

static GekkoNetResult** adapter_receive(int* length) {
	int n = 0;
	while (n < MAX_PACKETS_PER_POLL) {
		int size = network_receive(packet_buffer, MAX_PACKET);
		if (size <= 0) break;
		/* GekkoNet frees the result, its address and its data separately, with adapter_free */
		GekkoNetResult* r = (GekkoNetResult*)malloc(sizeof *r);
		r->addr.data = malloc(sizeof peer_address);
		memcpy(r->addr.data, peer_address, sizeof peer_address);
		r->addr.size = sizeof peer_address;
		r->data = malloc(size);
		memcpy(r->data, packet_buffer, size);
		r->data_len = size;
		packets[n++] = r;
	}
	*length = n;
	return packets;
}

static void adapter_free(void* p) {
	free(p);
}

static GekkoNetAdapter adapter = { adapter_send, adapter_receive, adapter_free };

/* ---- session ----------------------------------------------------------------------------------------------- */

static void set_status(const char* s) {
	snprintf(status, sizeof status, "%s", s);
}

bool coop_start(int local_player) {
	if (sess) coop_stop();
	local_pid = local_player ? 1 : 0;
	started = resim = false;
	rollbacks = 0;
	last_frame = 0;

	if (!gekko_create(&sess, GekkoGameSession)) return false;
	GekkoConfig cfg;
	memset(&cfg, 0, sizeof cfg);
	cfg.num_players = 2;
	cfg.max_spectators = 0;
	cfg.max_input_prediction_window = COOP_PREDICTION;
	cfg.input_size = 1;
	cfg.state_size = (unsigned)Celeste_P8_coop_state_size();
	cfg.limited_saving = false;
	cfg.desync_detection = true;
	gekko_start(sess, &cfg);
	gekko_net_adapter_set(sess, &adapter);

	/* players are numbered in the order they are added, which has to be the same on both machines */
	GekkoNetAddress remote_addr;
	remote_addr.data = (void*)peer_address;
	remote_addr.size = sizeof peer_address;
	if (local_pid == 0) {
		local_handle = gekko_add_actor(sess, GekkoLocalPlayer, NULL);
		remote_handle = gekko_add_actor(sess, GekkoRemotePlayer, &remote_addr);
	} else {
		remote_handle = gekko_add_actor(sess, GekkoRemotePlayer, &remote_addr);
		local_handle = gekko_add_actor(sess, GekkoLocalPlayer, NULL);
	}
	gekko_set_local_delay(sess, local_handle, COOP_INPUT_DELAY);

	/* both machines start from the same state */
	Celeste_P8_set_rndseed(8);
	Celeste_P8_init_coop(2);
	Celeste_P8_set_view(local_pid);
	set_status("connecting");
	return true;
}

void coop_stop(void) {
	if (sess) gekko_destroy(&sess);
	sess = NULL;
	started = resim = false;
	set_status("");
}

bool coop_active(void) { return sess != NULL; }
bool coop_resimulating(void) { return resim; }
bool coop_synced(void) { return sess && started; }
int coop_local_player(void) { return local_pid; }
const char* coop_status(void) { return status; }
int coop_rollbacks(void) { return rollbacks; }
float coop_frames_ahead(void) { return sess && started ? gekko_frames_ahead(sess) : 0.0f; }

static void handle_session_events(void) {
	int n = 0;
	GekkoSessionEvent** ev = gekko_session_events(sess, &n);
	for (int i = 0; i < n; i++) {
		switch (ev[i]->type) {
			case GekkoPlayerSyncing:
				set_status("connecting");
				break;
			case GekkoPlayerConnected:
				break;
			case GekkoSessionStarted:
				started = true;
				set_status("");
				break;
			case GekkoPlayerDisconnected:
				started = false;
				set_status("partner disconnected");
				break;
			case GekkoDesyncDetected:
				snprintf(status, sizeof status, "desync at frame %d", ev[i]->data.desynced.frame);
				fprintf(stderr, "%s\n", status);
				break;
			default:
				break;
		}
	}
}

bool coop_frame(int buttons) {
	if (!sess) return false;
	gekko_network_poll(sess);
	if (!started) {
		/* the handshake is finished by update_session */
		int n = 0;
		gekko_update_session(sess, &n);
		handle_session_events();
		return false;
	}
	handle_session_events();

	unsigned char input = (unsigned char)buttons;
	gekko_add_local_input(sess, local_handle, &input);

	int n = 0;
	bool advanced = false;
	GekkoGameEvent** ev = gekko_update_session(sess, &n);
	for (int i = 0; i < n; i++) {
		GekkoGameEvent* e = ev[i];
		switch (e->type) {
			case GekkoSaveEvent: {
				unsigned cs = 0;
				Celeste_P8_coop_save(e->data.save.state, &cs);
				*e->data.save.state_len = (unsigned)Celeste_P8_coop_state_size();
				*e->data.save.checksum = cs;
				if (coop_save_hook) coop_save_hook(e->data.save.frame, cs);
				break;
			}
			case GekkoLoadEvent:
				Celeste_P8_coop_load(e->data.load.state);
				rollbacks++;
				break;
			case GekkoAdvanceEvent:
				Celeste_P8_set_input(0, e->data.adv.inputs[0]);
				Celeste_P8_set_input(1, e->data.adv.inputs[1]);
				resim = e->data.adv.rolling_back;
				Celeste_P8_update();
				resim = false;
				last_frame = e->data.adv.frame;
				advanced = true;
				break;
			default:
				break;
		}
	}
	handle_session_events();
	return advanced;
}
