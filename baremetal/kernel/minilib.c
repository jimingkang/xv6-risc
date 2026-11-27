#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include "sched.h"

void *memset(void *dst, int value, size_t n)
{ unsigned char *p = dst; while (n--) *p++ = value; return dst; }
void *memcpy(void *dst, const void *src, size_t n)
{ unsigned char *d = dst; const unsigned char *s = src; while (n--) *d++ = *s++; return dst; }
void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst; const unsigned char *s = src;
    if ((uintptr_t)d > (uintptr_t)s) { while (n) { --n; d[n] = s[n]; } }
    else { while (n--) *d++ = *s++; }
    return dst;
}
int memcmp(const void *a, const void *b, size_t n)
{ const unsigned char *x = a, *y = b; for (; n; --n, ++x, ++y) if (*x != *y) return *x - *y; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { ++a; ++b; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n)
{ while (n && *a && *a == *b) { --n; ++a; ++b; } return n ? (unsigned char)*a - (unsigned char)*b : 0; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) {} return r; }
char *strncpy(char *d, const char *s, size_t n)
{ char *r = d; while (n && *s) { *d++ = *s++; --n; } while (n--) *d++ = 0; return r; }

int putchar(int c) { if (c == '\n') xv6_raw_putc('\r'); xv6_raw_putc(c); return c; }
int puts(const char *s) { while (*s) putchar(*s++); putchar('\n'); return 0; }

typedef struct { char *dst; size_t cap, used; int uart; } output;
static void emit(output *out, int c)
{
    if (out->uart) putchar(c);
    else if (out->used + 1 < out->cap) out->dst[out->used] = c;
    out->used++;
}
static uint64_t divmod(uint64_t value, unsigned base, unsigned *rem)
{
    union words { uint64_t value; struct { uint32_t lo, hi; } word; } v = { .value = value }, q = { .value = 0 };
    unsigned carry = 0;
    for (int bit = 0; bit < 64; ++bit) {
        carry = (carry << 1) | (v.word.hi >> 31);
        v.word.hi = (v.word.hi << 1) | (v.word.lo >> 31);
        v.word.lo <<= 1;
        q.word.hi = (q.word.hi << 1) | (q.word.lo >> 31);
        q.word.lo <<= 1;
        if (carry >= base) { carry -= base; q.word.lo |= 1; }
    }
    *rem = carry;
    return q.value;
}
static int format(output *out, const char *fmt, va_list args)
{
    while (*fmt) {
        if (*fmt != '%') { emit(out, *fmt++); continue; }
        ++fmt;
        int left = 0, width = 0, longs = 0;
        char pad = ' ';
        if (*fmt == '-') { left = 1; ++fmt; }
        if (*fmt == '0') { pad = '0'; ++fmt; }
        while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        while (*fmt == 'l') { ++longs; ++fmt; }
        if (*fmt == 'z') { longs = 1; ++fmt; }
        char text[72]; const char *s = text; size_t n = 0;
        char kind = *fmt ? *fmt++ : 0;
        if (kind == 's') { s = va_arg(args, const char *); if (!s) s = "(null)"; n = strlen(s); }
        else if (kind == 'c') { text[n++] = va_arg(args, int); }
        else if (kind == '%') { text[n++] = '%'; }
        else if (kind == 'u' || kind == 'd' || kind == 'x' || kind == 'p') {
            uint64_t value;
            int negative = 0;
            if (kind == 'p') value = (uintptr_t)va_arg(args, void *);
            else if (kind == 'd') {
                int64_t signed_value = longs >= 2 ? va_arg(args, long long) :
                                       longs ? va_arg(args, long) : va_arg(args, int);
                negative = signed_value < 0;
                value = negative ? 0 - (uint64_t)signed_value : (uint64_t)signed_value;
            } else value = longs >= 2 ? va_arg(args, unsigned long long) :
                           longs ? va_arg(args, unsigned long) : va_arg(args, unsigned);
            unsigned base = (kind == 'x' || kind == 'p') ? 16 : 10;
            char digits[64]; unsigned count = 0;
            do { unsigned rem; value = divmod(value, base, &rem); digits[count++] = "0123456789abcdef"[rem]; } while (value);
            if (negative) text[n++] = '-';
            while (count) text[n++] = digits[--count];
        } else { text[n++] = '?'; }
        if (!left) while (width-- > (int)n) emit(out, pad);
        for (size_t i = 0; i < n; ++i) emit(out, s[i]);
        if (left) while (width-- > (int)n) emit(out, ' ');
    }
    if (!out->uart && out->cap) out->dst[out->used < out->cap ? out->used : out->cap - 1] = 0;
    return out->used;
}
int printf(const char *fmt, ...)
{ output out = {.uart = 1}; va_list args; va_start(args, fmt); int n = format(&out, fmt, args); va_end(args); return n; }
int snprintf(char *dst, size_t cap, const char *fmt, ...)
{ output out = {.dst = dst, .cap = cap}; va_list args; va_start(args, fmt); int n = format(&out, fmt, args); va_end(args); return n; }

_Noreturn void panic(const char *message)
{ xv6_irq_save(); printf("\nesp-xv6 panic: %s\n", message); for (;;) {} }
