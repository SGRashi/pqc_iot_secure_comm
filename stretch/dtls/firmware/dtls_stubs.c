/* dtls_stubs.c - bare-metal support code for the DTLS 1.3 firmware (make DTLS=1).
 * Replaces firmware/wolf_stubs.c in that build. Provides:
 *   - memcmp
 *   - malloc / free / calloc / realloc: first-fit free-list heap in main RAM
 *     (the MVP arena allocator is too small and cannot free out of order)
 *   - LowResTimer(): seconds counter wolfSSL needs because of USER_TICKS
 *   - heap_in_use() and seed_rng(): weak fallbacks, a real definition elsewhere wins
 */
#include <generated/csr.h>
#include <generated/mem.h>
#include <generated/soc.h>

typedef __SIZE_TYPE__ stub_size_t;

int memcmp(const void *a, const void *b, stub_size_t n)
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

/* ---------------- heap ---------------- */
#define HEAP_OFFSET 0x01000000u          /* 16 MB into main RAM: the image must be smaller */
#define HEAP_SIZE   0x02000000u          /* 32 MB */
#define HEAP_BASE   ((unsigned char *)(MAIN_RAM_BASE + HEAP_OFFSET))
#ifdef MAIN_RAM_SIZE
#if (HEAP_OFFSET + HEAP_SIZE) > MAIN_RAM_SIZE
#error "DTLS heap does not fit in main RAM"
#endif
#endif

typedef struct blk {
    unsigned int size;                   /* payload bytes */
    unsigned int used;
    struct blk  *next;                   /* next block in address order */
    unsigned int pad;
} blk_t;                                 /* 16 bytes on rv32 */
typedef char blk_size_check[(sizeof(blk_t) == 16) ? 1 : -1];

static blk_t       *first;
static unsigned int in_use;

void *malloc(stub_size_t n)
{
    blk_t *b;

    if (!first) {
        first = (blk_t *)HEAP_BASE;
        first->size = HEAP_SIZE - (unsigned int)sizeof(blk_t);
        first->used = 0;
        first->next = 0;
    }
    if (n == 0) n = 1;
    n = (n + 15u) & ~15u;

    for (b = first; b; b = b->next) {
        if (b->used || b->size < n)
            continue;
        if (b->size >= n + 2 * sizeof(blk_t)) {          /* split */
            blk_t *r = (blk_t *)((unsigned char *)(b + 1) + n);
            r->size = b->size - (unsigned int)n - (unsigned int)sizeof(blk_t);
            r->used = 0;
            r->next = b->next;
            b->size = (unsigned int)n;
            b->next = r;
        }
        b->used = 1;
        in_use += b->size;
        return (void *)(b + 1);
    }
    return 0;
}

void free(void *p)
{
    blk_t *b, *c;

    if (!p) return;
    b = (blk_t *)p - 1;
    if (!b->used) return;                                /* double free: ignore */
    b->used = 0;
    in_use -= b->size;
    /* merge neighbouring free blocks (the list is in address order) */
    for (c = first; c; c = c->next) {
        while (!c->used && c->next && !c->next->used) {
            c->size += (unsigned int)sizeof(blk_t) + c->next->size;
            c->next = c->next->next;
        }
    }
}

void *calloc(stub_size_t n, stub_size_t m)
{
    unsigned char *p;
    stub_size_t total, i;

    if (m && n > 0xFFFFFFFFu / m) return 0;
    total = n * m;
    p = (unsigned char *)malloc(total);
    if (p)
        for (i = 0; i < total; i++) p[i] = 0;
    return p;
}

void *realloc(void *old, stub_size_t n)
{
    unsigned char *np, *op;
    stub_size_t i, keep;

    if (!old) return malloc(n);
    if (n == 0) { free(old); return 0; }
    keep = ((blk_t *)old - 1)->size;
    if (keep >= n) return old;
    np = (unsigned char *)malloc(n);
    if (!np) return 0;
    op = (unsigned char *)old;
    for (i = 0; i < keep; i++) np[i] = op[i];
    free(old);
    return np;
}

__attribute__((weak)) unsigned int heap_in_use(void)
{
    return in_use;
}

/* ---------------- time ---------------- */
#ifndef CONFIG_CLOCK_FREQUENCY
#define CONFIG_CLOCK_FREQUENCY 1000000
#endif

/* wolfSSL (USER_TICKS) wants seconds. timer0 is a free-running down counter that
 * main() starts at 0xFFFFFFFF. */
unsigned int LowResTimer(void)
{
    timer0_update_value_write(1);
    return (0xFFFFFFFFu - timer0_value_read()) / (unsigned int)CONFIG_CLOCK_FREQUENCY;
}

/* Fallback only: if helloc.c / pqc_client.c already define seed_rng(), that one is used. */
__attribute__((weak)) void seed_rng(void)
{
}

/* ---------------- ctype (LiteX libc has none; asn.c name matching needs it) ---------------- */
__attribute__((weak)) int tolower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

__attribute__((weak)) int toupper(int c)
{
    return (c >= 'a' && c <= 'z') ? c - ('a' - 'A') : c;
}
