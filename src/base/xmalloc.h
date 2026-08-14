#ifndef CHATROOM_BASE_XMALLOC_H
#define CHATROOM_BASE_XMALLOC_H

#define SIZE_ALIGNMENT  128

#define ALIGN_UP(value, alignment) \
    ((((uintptr_t)value) + ((alignment) - 1)) & (~((alignment) - 1)))

#define xmalloc(size)           malloc(ALIGN_UP((size), SIZE_ALIGNMENT))
#define xrealloc(ptr, size)     realloc((ptr), ALIGN_UP((size), SIZE_ALIGNMENT))
#define xfree(ptr)              free((ptr))

#endif // CHATROOM_BASE_XMALLOC_H
