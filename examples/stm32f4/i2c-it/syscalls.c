#include <stdint.h>

void _init(void) {}
void _fini(void) {}

int _lseek(int fd, int offset, int whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    return -1;
}

int _read(int fd, void *buf, unsigned int n)
{
    (void)fd;
    (void)buf;
    (void)n;
    return -1;
}

int _write(int fd, const void *buf, unsigned int n)
{
    (void)fd;
    (void)buf;
    return (int)n;
}

void *_sbrk(int incr)
{
    (void)incr;
    return (void *)-1;
}
