static size_t get_buffer_unfilled_bytes_with_length_prefix(Buffer buf) {
    MessageLength msglen = ntohs(*(MessageLength*)buf.base);
    return (msglen > buf.filled) ? (msglen - buf.filled) : 0;
}

static int write_to_buffer_with_length_prefix(Buffer *buf, const Byte *msg, MessageLength len) {
    MessageLength msglen = htons(len);
    write_to_buffer(buf, &msglen, sizeof(msglen));
    write_to_buffer(buf, msg, len);
    return CHATROOM_OK;
}

static Buffer strip_buffer_length_prefix_nocopy(Buffer buf) {
    return (Buffer){
        .base = &(buf.base[sizeof(MessageLength)]),
        .filled = buf.filled - sizeof(MessageLength),
        .cap = buf.cap,
    };
}
