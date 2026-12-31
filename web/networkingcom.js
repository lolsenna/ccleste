
export const incomingPackets = [];
export let dataChannel = null;

export function setDataChannel(channel) {
    dataChannel = channel;
}

export function handleIncomingMessage(event) {


    if (event.data instanceof ArrayBuffer) {

        incomingPackets.push(
            new Uint8Array(
                event.data
            )
        );

        return;
    }

    if (event.data instanceof Blob) {

        event.data.arrayBuffer()
            .then(buffer => {
                incomingPackets.push(
                    new Uint8Array(buffer)
                );
            });

        return;
    }


    if (typeof event.data === "string") {

        const encoded =
            new TextEncoder().encode(
                event.data
            );

        incomingPackets.push(
            encoded
        );
    }
}
window.network_is_connected = function () {
    return dataChannel &&
           dataChannel.readyState === "open" ? 1 : 0;
};

window.network_send = function (ptr, length) {
    if (!dataChannel || dataChannel.readyState !== "open")
        return 0;

    const bytes = HEAPU8.slice(ptr, ptr + length);

    dataChannel.send(bytes);
    return 1;
};

window.network_receive = function (ptr, maxLength) {
    if (incomingPackets.length === 0)
        return 0;

    const packet = incomingPackets[0];

    if (packet.length > maxLength)
        return -1;

    incomingPackets.shift();

    HEAPU8.set(packet, ptr);
    return packet.length;
};