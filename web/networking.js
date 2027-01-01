/*
 * networking.js
 *
 * Thin JavaScript/WebRTC bridge for a C/raylib WebAssembly game.
 *
 * Firebase is used only for:
 *   - anonymous authentication
 *   - room creation/joining
 *   - WebRTC signaling
 *
 * Once the RTCDataChannel opens, game packets go directly P2P.
 */
const networkingcom = await import(
    new URL("./networkingcom.js", document.baseURI).href
);

import { initializeApp }
    from "https://www.gstatic.com/firebasejs/12.16.0/firebase-app.js";

import { getAuth, signInAnonymously }
    from "https://www.gstatic.com/firebasejs/12.16.0/firebase-auth.js";

import {
    getDatabase, ref, get, set, remove, push,
    onValue, onChildAdded, off, onDisconnect,
    runTransaction, serverTimestamp
} from "https://www.gstatic.com/firebasejs/12.16.0/firebase-database.js";

const firebaseConfig = {
    apiKey: "AIzaSyAjAhSxkxh0oS7t4yE68kzmc-MNz9FFmms",
    authDomain: "minefield-42496.firebaseapp.com",
    projectId: "minefield-42496",
    storageBucket: "minefield-42496.firebasestorage.app",
    messagingSenderId: "680039732722",
    appId: "1:680039732722:web:12c4981b0ec530cde4c76b",
    measurementId: "G-XPJ144R5Y2"
};

const app = initializeApp(firebaseConfig);
const auth = getAuth(app);
const db = getDatabase(app);

let playerId = sessionStorage.getItem("raylibPlayerId");
if (!playerId) {
    playerId = crypto.randomUUID();
    sessionStorage.setItem("raylibPlayerId", playerId);
}

let firebaseUid = null;
let roomId = null;
let role = null;
let peerPlayerId = null;

let roomRef = null;
let signalsRef = null;
let disconnectHandle = null; // onDisconnect() hook for whichever node we own (room, for the host; our guestId slot, for the guest)

let peerConnection = null;

let signalingStarted = false;
let connectionHandled = false;

const pendingIceCandidates = [];


/* ---------------------------------------------------------------
 * Small UI used by the shell.
 * --------------------------------------------------------------- */
// near the top of networking.js, after the variable declarations
window.NetworkState = {
    get playerId() { return playerId; },
    get firebaseUid() { return firebaseUid; },
    get roomId() { return roomId; },
    get role() { return role; },
    get peerPlayerId() { return peerPlayerId; },
};
function $(id) {
    return document.getElementById(id);
}

function log(...args) {
    console.log("[network]", ...args);
    const element = $("networkLog");
    if (element) {
        element.textContent += args.map(String).join(" ") + "\n";
        element.scrollTop = element.scrollHeight;
    }
}

function setStatus(text, className = "") {
    const element = $("networkStatus");
    if (!element) return;
    element.textContent = text;
    element.className = className;
}

/* ---------------------------------------------------------------
 * Public JS API used by C through Emscripten.
 *
 * network_send(ptr, length)
 * network_receive(ptr, maxLength)
 * network_is_connected()
 *
 * network_receive returns:
 *   > 0 = number of bytes copied
 *     0 = no packet waiting
 *    -1 = destination buffer too small
 * --------------------------------------------------------------- */



/*
 * Returns which side of the pairing this client is:
 *   0 = not yet known
 *   1 = host  (created the room -- deals the board in main.c)
 *   2 = guest (joined the room -- waits for the host's board packet)
 *
 * `role` is set as soon as connectRoom() succeeds, which
 * happens before the RTCDataChannel even opens, so by the time
 * network_is_connected() first returns true this is already correct.
 */
window.network_get_role = function () {
    if (role === "host") return 1;
    if (role === "guest") return 2;
    return 0;
};

/* ---------------------------------------------------------------
 * Firebase authentication
 * --------------------------------------------------------------- */

async function authenticate() {
    log("Authenticating with Firebase...");

    const result = await signInAnonymously(auth);
    firebaseUid = result.user.uid;

    $("network-identity").textContent =
        `Player: ${playerId}\nFirebase UID: ${firebaseUid}`;

    setStatus("Connected. Type a room name to play with a friend.", "info");
    setConnectUiEnabled(true);
    $("roomInput").focus();
}

/* ---------------------------------------------------------------
 * Room handling
 * --------------------------------------------------------------- */

/*
 * One text box, one button: type a room name and connect. Whoever gets there first creates the room and becomes the
 * host (player 1), the next one joins it as the guest (player 2). A third person gets "room full".
 *
 * The security rules only allow hostId/guestId/createdAt/signals under a room, so both roles are claimed with an
 * atomic transaction on their own field. That makes it safe when two people connect at the same moment: exactly one
 * of them wins the host slot and the other one falls through to the guest slot.
 */
const ROOM_NAME_PATTERN = /^[A-Z0-9_-]{1,32}$/;

async function connectRoom() {
    const requestedRoom =
        $("roomInput").value.trim().toUpperCase();

    if (!requestedRoom) {
        setStatus("Enter a room name.", "error");
        return false;
    }

    if (!ROOM_NAME_PATTERN.test(requestedRoom)) {
        setStatus(
            "Room names can use letters, numbers, - and _ (up to 32).",
            "error"
        );
        return false;
    }

    setStatus("Connecting to room " + requestedRoom + "...", "waiting");

    // First try to be the host: this only succeeds if nobody has claimed the room yet.
    const hostRef = ref(db, `rooms/${requestedRoom}/hostId`);

    const hostClaim = await runTransaction(
        hostRef,
        currentHostId => (currentHostId === null || currentHostId === undefined ? playerId : undefined)
    );

    if (hostClaim.committed) {
        await becomeHost(requestedRoom);
        return true;
    }

    // Somebody is already hosting it, so try to be the guest.
    const hostId = hostClaim.snapshot.val();

    const guestRef = ref(db, `rooms/${requestedRoom}/guestId`);

    const guestClaim = await runTransaction(
        guestRef,
        currentGuestId => (currentGuestId === null || currentGuestId === undefined ? playerId : undefined)
    );

    if (!guestClaim.committed) {
        setStatus(
            "ROOM FULL \u2014 two players are already in " + requestedRoom + ".",
            "error"
        );
        return false;
    }

    becomeGuest(requestedRoom, hostId, guestRef);
    return true;
}

async function becomeHost(newRoomId) {
    roomId = newRoomId;
    roomRef = ref(db, `rooms/${roomId}`);
    role = "host";

    signalsRef = ref(db, `rooms/${roomId}/signals/${playerId}`);

    await set(ref(db, `rooms/${roomId}/createdAt`), serverTimestamp());

    // If this tab disappears before pairing, remove the whole room so the name frees up automatically.
    disconnectHandle = onDisconnect(roomRef);
    disconnectHandle.remove();

    $("roomCode").textContent = roomId;
    $("roomDisplay").hidden = false;

    setStatus(
        `Room ${roomId} is ready. Waiting for another player...`,
        "waiting"
    );

    log("ROOM CREATED:", roomId);
    startRoomListeners();
}

function becomeGuest(joinedRoomId, hostId, guestRef) {
    roomId = joinedRoomId;
    roomRef = ref(db, `rooms/${roomId}`);
    role = "guest";
    peerPlayerId = hostId;

    signalsRef = ref(db, `rooms/${roomId}/signals/${playerId}`);

    // If this tab disappears before pairing finishes, free our guest slot so someone else can join.
    disconnectHandle = onDisconnect(guestRef);
    disconnectHandle.remove();

    $("roomCode").textContent = roomId;
    $("roomDisplay").hidden = false;

    setStatus(
        "Joined room " + roomId + ". Establishing WebRTC...",
        "waiting"
    );

    log("ROOM JOINED:", roomId);
    startRoomListeners();
}

/* ---------------------------------------------------------------
 * Firebase room/signaling listeners
 * --------------------------------------------------------------- */

function startRoomListeners() {
    onValue(roomRef, snapshot => {
        const room = snapshot.val();

        if (!room) {
            // The host deletes the room the moment the data channel opens. That can reach the guest just before
            // its own channel reports open, so it is only an error if the two were not already connected.
            const channelState = networkingcom.dataChannel?.readyState;
            const pcState = peerConnection?.connectionState;
            const alreadyConnected =
                channelState === "open" ||
                pcState === "connected";

            if (!alreadyConnected)
                setStatus("Room no longer exists.", "error");
            return;
        }

        // Guest already learned peerPlayerId (the hostId) from its
        // claim of the room in connectRoom(); the host has to wait here for
        // a guestId to show up.
        if (role === "host" && room.guestId && !peerPlayerId)
            peerPlayerId = room.guestId;

        if (peerPlayerId && !signalingStarted) {
            startWebRTC();
        }
    });

    onChildAdded(signalsRef, async snapshot => {
        const signal = snapshot.val();

        if (!signal)
            return;

        if (signal.from !== peerPlayerId)
            return;

        try {
            await handleSignal(JSON.parse(signal.payload));
        } catch (error) {
            console.error(error);
            log("SIGNAL ERROR:", error.message);
        }

        try {
            await remove(snapshot.ref);
        } catch (error) {
            log("Signal cleanup error:", error.message);
        }
    });
}

/* ---------------------------------------------------------------
 * WebRTC
 * --------------------------------------------------------------- */

async function startWebRTC() {
    if (signalingStarted || !peerPlayerId)
        return;

    signalingStarted = true;

    log("Starting WebRTC:", role);

    peerConnection =
        new RTCPeerConnection({
            iceServers: [
                {
                    urls:
                        "stun:stun.l.google.com:19302"
                }
            ]
        });

    peerConnection.onconnectionstatechange =
        async () => {

            const state =
                peerConnection.connectionState;

            log("WebRTC state:", state);

            if (state === "connected")
                await handleWebRTCConnected();

            else if (state === "failed")
                setStatus(
                    "WebRTC connection FAILED.",
                    "error"
                );

            else if (state === "disconnected")
                setStatus(
                    "WebRTC disconnected.",
                    "error"
                );
        };

    peerConnection.onicecandidate =
        async event => {

            if (!event.candidate)
                return;

            await sendSignal({
                type: "ice",
                data: event.candidate.toJSON()
            });
        };

    peerConnection.ondatachannel =
        event => {
            setupDataChannel(event.channel);
        };

    /*
     * Host creates the DataChannel.
     */
    if (role === "host") {

        networkingcom.setDataChannel(
            peerConnection.createDataChannel(
                "game"
            )
        );

        setupDataChannel(networkingcom.dataChannel);

        const offer =
            await peerConnection.createOffer();

        await peerConnection.setLocalDescription(
            offer
        );

        await sendSignal({
            type: "offer",
            data: {
                type: offer.type,
                sdp: offer.sdp
            }
        });
    }
}
async function handleWebRTCConnected() {
    if (connectionHandled)
        return;

    connectionHandled = true;

    log("P2P CONNECTED");

    setStatus(
        "P2P CONNECTED!",
        "connected"
    );

    // No Firebase writes here: the rules don't have a "players" node
    // or a "status" field to record this in, and Firebase's job is
    // done anyway once the peers are talking directly. The real
    // cleanup (dropping listeners, freeing the room code) happens in
    // setupDataChannel()'s onopen handler below, keyed off the actual
    // RTCDataChannel opening rather than this connection-state event.
}
async function handleSignal(signal) {

    if (!peerConnection)
        await startWebRTC();

    if (signal.type === "offer") {

        await peerConnection.setRemoteDescription(
            new RTCSessionDescription(
                signal.data
            )
        );

        await flushPendingIce();

        const answer =
            await peerConnection.createAnswer();

        await peerConnection.setLocalDescription(
            answer
        );

        await sendSignal({
            type: "answer",
            data: {
                type: answer.type,
                sdp: answer.sdp
            }
        });

        return;
    }

    if (signal.type === "answer") {

        await peerConnection.setRemoteDescription(
            new RTCSessionDescription(
                signal.data
            )
        );

        await flushPendingIce();

        return;
    }

    if (signal.type === "ice") {

        const candidate =
            new RTCIceCandidate(
                signal.data
            );

        /*
         * ICE can arrive before SDP.
         */
        if (!peerConnection.remoteDescription) {

            pendingIceCandidates.push(
                candidate
            );

            return;
        }

        await peerConnection.addIceCandidate(
            candidate
        );
    }
}

async function flushPendingIce() {

    if (!peerConnection?.remoteDescription)
        return;

    while (pendingIceCandidates.length) {

        const candidate =
            pendingIceCandidates.shift();

        try {
            await peerConnection.addIceCandidate(
                candidate
            );
        } catch (error) {
            log(
                "Queued ICE error:",
                error.message
            );
        }
    }
}

async function sendSignal(signal) {

    /*
     * The rules validate each signal message as
     * hasChildren(['from', 'payload']) with payload as a size-capped
     * string -- so the { type, data } shape has to be serialized into
     * one string field rather than stored as separate keys.
     */
    const targetRef =
        ref(
            db,
            `rooms/${roomId}/signals/${peerPlayerId}`
        );

    await push(
        targetRef,
        {
            from: playerId,
            payload: JSON.stringify(signal),
            timestamp: serverTimestamp()
        }
    );
}

/* ---------------------------------------------------------------
 * DataChannel
 * --------------------------------------------------------------- */

function setupDataChannel(channel) {

    networkingcom.setDataChannel(channel);

    log("DataChannel:", channel.label);

    networkingcom.dataChannel.binaryType = "arraybuffer";

    networkingcom.dataChannel.onopen = async () => {

        log("P2P DATA CHANNEL OPEN");

        setStatus(
            "P2P CONNECTED!",
            "connected"
        );

        // Firebase's job is done once the peers are directly
        // connected -- stop listening and clean up the room/guest
        // slot rather than trying to record "connected" state
        // anywhere (the rules don't allow a "players"/"status" node
        // to write that into in the first place).
        try {
            if (signalsRef) {
                off(signalsRef);
                signalsRef = null;
            }
            if (roomRef) {
                off(roomRef);
            }

            if (role === "host") {
                if (disconnectHandle) {
                    await disconnectHandle.cancel();
                }
                await remove(roomRef);
            } else if (disconnectHandle) {
                await disconnectHandle.cancel();
            }
        } catch (error) {
            log(
                "Firebase cleanup error:",
                error.message
            );
        }
    };

    networkingcom.dataChannel.onmessage =
        networkingcom.handleIncomingMessage;

    networkingcom.dataChannel.onerror =
        error => {
            log("DataChannel error:", error);
        };

    networkingcom.dataChannel.onclose =
        () => {
            log("DataChannel closed.");
            setStatus(
                "P2P connection closed.",
                "error"
            );
        };
}

/* ---------------------------------------------------------------
 * Shell UI
 * --------------------------------------------------------------- */

function setConnectUiEnabled(enabled) {
    $("connectButton").disabled = !enabled;
    $("roomInput").disabled = !enabled;
}

$("connectButton").onclick =
    async () => {
        setConnectUiEnabled(false);
        try {
            // on success the box stays locked: one game per page load
            if (!await connectRoom())
                setConnectUiEnabled(true);
        } catch (error) {
            console.error(error);
            log("CONNECT ERROR:", error.message);
            setStatus(
                "Connect error: " + error.message,
                "error"
            );
            setConnectUiEnabled(true);
        }
    };

$("roomInput").addEventListener(
    "keydown",
    event => {
        if (event.key === "Enter" && !$("connectButton").disabled)
            $("connectButton").click();
    }
);

updateIdentity();

function updateIdentity() {
    $("network-identity").textContent =
        `Player: ${playerId}`;
}

authenticate().catch(error => {
    console.error(error);
    log(
        "Firebase authentication error:",
        error.code,
        error.message
    );

    setStatus(
        `Firebase Auth Error: ${error.code}`,
        "error"
    );
});