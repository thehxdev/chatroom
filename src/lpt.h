#ifndef CHATROOM_LPT_H
#define CHATROOM_LPT_H

#include "base/base.h"
#include "io/io.h"
#include "io/buffer.h"

size_t lpt_buffer_has_shortread(Buffer buf);

void lpt_buffer_handle_shortread(IOContext *ctx, Buffer buf, size_t expected);

int lpt_buffer_write(Buffer *buf, const Byte *msg, MessageLength len);

Buffer lpt_buffer_strip_length(Buffer buf);

#endif // CHATROOM_LPT_H
