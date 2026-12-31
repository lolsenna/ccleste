#ifndef COOP_H
#define COOP_H

#include <stdbool.h>

/* Two player co-op with rollback netcode (GekkoNet), on top of the packet API in network.h.
 *
 * The host (network_get_role() == 1) is player 1, the guest (role 2) is player 2. Both machines run the whole
 * game and only exchange the buttons. */

/* Starts a session and restarts the game as a two player game. local_player is 0 or 1. */
bool coop_start(int local_player);
void coop_stop(void);
bool coop_active(void);

/* Call once per frame with the buttons of the local player (bit n = button n, see Celeste_P8_set_input).
 * This is what runs the game: it advances it by one frame, or several after a correction, or none while it waits
 * for the other player. Returns true when the game advanced. */
bool coop_frame(int buttons);

/* True while frames are being played again after a correction. The sounds of those frames are not played. */
bool coop_resimulating(void);
/* True once both players have connected. Nothing runs before that. */
bool coop_synced(void);
int coop_local_player(void);
/* A short description of what is going on, or "" when everything is fine. */
const char* coop_status(void);
/* Number of frames that were played again because the other player's buttons were not what had been guessed. */
int coop_rollbacks(void);
/* How many frames this machine is ahead of the other one. When it is more than half a frame, run a little slower
 * (about 2%) so the other machine can catch up. Never skip a frame for this: the other side needs the buttons. */
float coop_frames_ahead(void);
/* Test hook: called with (frame, checksum) every time the game state is saved. */
extern void (*coop_save_hook)(int frame, unsigned checksum);

#endif
