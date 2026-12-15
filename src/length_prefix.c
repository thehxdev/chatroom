static size_t get_buffer_unfilled_bytes_with_length_prefix(Buffer buf) {
    MessageLength msglen = *(MessageLength*)buf.base;
    return (msglen > buf.filled) ? (msglen - buf.filled) : 0;
}

static int write_to_buffer_with_length_prefix(Buffer *buf, const char *msg, MessageLength len) {
    char tmpbuf[MESSAGE_MAX_LEN];
    len = MIN(MESSAGE_MAX_TEXT_LEN, len);
    *(MessageLength*)tmpbuf = len;
    memmove(&tmpbuf[sizeof(MessageLength)], msg, len);
    write_to_buffer(buf, tmpbuf, sizeof(MessageLength) + len);
    return CHATROOM_OK;
}

static Buffer strip_buffer_length_prefix_nocopy(Buffer buf) {
    return (Buffer){
        .base = &(buf.base[sizeof(MessageLength)]),
        .filled = buf.filled - sizeof(MessageLength),
        .cap = buf.cap,
    };
}
