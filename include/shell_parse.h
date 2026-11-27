#pragma once
int shell_split(char *line, char **argv, int capacity);
int shell_path(const char *cwd, const char *input, char *out, unsigned capacity);
