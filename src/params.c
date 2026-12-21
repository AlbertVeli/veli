// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "params.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void veli_params_defaults(veli_params *p)
{
#define X(name, def, low, high, desc) p->name = def;
    VELI_PARAM_LIST(X)
#undef X
}

static bool in_range(float value, float low, float high)
{
    return isfinite(value) && low <= value && value <= high;
}

bool veli_params_valid(const veli_params *p)
{
#define X(name, def, low, high, desc)                                         \
    if (!in_range(p->name, low, high)) {                                      \
        return false;                                                         \
    }
    VELI_PARAM_LIST(X)
#undef X
    return truncf(p->substeps) == p->substeps &&
           p->fork_lower <= p->fork_upper && p->shock_lower <= p->shock_upper;
}

bool veli_params_set_number(veli_params *p, const char *key, float v)
{
#define X(name, def, low, high, desc)                                         \
    if (strcmp(key, #name) == 0 && in_range(v, low, high) &&                  \
        (strcmp(key, "substeps") != 0 || truncf(v) == v)) {                   \
        p->name = v;                                                          \
        return true;                                                          \
    }
    VELI_PARAM_LIST(X)
#undef X
    return false;
}

bool veli_params_set(veli_params *p, const char *key, const char *value)
{
    char *end;
    errno = 0;
    float v = strtof(value, &end);
    if (end == value || *end != '\0' || errno != 0) {
        return false;
    }
    return veli_params_set_number(p, key, v);
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) {
        s++;
    }
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) {
        *--e = '\0';
    }
    return s;
}

bool veli_params_load(veli_params *p, const char *path, char *err,
                      size_t err_size)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, err_size, "%s: %s", path, strerror(errno));
        return false;
    }
    veli_params candidate = *p;
    char line[256];
    for (int n = 1; ; n++) {
        size_t length = 0;
        int ch;
        while ((ch = fgetc(f)) != EOF && ch != '\n') {
            if (ch == 0 || length == sizeof line - 1) {
                snprintf(err, err_size, "%s:%d: %s", path, n,
                         ch == 0 ? "unexpected NUL" : "line too long");
                fclose(f);
                return false;
            }
            line[length++] = (char)ch;
        }
        if (ch == EOF && (length == 0 || ferror(f))) {
            break;
        }
        line[length] = '\0';
        char *hash = strchr(line, '#');
        if (hash) {
            *hash = '\0';
        }
        char *s = trim(line);
        if (*s == '\0') {
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq) {
            snprintf(err, err_size, "%s:%d: expected key = value", path, n);
            fclose(f);
            return false;
        }
        *eq = '\0';
        char *key = trim(s);
        char *value = trim(eq + 1);
        if (!veli_params_set(&candidate, key, value)) {
            snprintf(err, err_size, "%s:%d: bad key or value '%s'", path, n,
                     key);
            fclose(f);
            return false;
        }
    }
    bool failed = ferror(f);
    fclose(f);
    if (failed || !veli_params_valid(&candidate)) {
        snprintf(err, err_size, "%s: %s", path,
                 failed ? "read error" : "invalid physics parameters or suspension limits");
        return false;
    }
    *p = candidate;
    return true;
}
