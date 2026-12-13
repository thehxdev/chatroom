#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <assert.h>
#include <getopt.h>
#include <ctype.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netdb.h>

#include <ev.h>
#include "base/base.h"
#include "base/stb_sprintf.h"

typedef uint8_t Byte;

typedef enum {
    CHATROOM_OSERR  = -1,
    CHATROOM_OK     =  0,
    CHATROOM_ERR    =  1,
} ChatroomReturnCode;

typedef uint16_t MessageLength;

#define MESSAGE_MAX_LEN         KB(64)
#define MESSAGE_MAX_TEXT_LEN    (MESSAGE_MAX_LEN - sizeof(MessageLength))

#include "base/log.c"

static void sigint_cb(EV_P, ev_signal *w, int revents) {
    // If SIGINT is received stop the event loop and stop the server
    log_i("got interrupt signal (SIGINT)");
    ev_break(loop, EVBREAK_ALL);
}

#include "base/base.c"
#include "base/pool.c"
#include "io/buffer.c"
#include "io/io.c"
#include "net.c"
#include "length_prefix.c"
#include "peer.c"

#define STB_SPRINTF_IMPLEMENTATION
#include "base/stb_sprintf.h"
