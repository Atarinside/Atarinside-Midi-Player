/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - memoire des morceaux (voir mem.h) */
#include <mint/osbind.h>
#include "mem.h"

static char *pool;
static unsigned long pool_size, pool_used;

int mem_pool(unsigned long size)
{
    long p = (long)Malloc(size);
    if (p <= 0) return -1;
    pool = (char *)p;
    pool_size = size;
    pool_used = 0;
    return 0;
}

unsigned long mem_pool_size(void) { return pool_size; }

void mem_reset(void) { pool_used = 0; }

void *mem_get(unsigned long size)
{
    long p;
    size = (size + 3) & ~3UL;
    if (pool) {
        if (size > pool_size - pool_used) return 0;
        p = (long)(pool + pool_used);
        pool_used += size;
        return (void *)p;
    }
    p = (long)Mxalloc(size, 3);             /* TT-RAM acceptee : le MIDI n'utilise pas le DMA */
    if (p == -32L) p = (long)Malloc(size);  /* TOS 1.x : Mxalloc inconnu */
    return p > 0 ? (void *)p : 0;
}

void mem_put(void *p)
{
    if (!pool && p) Mfree(p);
}
