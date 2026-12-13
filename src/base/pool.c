typedef union PoolNode_u PoolNode;
union PoolNode_u {
    PoolNode *next;
};

typedef struct {
    Arena *arena;
    PoolNode *list;
    size_t size;
} Pool;

#define new_pool(_arena, _size) \
    ((Pool){ .arena = (_arena), .list = NULL, .size = MAX(_size, sizeof(PoolNode)) })

void *pool_get(Pool *self) {
    PoolNode *c;
    if (!self->list)
        return arena_alloc(self->arena, self->size);
    c = self->list;
    self->list = c->next;
    return c;
}

void pool_put(Pool *self, void *v) {
    PoolNode *c = (PoolNode*)v;
    c->next = self->list;
    self->list = c;
}