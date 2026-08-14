#include <stdio.h>
#include <stddef.h>
#include <netinet/in.h>

#include "lpt.h"
#include "base/base.h"
#include "io/io.h"

size_t lpt_buffer_has_shortread(Buffer buf) {
    MessageLength msglen = ntohs(*(MessageLength*)buf.base);
    return (msglen > buf.filled) ? (msglen - buf.filled) : 0;
}

void lpt_buffer_handle_shortread(IOContext *ctx, Buffer buf, size_t expected) {
    buf.expected = expected;
    ctx->pending_read = buf;
}

int lpt_buffer_write(Buffer *buf, const Byte *msg, MessageLength len) {
    MessageLength msglen = htons(len);
    Buffer_write(buf, &msglen, sizeof(msglen));
    Buffer_write(buf, msg, len);
    return CHATROOM_OK;
}

Buffer lpt_buffer_strip_length(Buffer buf) {
    return (Buffer){
        .base = &(buf.base[sizeof(MessageLength)]),
        .filled = buf.filled - sizeof(MessageLength),
        .cap = buf.cap,
    };
}
