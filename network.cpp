#include "network.h"

#include <string.h>

#ifdef __EMSCRIPTEN__

#include <emscripten/emscripten.h>

/*
 * These functions are implemented by networking.js.
 *
 * EM_JS is used to create C-callable JavaScript functions.
 */

EM_JS(int, js_network_is_connected, (), {
    return window.network_is_connected
        ? window.network_is_connected()
        : 0;
});

EM_JS(int, js_network_send,
      (const void *data, int size), {

    if (!window.network_send)
        return 0;

    return window.network_send(
        data,
        size
    );
});

EM_JS(int, js_network_receive,
      (void *buffer, int max_size), {

    if (!window.network_receive)
        return 0;

    return window.network_receive(
        buffer,
        max_size
    );
});

EM_JS(int, js_network_get_role, (), {
    return window.network_get_role
        ? window.network_get_role()
        : 0;
});

EM_JS(double, js_random_double, (), {
    return Math.random();
});

#else

#include <stdlib.h>

#endif

bool network_init(void)
{
    /*
     * JavaScript initializes Firebase/WebRTC itself.
     * There is nothing C needs to initialize here.
     */
    return true;
}

bool network_is_connected(void)
{
#ifdef __EMSCRIPTEN__
    return js_network_is_connected() != 0;
#else
    return false;
#endif
}

bool network_send(const void *data, int size)
{
#ifdef __EMSCRIPTEN__
    return js_network_send(data, size) != 0;
#else
    (void)data;
    (void)size;
    return false;
#endif
}

int network_receive(void *buffer, int max_size)
{
#ifdef __EMSCRIPTEN__
    return js_network_receive(buffer, max_size);
#else
    (void)buffer;
    (void)max_size;
    return 0;
#endif
}

int network_get_role(void)
{
#ifdef __EMSCRIPTEN__
    return js_network_get_role();
#else
    return 0;
#endif
}

double network_random(void)
{
#ifdef __EMSCRIPTEN__
    return js_random_double();
#else
    return (double)rand() / ((double)RAND_MAX + 1.0);
#endif
}