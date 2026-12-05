#pragma once
/*
 * libogc has no memory mapping.  Upstream's core/src/dev/state.c maps a
 * save state file when it can and reads it into memory when that fails (as
 * on Windows), so this mmap always fails and it takes the read path.
 */
#include <stddef.h>
#include <sys/types.h>

#define PROT_READ   0x1
#define PROT_WRITE  0x2
#define MAP_PRIVATE 0x02
#define MAP_SHARED  0x01
#define MAP_FAILED  ((void *)-1)

static inline void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
    (void)addr; (void)len; (void)prot; (void)flags; (void)fd; (void)off;
    return MAP_FAILED;
}

static inline int munmap(void *addr, size_t len)
{
    (void)addr; (void)len;
    return -1;
}
