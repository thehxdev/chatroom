#ifndef CHATROOM_BASE_BASE_H
#define CHATROOM_BASE_BASE_H

#include <stdint.h>

typedef uint8_t Byte;
typedef uint16_t MessageLength;

#define MESSAGE_MAX_LEN         (UINT16_MAX + 1)
#define MESSAGE_MAX_TEXT_LEN    (MESSAGE_MAX_LEN - sizeof(MessageLength))

#define MIN(a, b)   (((a) > (b)) ? (b) : (a))

enum {
    CHATROOM_OSERR  = -1,
    CHATROOM_OK     =  0,
    CHATROOM_ERR    =  1,
};

#endif // CHATROOM_BASE_BASE_H
