#ifndef NETWORK_H
#define NETWORK_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* JS/Firebase initializes itself; nothing for C to do here besides call
 * this once at startup for symmetry with the rest of the API. */
bool network_init(void);

/* True once the RTCDataChannel is actually open (see networking.js's
 * setupDataChannel().onopen) - NOT the same as "role known"/"room
 * joined", which can happen well before the P2P link finishes
 * negotiating. */
bool network_is_connected(void);

/* Sends one packet over the open DataChannel. Returns false if nothing
 * is connected yet or the JS side rejected it. */
bool network_send(const void *data, int size);

/* Pops one queued incoming packet into buffer (up to max_size bytes).
 *   > 0 = bytes copied (one packet)
 *     0 = no packet waiting
 *    -1 = destination buffer too small for the next queued packet
 * Call in a loop until it returns <= 0 to fully drain the queue. */
int network_receive(void *buffer, int max_size);

/* Which side of the pairing this client is - resolved as soon as
 * createRoom()/joinRoom() succeeds, before the DataChannel even opens:
 *   0 = not yet known
 *   1 = host  (created the room)
 *   2 = guest (joined the room)
 */
int network_get_role(void);

/* JS-quality randomness (Math.random() in the browser, rand() natively)
 * - fine for non-synchronized, non-sensitive choices like picking mine
 * positions; NOT meant for anything that needs to match bit-for-bit
 * across peers (that's what gekko's deterministic sim is for). */
double network_random(void);

#ifdef __cplusplus
}
#endif

#endif /* NETWORK_H */