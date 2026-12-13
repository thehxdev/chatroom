#include "base.h"

C_LINKAGE_BEGIN

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>



////////////////////////////////////////////////////////////////////////////////
// Section: Memory abstraction

static void *memory_base_malloc_reserve(void *ctx, size_t size, size_t alignment)
{
    (void)ctx;

    if (NEVER(size == 0))
        return NULL;
    if (NEVER(alignment == 0 || alignment > 256))
        return NULL;
    if (NEVER(!IS_POWER_OF_2(alignment)))
        return NULL;

    // `size + alignment` must not wrap: a tiny block would be handed out for a
    // huge request.
    if (size > SIZE_MAX - alignment)
        return NULL;

    // Out-of-memory is a runtime condition the caller handles, not a bug.
    void *p = malloc(size + alignment);
    if (p == NULL)
        return NULL;

    void *p_aligned = ADDR_ALIGN(p, alignment);
    if (p == p_aligned) {
        p_aligned = (U8*)p_aligned + alignment;
    }
    ASSERT(INT_FROM_PTR(p_aligned) > INT_FROM_PTR(p));

    size_t alignment_offset = (size_t)(INT_FROM_PTR(p_aligned) - INT_FROM_PTR(p));
    ASSERT(alignment_offset >= 1 && alignment_offset <= 256);

    ((U8*)p_aligned)[-1] = (U8)(alignment_offset - 1);

    return p_aligned;
}

static MemoryBaseResult memory_base_malloc_commit(void *ctx, void *ptr, size_t size)
{
    (void)ctx;
    (void)ptr;
    (void)size;
    return MEMORY_BASE_OK;
}

static MemoryBaseResult memory_base_malloc_release(void *ctx, void *ptr, size_t size)
{
    (void)ctx;
    (void)size;   // the size is not needed to give a malloc block back
    if (ptr == NULL)
        return MEMORY_BASE_ERR;
    U8 *p = DECLTYPE_CAST(p) ptr;
    free(p - (p[-1] + 1));
    return MEMORY_BASE_OK;
}

MemoryBase memory_base_from_malloc(void)
{
    MemoryBase memory;
    memset(&memory, 0, sizeof(memory));
    memory.mem_reserve = memory_base_malloc_reserve;
    memory.mem_commit = memory_base_malloc_commit;
    memory.mem_release = memory_base_malloc_release;
    return memory;
}

static void *allocator_malloc_alloc(void *ctx, size_t size, size_t alignment)
{
    (void)ctx;
    return memory_base_malloc_reserve(NULL, size, alignment);
}


static void allocator_malloc_free(void *ctx, void *ptr, size_t size)
{
    // Like free(NULL), freeing NULL is a no-op.
    if (ptr == NULL)
        return;
    MemoryBaseResult rc = memory_base_malloc_release(ctx, ptr, size);
    ASSERT(rc == MEMORY_BASE_OK);
    (void)rc;
}

static void *allocator_malloc_realloc(void *ctx, void *oldptr, size_t oldsize, size_t newsize, size_t alignment)
{
    void *newptr = allocator_malloc_alloc(ctx, newsize, alignment);
    if (newptr == NULL)
        return NULL;    // `oldptr` stays valid, like realloc()
    if (oldptr != NULL) {
        memcpy(newptr, oldptr, MIN(oldsize, newsize));
        allocator_malloc_free(ctx, oldptr, oldsize);
    }
    return newptr;
}

Allocator allocator_from_malloc(void)
{
    Allocator allocator;
    memset(&allocator, 0, sizeof(allocator));
    allocator.alloc = allocator_malloc_alloc;
    allocator.free = allocator_malloc_free;
    allocator.realloc = allocator_malloc_realloc;
    return allocator;
}



////////////////////////////////////////////////////////////////////////////////
// Section: Arena memory allocator implementation

struct Arena {
    Arena *current, *prev;

    MemoryBase memory;
    unsigned flags;
    size_t reserve, commit;

    // State of the arena
    size_t pos, pos_base, reserved, commited;
};

#define ARENA_SIZE_ALIGNMENT    KB(4)
#define ARENA_INITIAL_POS       128
#define ARENA_ALIGNMENT         128

STATIC_ASSERT((sizeof(Arena) <= ARENA_INITIAL_POS), validate_arena_header_size);

Arena *arena_new(MemoryBase memory, size_t reserve, size_t commit, unsigned flags)
{
    if (NEVER(commit == 0))
        return NULL;
    if (NEVER(reserve < commit))
        return NULL;

    // Align both `reserve` and `commit` parameters by a power of 2 constant value.
    // This approach will simplify the logic for commiting memory pages and is less
    // error prone. As a result, the `commit` paramenter is divisible by `reserve`.
    // So we can divied the arena's buffer to blocks with `commit` size each.
    // Rounding up must not wrap around (reserve close to SIZE_MAX).
    if (reserve > SIZE_MAX - (ARENA_SIZE_ALIGNMENT - 1))
        return NULL;
    reserve = ALIGN_UP(reserve, ARENA_SIZE_ALIGNMENT);
    commit = ALIGN_UP(commit, ARENA_SIZE_ALIGNMENT);

    // Failing to reserve/commit memory is a runtime condition, not a bug.
    Arena *a = DECLTYPE_CAST(a) MEMORY_BASE_RESERVE(memory, reserve, ARENA_ALIGNMENT);
    if (a == NULL)
        return NULL;

    int rc = MEMORY_BASE_COMMIT(memory, a, commit);
    if (rc == MEMORY_BASE_ERR) {
        rc = MEMORY_BASE_RELEASE(memory, a, reserve);
        (void)ALWAYS(rc == MEMORY_BASE_OK);
        return NULL;
    }

    a->memory = memory;
    a->flags = flags;
    a->reserve = reserve;
    a->reserved = reserve;
    a->commit = commit;
    a->commited = commit;
    a->pos_base = 0;
    a->pos = ARENA_INITIAL_POS;
    a->prev = NULL;
    a->current = a;

    return a;
}

Arena *arena_new_default(MemoryBase memory)
{
    return arena_new(memory, ARENA_DEFAULT_RESERVE, ARENA_DEFAULT_COMMIT, ARENA_FLAG_NONE);
}

// Compute where an allocation would start inside `chunk`. Alignment applies to
// the final *address*: a chunk is only ARENA_ALIGNMENT-aligned, so aligning the
// offset alone would break any request with a stronger alignment.
// Returns FALSE if it does not fit into the chunk.
static int arena_chunk_fit(const Arena *chunk, size_t size, size_t alignment, size_t *pos_pre)
{
    uintptr_t base = INT_FROM_PTR(chunk);
    uintptr_t cursor = base + chunk->pos;
    if (alignment - 1 > UINTPTR_MAX - cursor)
        return FALSE;
    size_t pre = (size_t)(ALIGN_UP(cursor, alignment) - base);
    if (pre > chunk->reserved || size > chunk->reserved - pre)
        return FALSE;
    *pos_pre = pre;
    return TRUE;
}

void *arena_alloc_aligned(Arena *arena, size_t size, size_t alignment)
{
    ASSERT(arena);
    if (NEVER(alignment == 0))
        return NULL;
    if (NEVER(!IS_POWER_OF_2(alignment)))
        return NULL;

    if (size == 0 || size > (arena->reserved - ARENA_INITIAL_POS))
        return NULL;

    Arena *current = arena->current;
    size_t pos_pre;

    if (!arena_chunk_fit(current, size, alignment, &pos_pre)) {
        if (current->flags & ARENA_FLAG_FIXED)
            return NULL;

        Arena *new_arena = DECLTYPE_CAST(new_arena) arena_new(current->memory, current->reserve, current->commit, current->flags);
        if (new_arena == NULL)
            return NULL;

        // An over-aligned request may not fit even into an empty chunk. Do not
        // keep the chunk around, or hand out memory outside of it.
        if (!arena_chunk_fit(new_arena, size, alignment, &pos_pre)) {
            MemoryBaseResult rc = MEMORY_BASE_RELEASE(new_arena->memory, new_arena, new_arena->reserved);
            (void)ALWAYS(rc == MEMORY_BASE_OK);
            return NULL;
        }

        new_arena->pos_base = current->pos_base + current->reserved;
        new_arena->prev = current;
        arena->current = new_arena;
        current = new_arena;
    }

    size_t pos_past = pos_pre + size;
    ASSERT(pos_past <= current->reserved);

    // Commit new pages as needed
    if (pos_past > current->commited) {
        size_t old_commited = current->commited;
        size_t new_commited = old_commited;
        while (new_commited < pos_past) {
            new_commited += current->commit;
        }
        // The last block may be partial: never commit beyond the reservation.
        if (new_commited > current->reserved)
            new_commited = current->reserved;
        int rc = MEMORY_BASE_COMMIT(current->memory, (U8*)current + old_commited, new_commited - old_commited);
        if (rc == MEMORY_BASE_ERR)
            return NULL;
        current->commited = new_commited;
    }

    current->pos = pos_past;
    return ((U8*)current + pos_pre);
}

size_t arena_pos(const Arena *arena)
{
    ASSERT(arena);
    Arena *current = arena->current;
    return (current->pos_base + current->pos);
}

int arena_is_empty(const Arena *arena)
{
    ASSERT(arena);
    const Arena *current = arena->current;
    return current->prev == NULL && current->pos == ARENA_INITIAL_POS;
}

// Positions are global: chunk N covers [pos_base, pos_base + reserved). A
// position that falls into a chunk header or into the unused tail of a chunk
// is clamped to the nearest valid cursor; the cursor never moves forward.
void arena_pop_to(Arena *arena, size_t pos)
{
    ASSERT(arena);
    Arena *current = arena->current, *prev;

    pos = (pos > ARENA_INITIAL_POS) ? pos : ARENA_INITIAL_POS;
    while (current->prev != NULL && current->pos_base >= pos) {
        prev = current->prev;
        MemoryBaseResult rc = MEMORY_BASE_RELEASE(current->memory, current, current->reserved);
        ASSERT(rc == MEMORY_BASE_OK);
        (void)rc;
        current = prev;
    }

    arena->current = current;
    size_t new_pos = pos - current->pos_base;
    if (new_pos < ARENA_INITIAL_POS)
        new_pos = ARENA_INITIAL_POS;
    if (new_pos < current->pos)
        current->pos = new_pos;
}

// Pop `offset` positions off the arena. Popping more than is there empties it.
void arena_pop(Arena *arena, size_t offset)
{
    ASSERT(arena);
    size_t curr_pos = arena_pos(arena);
    arena_pop_to(arena, (offset <= curr_pos) ? (curr_pos - offset) : 0);
}

void arena_reset(Arena *arena)
{
    arena_pop_to(arena, 0);
}

void arena_destroy(Arena *arena)
{
    ASSERT(arena);
    Arena *current, *prev;
    current = arena->current;
    while (current) {
        prev = current->prev;
        MemoryBaseResult rc = MEMORY_BASE_RELEASE(current->memory, current, current->reserved);
        ASSERT(rc == MEMORY_BASE_OK);
        (void)rc;
        current = prev;
    }
}


ArenaFrame arena_frame_begin(Arena *arena)
{
    ASSERT(arena);
    return (ArenaFrame) {
        arena, arena_pos(arena)
    };
}

void arena_frame_end(ArenaFrame frame)
{
    arena_pop_to(frame.arena, frame.pos);
}


char *arena_strndup(Arena *arena, const char *s, size_t size)
{
    ASSERT(arena);
    if (NEVER(s == NULL))
        return NULL;
    // Like strndup(): copy at most `size` bytes and stop at the first NUL, so
    // `s` is never read past its terminator.
    const void *nul = memchr(s, 0, size);
    size_t len = (nul != NULL) ? (size_t)((const char*)nul - s) : size;
    char *buf = (char*)arena_alloc(arena, len + 1);
    if (buf == NULL)
        return NULL;
    memcpy(buf, s, len);
    buf[len] = 0;
    return buf;
}

char *arena_strdup(Arena *arena, const char *s)
{
    if (s == NULL)
        return NULL;
    return arena_strndup(arena, s, strlen(s));
}


struct ArenaFreelistNode {
    ArenaFreelistNode *next;
};

void arena_freelist_init(ArenaFreelist *list, Arena *arena, size_t size)
{
    ASSERT(list);
    ASSERT(arena);
    if (size < sizeof(ArenaFreelistNode))
        size = sizeof(ArenaFreelistNode);
    list->arena = arena;
    list->list = NULL;
    list->size = size;
}

void *arena_freelist_get(ArenaFreelist *list)
{
    ASSERT(list);
    ArenaFreelistNode *c;
    if (!list->list)
        return arena_alloc(list->arena, list->size);
    c = list->list;
    list->list = c->next;
    return c;
}

void arena_freelist_put(ArenaFreelist *list, void *v)
{
    ASSERT(list);
    ASSERT(v);
    ArenaFreelistNode *c = (ArenaFreelistNode*)v;
    c->next = list->list;
    list->list = c;
}


static void *allocator_arena_alloc(void *ctx, size_t size, size_t alignment)
{
    Arena *arena = (Arena*)ctx;
    return arena_alloc_aligned(arena, size, alignment);
}

static void allocator_arena_free(void *ctx, void *ptr, size_t size)
{
    (void)ctx;
    (void)ptr;
    (void)size;
}

static void *allocator_arena_realloc(void *ctx, void *oldptr, size_t oldsize, size_t newsize, size_t alignment)
{
    if (NEVER(newsize == 0))
        return NULL;
    if (NEVER(!IS_POWER_OF_2(alignment)))
        return NULL;
    void *newptr = allocator_arena_alloc(ctx, newsize, alignment);
    if (newptr == NULL)
        return NULL;    // arena exhausted: runtime condition
    if (oldptr != NULL)
        memcpy(newptr, oldptr, MIN(oldsize, newsize));
    return newptr;
}

Allocator allocator_from_arena(Arena *arena)
{
    ASSERT(arena);
    Allocator allocator;
    memset(&allocator, 0, sizeof(allocator));
    allocator.alloc = allocator_arena_alloc;
    allocator.free = allocator_arena_free;
    allocator.realloc = allocator_arena_realloc;
    allocator.ctx = arena;
    return allocator;
}



////////////////////////////////////////////////////////////////////////////////
// Section: Memory/String view
// Desc: Memory view is an immutable pointer to a region of memory

char *string_view_to_cstr(Allocator allocator, StringView sv)
{
    if (sv.len == SIZE_MAX)
        return NULL;
    if (sv.len > 0 && sv.data == NULL)
        return NULL;
    char *cstr = DECLTYPE_CAST(cstr) ALLOCATOR_ALLOC(allocator, sv.len + 1);
    if (!cstr)
        return NULL;
    // memcpy, not strncpy: a view may contain embedded NUL bytes.
    if (sv.len > 0)
        memcpy(cstr, sv.data, sv.len);
    cstr[sv.len] = 0;
    return cstr;
}



////////////////////////////////////////////////////////////////////////////////
// Section: String builder

// Make room for `requested_size` more bytes. Returns TRUE on success, FALSE if
// the size overflows or the allocator is out of memory (builder is untouched).
static int string_builder_grow_if_needed(StringBuilder *sb, size_t requested_size)
{
    ASSERT(sb);
    if ((sb->capacity - sb->len) < requested_size) {
        if (requested_size > SIZE_MAX - sb->len)
            return FALSE;
        size_t required = sb->len + requested_size;
        size_t new_capacity = (sb->capacity > 0) ? sb->capacity : 64;
        size_t old_capacity = sb->capacity;
        void *old_buffer = sb->data;

        while (new_capacity < required) {
            if (new_capacity > SIZE_MAX / 2) {
                new_capacity = required;    // cannot double any further
                break;
            }
            new_capacity *= 2;
        }

        // `old_buffer` may be NULL (zero-initialised builder): realloc acts as alloc.
        void *new_buffer = ALLOCATOR_REALLOC(sb->allocator, old_buffer, old_capacity, new_capacity);
        if (new_buffer == NULL)
            return FALSE;

        sb->data = DECLTYPE_CAST(sb->data) new_buffer;
        sb->capacity = new_capacity;
    }
    return TRUE;
}

int string_builder_init(StringBuilder *sb, Allocator allocator, size_t capacity)
{
    ASSERT(sb);
    memset(sb, 0, sizeof(*sb));
    sb->allocator = allocator;
    sb->capacity = (capacity > 0) ? capacity : 64;
    sb->len = 0;
    sb->data = DECLTYPE_CAST(sb->data) ALLOCATOR_ALLOC(sb->allocator, sb->capacity);
    if (sb->data == NULL) {
        sb->capacity = 0;
        return 1;
    }
    return 0;
}

char *string_builder_to_cstr_nocopy(StringBuilder *sb)
{
    ASSERT(sb);
    // The terminator lives at `data[len]` and is not part of the content, so
    // `len` is unchanged. Capacity must cover `len + 1` before it is written.
    if (string_builder_grow_if_needed(sb, 1) == FALSE)
        return NULL;
    sb->data[sb->len] = '\0';
    return sb->data;
}

char *string_builder_to_cstr_copy(StringBuilder *sb, Allocator allocator)
{
    ASSERT(sb);
    if (sb->len == SIZE_MAX)
        return NULL;
    size_t buf_len = sb->len + 1;
    char *buf = DECLTYPE_CAST(buf) ALLOCATOR_ALLOC(allocator, buf_len);
    if (buf == NULL)
        return NULL;
    if (sb->len > 0)
        memcpy(buf, sb->data, sb->len);
    buf[sb->len] = '\0';
    return buf;
}

size_t string_builder_append(StringBuilder *sb, const char *str, size_t size)
{
    ASSERT(sb);
    ASSERT(str || size == 0);
    if (size == 0)
        return 0;
    if (string_builder_grow_if_needed(sb, size) == FALSE)
        return 0;
    memcpy(&(sb->data[sb->len]), str, size);
    sb->len += size;
    return size;
}

size_t string_builder_appends(StringBuilder *sb, const char *str)
{
    if (str == NULL)
        return 0;
    return string_builder_append(sb, str, strlen(str));
}

size_t string_builder_appendf(StringBuilder *sb, const char *fmt, ...)
{
    ASSERT(sb);

    va_list ap;
    int required_size, printed;

    va_start(ap, fmt);
    required_size = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (required_size < 0)      // encoding error
        return 0;

    // +1 for the terminator vsnprintf always writes.
    if (string_builder_grow_if_needed(sb, (size_t)required_size + 1) == FALSE)
        return 0;

    va_start(ap, fmt);
    printed = vsnprintf(&(sb->data[sb->len]), (size_t)required_size + 1, fmt, ap);
    va_end(ap);
    if (printed < 0)
        return 0;
    sb->len += (size_t)printed;

    return (size_t)printed;
}

void string_builder_destroy(StringBuilder *sb)
{
    ALLOCATOR_FREE(sb->allocator, sb->data, sb->capacity);
}



C_LINKAGE_END
