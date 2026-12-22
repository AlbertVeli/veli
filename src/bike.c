// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "bike.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef VELI_CJSON_SUBDIR
#include <cjson/cJSON.h>
#else
#include <cJSON.h>
#endif

typedef struct bike_key {
    const char *section, *key, *param;
} bike_key;

static const bike_key bike_keys[] = {
    {"fork", "hertz", "fork_hertz"},
    {"fork", "damping", "fork_damping"},
    {"fork", "lower", "fork_lower"},
    {"fork", "upper", "fork_upper"},
    {"shock", "hertz", "shock_hertz"},
    {"shock", "damping", "shock_damping"},
    {"shock", "lower", "shock_lower"},
    {"shock", "upper", "shock_upper"},
    {"brakes", "front", "brake_torque_front"},
    {"brakes", "rear", "brake_torque_rear"},
    {"balance", "angle", "catch_angle"},
    {"balance", "stiffness", "catch_stiffness"},
    {"balance", "damping", "catch_damping"},
    {"balance", "max_torque", "catch_max_torque"},
    {"engine", "speed", "motor_speed"},
    {"engine", "torque", "motor_torque"},
    {"engine", "tank_seconds", "tank_seconds"},
};

static const bike_key *find_key(const char *section, const char *key)
{
    for (size_t i = 0; i < sizeof bike_keys / sizeof *bike_keys; i++) {
        if (strcmp(bike_keys[i].section, section) == 0 &&
            strcmp(bike_keys[i].key, key) == 0) {
            return &bike_keys[i];
        }
    }
    return NULL;
}

static bool is_section(const char *name)
{
    for (size_t i = 0; i < sizeof bike_keys / sizeof *bike_keys; i++) {
        if (strcmp(bike_keys[i].section, name) == 0) {
            return true;
        }
    }
    return false;
}

static char *read_file(const char *path, size_t *size, char *err, size_t err_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        snprintf(err, err_size, "%s: %s", path, strerror(errno));
        return NULL;
    }
    enum { LIMIT = 1 << 16 };
    char *data = malloc(LIMIT + 1);
    if (!data) {
        fclose(file);
        snprintf(err, err_size, "out of memory loading bike");
        return NULL;
    }
    *size = fread(data, 1, LIMIT + 1, file);
    bool failed = ferror(file);
    fclose(file);
    if (failed || *size > LIMIT) {
        snprintf(err, err_size, "%s: %s", path,
                 failed ? "read error" : "bike file exceeds 64 KiB");
        free(data);
        return NULL;
    }
    data[*size] = 0;
    return data;
}

// Returns an error message, or NULL on success.
static const char *apply(veli_params *p, const cJSON *root, char *msg, size_t msg_size)
{
    if (!cJSON_IsObject(root)) {
        return "bike must be a JSON object";
    }
    for (const cJSON *item = root->child; item; item = item->next) {
        if (strcmp(item->string, "name") == 0) {
            if (!cJSON_IsString(item)) {
                return "name must be a string";
            }
            continue;
        }
        if (!is_section(item->string) || !cJSON_IsObject(item)) {
            snprintf(msg, msg_size, "unknown or invalid section '%s'", item->string);
            return msg;
        }
        for (const cJSON *setting = item->child; setting; setting = setting->next) {
            const bike_key *k = find_key(item->string, setting->string);
            if (!k || !cJSON_IsNumber(setting) ||
                !veli_params_set_number(p, k->param, (float)setting->valuedouble)) {
                snprintf(msg, msg_size, "bad key or value '%s.%s'", item->string,
                         setting->string);
                return msg;
            }
        }
    }
    return veli_params_valid(p) ? NULL : "invalid bike settings or suspension limits";
}

bool veli_bike_load(veli_params *p, const char *path, char *err, size_t err_size)
{
    size_t size;
    char *data = read_file(path, &size, err, err_size);
    if (!data) {
        return false;
    }
    char msg[200];
    const char *error = NULL;
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(data, size + 1, &end, true);
    if (!root || end != data + size) {
        error = "invalid JSON";
    } else {
        veli_params candidate = *p;
        error = apply(&candidate, root, msg, sizeof msg);
        if (!error) {
            *p = candidate;
        }
    }
    cJSON_Delete(root);
    free(data);
    if (error) {
        snprintf(err, err_size, "%s: %s", path, error);
    }
    return !error;
}
