/* Minimal libc stubs for wolfCrypt on bare-metal LiteX */

typedef __SIZE_TYPE__ size_t_;

int memcmp(const void *a, const void *b, size_t_ n)
{
    const unsigned char *p = (const unsigned char *)a;
    const unsigned char *q = (const unsigned char *)b;
    while (n--) {
        if (*p != *q)
            return (int)*p - (int)*q;
        p++; q++;
    }
    return 0;
}

/* Simple arena allocator: 128 KB, frees roll back only if LIFO.
 * Enough for a demo where ML-KEM allocates and frees temporaries. */
#define HEAP_SIZE (128 * 1024)
typedef struct { unsigned int size; unsigned int pad[3]; } hdr_t;   /* 16 bytes */
static unsigned char heap[HEAP_SIZE] __attribute__((aligned(16)));
static unsigned int heap_top = 0;

void *malloc(size_t_ n)
{
    hdr_t *h;
    n = (n + 15u) & ~15u;
    if (heap_top + sizeof(hdr_t) + n > HEAP_SIZE)
        return 0;
    h = (hdr_t *)(heap + heap_top);
    h->size = (unsigned int)n;
    heap_top += (unsigned int)(sizeof(hdr_t) + n);
    return (void *)(h + 1);
}

void free(void *p)
{
    hdr_t *h;
    if (!p) return;
    h = (hdr_t *)p - 1;
    if ((unsigned char *)(h + 1) + h->size == heap + heap_top)
        heap_top = (unsigned int)((unsigned char *)h - heap);
}
