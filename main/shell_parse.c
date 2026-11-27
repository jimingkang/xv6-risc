#include "shell_parse.h"
static int ascii_space(unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
#include <stdio.h>
#include <string.h>

int shell_split(char *line, char **argv, int capacity)
{
    char *read = line, *write = line;
    int argc = 0;
    while (*read) {
        while (ascii_space((unsigned char)*read)) ++read;
        if (!*read) break;
        if (argc == capacity) return -1;
        argv[argc++] = write;
        char quote = 0;
        while (*read && (quote || !ascii_space((unsigned char)*read))) {
            char c = *read++;
            if (c == '\\' && quote != '\'') {
                if (!*read) return -1;
                *write++ = *read++;
            } else if (quote && c == quote) {
                quote = 0;
            } else if (!quote && (c == '\'' || c == '"')) {
                quote = c;
            } else {
                *write++ = c;
            }
        }
        if (quote) return -1;
        // Advance past whitespace before terminating: read and write can be equal.
        while (ascii_space((unsigned char)*read)) ++read;
        *write++ = 0;
    }
    return argc;
}

int shell_path(const char *cwd, const char *input, char *out, unsigned capacity)
{
    char joined[256];
    int len = input[0] == '/' ? snprintf(joined, sizeof(joined), "%s", input)
                             : snprintf(joined, sizeof(joined), "%s/%s", cwd, input);
    if (len < 0 || len >= (int)sizeof(joined) || capacity < 2) return -1;
    unsigned used = 1;
    out[0] = '/'; out[1] = 0;
    char *p = joined;
    while (*p) {
        while (*p == '/') ++p;
        char *start = p;
        while (*p && *p != '/') ++p;
        unsigned n = p - start;
        if (!n || (n == 1 && start[0] == '.')) continue;
        if (n == 2 && start[0] == '.' && start[1] == '.') {
            while (used > 1 && out[used - 1] != '/') --used;
            if (used > 1) --used;
            out[used] = 0;
            continue;
        }
        if (n > 14 || used + (used > 1) + n >= capacity) return -1;
        if (used > 1) out[used++] = '/';
        memcpy(out + used, start, n); used += n; out[used] = 0;
    }
    return 0;
}
