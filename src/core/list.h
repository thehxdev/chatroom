#ifndef LIST_H
#define LIST_H

// Generic double linked-list implementation. Also can be used as queue.

#define list_init(list) \
    do { \
        (list)->prev = (list); \
        (list)->next = (list); \
    } while (0)

#define list_is_empty(list)    ((list) == (list)->prev)

#define list_insert_head(list, node) \
    do { \
        (node)->next = (list)->next; \
        (node)->next->prev = node; \
        (node)->prev = list; \
        (list)->next = (node); \
    } while (0)

#define list_insert_after  list_insert_head

#define list_insert_tail(list, node) \
    do { \
        (node)->prev = (list)->prev; \
        (node)->prev->next = (node); \
        (node)->next = (list); \
        (list)->prev = (node); \
    } while (0)

#define list_insert_before  list_insert_tail

#define list_head(list)        (list)->next
#define list_last(list)        (list)->prev
#define list_sentinel(list)    (list)

#define list_next(node)    (node)->next
#define list_prev(node)    (node)->prev

#define list_remove(node) \
    do { \
        (node)->next->prev = (node)->prev; \
        (node)->prev->next = (node)->next; \
        (node)->next = NULL; \
        (node)->prev = NULL; \
    } while (0)

#define list_data(list, type, field) \
    (type*)(((unsigned char*)(list)) - offsetof(type, field))


#define queue_init          list_init
#define queue_is_empty      list_is_empty
#define queue_insert_head   list_insert_head
#define queue_insert_after  list_insert_after
#define queue_insert_tail   list_insert_tail
#define queue_insert_before list_insert_before
#define queue_head          list_head
#define queue_last          list_last
#define queue_sentinel      list_sentinel
#define queue_next          list_next
#define queue_prev          list_prev
#define queue_remove        list_remove
#define queue_data          list_data

#endif // _LIST_H_
