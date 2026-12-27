/* Just enough of aap's common.h to compile his dis340.c by itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <sys/types.h>

typedef uint64_t u64;
typedef uint32_t u32;
typedef uint8_t u8;
#define nil NULL
#define nelem(a) (sizeof(a) / sizeof((a)[0]))

typedef struct { int fd, id, ready; } FD;
static void closefd(FD *f) { (void)f; }
static void waitfd(FD *f) { (void)f; }
static void nodelay(int fd) { (void)fd; }
