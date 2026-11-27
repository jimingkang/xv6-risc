#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int bm_snprintf(char *, size_t, const char *, ...);
int bm_printf(const char *, ...);
void *bm_memmove(void *, const void *, size_t);
void *bm_memset(void *, int, size_t);
int bm_memcmp(const void *, const void *, size_t);
char *bm_strncpy(char *, const char *, size_t);
static char uart[256];
static unsigned uart_used;
void xv6_raw_putc(int c) { assert(uart_used < sizeof(uart)); uart[uart_used++] = c; }
uint32_t xv6_irq_save(void) { return 0; }

int main(void)
{
    char actual[256], expected[256];
    int a = bm_snprintf(actual, sizeof(actual), "%llu %lld %u %d %x %s %c %%",
                        ULLONG_MAX, LLONG_MIN, UINT_MAX, INT_MIN, 0xdeadbeefu, "test", 'X');
    int b = snprintf(expected, sizeof(expected), "%llu %lld %u %d %x %s %c %%",
                     ULLONG_MAX, LLONG_MIN, UINT_MAX, INT_MIN, 0xdeadbeefu, "test", 'X');
    assert(a == b && !strcmp(actual, expected));
    assert(bm_snprintf(actual, 4, "abcdef") == 6 && !strcmp(actual, "abc"));
    actual[0] = 'Q';
    assert(bm_snprintf(actual, 0, "abcdef") == 6 && actual[0] == 'Q');
    assert(bm_snprintf(actual, 1, "abcdef") == 6 && actual[0] == 0);
    bm_snprintf(actual, sizeof(actual), "%-8s %05u %lu %zu", "x", 42u, 123ul, (size_t)456);
    snprintf(expected, sizeof(expected), "%-8s %05u %lu %zu", "x", 42u, 123ul, (size_t)456);
    assert(!strcmp(actual, expected));
    assert(bm_printf("hello %u\n", 42u) == 9);
    assert(uart_used == 10 && !memcmp(uart, "hello 42\r\n", 10));
    strcpy(actual, "abcdefgh");
    bm_memmove(actual + 2, actual, 6);
    assert(!memcmp(actual, "ababcdef", 8));
    bm_memmove(actual, actual + 2, 6);
    assert(!memcmp(actual, "abcdef", 6));
    bm_memset(actual, 0xa5, sizeof(actual));
    for (unsigned i = 0; i < sizeof(actual); ++i) assert((unsigned char)actual[i] == 0xa5);
    assert(bm_memcmp("a", "b", 1) < 0 && bm_memcmp("a", "a", 1) == 0);
    bm_strncpy(actual, "abc", 8);
    assert(!memcmp(actual, "abc\0\0\0\0\0", 8));
    puts("NATIVE MINILIB TESTS PASSED (ASan + UBSan)");
    return 0;
}
