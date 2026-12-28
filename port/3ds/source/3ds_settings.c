// SPDX-License-Identifier: AGPL-3.0-or-later
// Persistent 3DS-local settings stored in sotn3ds.cfg alongside the builder
// metadata (schema/title/disc/features/...). Only keys inside the top-level
// "settings" object are touched; all other JSON text is preserved byte-for-byte.
#include "3ds_settings.h"

#include <stdio.h>
#include <string.h>

#ifndef SOTN3DS_CFG_PATH
#define SOTN3DS_CFG_PATH "sdmc:/3ds/SOTN3DS/sotn3ds.cfg"
#define SOTN3DS_CFG_TMP_PATH "sdmc:/3ds/SOTN3DS/sotn3ds.cfg.tmp"
#else
#define SOTN3DS_CFG_TMP_PATH SOTN3DS_CFG_PATH ".tmp"
#endif
#define CFG_BUF_SIZE 8192

static Sotn3dsDisplayMode s_display_mode = SOTN3DS_DISPLAY_4_3;
static int s_show_fps;

static int is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

const char* Sotn3dsSettingsDisplayModeName(Sotn3dsDisplayMode mode) {
    if (mode == SOTN3DS_DISPLAY_NO_STRETCH) {
        return "no_stretch";
    }
    if (mode == SOTN3DS_DISPLAY_WIDE) {
        return "wide";
    }
    return "4:3";
}

Sotn3dsDisplayMode Sotn3dsSettingsDisplayMode(void) {
    return s_display_mode;
}

int Sotn3dsSettingsShowFps(void) {
    return s_show_fps;
}

static int read_cfg(char* buf, size_t size) {
    FILE* f;
    size_t n;

    if (size == 0) {
        return -1;
    }
    f = fopen(SOTN3DS_CFG_PATH, "rb");
    if (!f) {
        return -1;
    }
    n = fread(buf, 1, size - 1, f);
    if (!feof(f)) {
        fclose(f);
        return -1; // larger than our buffer: do not risk truncating metadata
    }
    fclose(f);
    buf[n] = 0;
    return (int)n;
}

static const char* find_json_value(const char* start, const char* end,
                                   const char* key_lit, const char** val_end) {
    const char* p = start;
    size_t key_len = strlen(key_lit);

    while (p < end) {
        const char* key = strstr(p, key_lit);
        const char* q;
        const char* e;

        if (!key || key >= end || key + key_len > end) {
            return NULL;
        }
        q = key + key_len;
        while (q < end && is_ws(*q)) {
            q++;
        }
        if (q >= end || *q != ':') {
            p = key + 1;
            continue;
        }
        q++;
        while (q < end && is_ws(*q)) {
            q++;
        }
        if (q >= end) {
            return NULL;
        }
        e = q;
        if (*e == '"') {
            e++;
            while (e < end) {
                if (*e == '\\' && e + 1 < end) {
                    e += 2;
                    continue;
                }
                if (*e == '"') {
                    e++;
                    break;
                }
                e++;
            }
        } else {
            while (e < end && *e != ',' && *e != '}' && *e != ']' &&
                   !is_ws(*e)) {
                e++;
            }
        }
        *val_end = e;
        return q;
    }
    return NULL;
}

static int parse_display_mode(const char* buf) {
    const char* key = strstr(buf, "\"display_mode\"");
    const char* p;
    const char* end;
    size_t n;

    if (!key) {
        return SOTN3DS_DISPLAY_4_3;
    }
    p = strchr(key + strlen("\"display_mode\""), ':');
    if (!p) {
        return SOTN3DS_DISPLAY_4_3;
    }
    p = strchr(p + 1, '"');
    if (!p) {
        return SOTN3DS_DISPLAY_4_3;
    }
    end = strchr(p + 1, '"');
    if (!end) {
        return SOTN3DS_DISPLAY_4_3;
    }
    n = (size_t)(end - (p + 1));
    if (n == strlen("no_stretch") &&
        !strncmp(p + 1, "no_stretch", n)) {
        return SOTN3DS_DISPLAY_NO_STRETCH;
    }
    if (n == strlen("wide") && !strncmp(p + 1, "wide", n)) {
        return SOTN3DS_DISPLAY_WIDE;
    }
    return SOTN3DS_DISPLAY_4_3;
}

static int parse_show_fps(const char* buf) {
    const char* end = NULL;
    const char* p = find_json_value(buf, buf + strlen(buf), "\"show_fps\"",
                                    &end);
    if (!p) {
        return 0;
    }
    return end - p >= 4 && !strncmp(p, "true", 4);
}

void Sotn3dsSettingsLoad(void) {
    static char buf[CFG_BUF_SIZE];

    s_display_mode = SOTN3DS_DISPLAY_4_3;
    s_show_fps = 0;
    if (read_cfg(buf, sizeof(buf)) >= 0) {
        s_display_mode = (Sotn3dsDisplayMode)parse_display_mode(buf);
        s_show_fps = parse_show_fps(buf);
    }
}

static int write_cfg(const char* text, size_t len) {
    FILE* f;
    size_t written;

    f = fopen(SOTN3DS_CFG_TMP_PATH, "wb");
    if (!f) {
        return -1;
    }
    written = fwrite(text, 1, len, f);
    fclose(f);
    if (written != len) {
        remove(SOTN3DS_CFG_TMP_PATH);
        return -1;
    }
    if (rename(SOTN3DS_CFG_TMP_PATH, SOTN3DS_CFG_PATH) != 0) {
        // Some FAT filesystems refuse rename over an existing file. Rewrite
        // the original path directly as a fallback.
        f = fopen(SOTN3DS_CFG_PATH, "wb");
        if (!f) {
            remove(SOTN3DS_CFG_TMP_PATH);
            return -1;
        }
        written = fwrite(text, 1, len, f);
        fclose(f);
        remove(SOTN3DS_CFG_TMP_PATH);
        return written == len ? 0 : -1;
    }
    return 0;
}

// Find the top-level "settings" object range [open, close].
static int find_settings_object(const char* in, size_t len,
                                const char** open_out,
                                const char** close_out) {
    const char* p = in;
    const char* end = in + len;
    const char* key = "\"settings\"";

    while (p < end) {
        const char* k = strstr(p, key);
        const char* q;
        const char* r;
        int depth = 0;
        int in_string = 0;

        if (!k || k >= end) {
            return 0;
        }
        q = k + strlen(key);
        while (q < end && is_ws(*q)) {
            q++;
        }
        if (q >= end || *q != ':') {
            p = k + 1;
            continue;
        }
        q++;
        while (q < end && is_ws(*q)) {
            q++;
        }
        if (q >= end || *q != '{') {
            p = k + 1;
            continue;
        }
        for (r = q; r < end; r++) {
            char c = *r;
            if (in_string) {
                if (c == '\\' && r + 1 < end) {
                    r++;
                    continue;
                }
                if (c == '"') {
                    in_string = 0;
                }
                continue;
            }
            if (c == '"') {
                in_string = 1;
            } else if (c == '{') {
                depth++;
            } else if (c == '}') {
                depth--;
                if (depth == 0) {
                    *open_out = q;
                    *close_out = r;
                    return 1;
                }
            }
        }
        return 0;
    }
    return 0;
}

static int replace_range(char* buf, size_t* len, const char* start,
                         const char* end, const char* repl) {
    static char tmp[CFG_BUF_SIZE];
    size_t p = (size_t)(start - buf);
    size_t e = (size_t)(end - buf);
    size_t rl = strlen(repl);
    size_t suffix = *len - e;
    size_t n;

    if (p + rl + suffix + 1 > sizeof(tmp)) {
        return 0;
    }
    memcpy(tmp, buf, p);
    memcpy(tmp + p, repl, rl);
    memcpy(tmp + p + rl, buf + e, suffix);
    n = p + rl + suffix;
    tmp[n] = 0;
    memcpy(buf, tmp, n + 1);
    *len = n;
    return 1;
}

static int set_settings_key(char* buf, size_t* len, const char* key_lit,
                            const char* value_text) {
    const char* open;
    const char* close;
    const char* val_end = NULL;
    const char* val_start;
    char ins[160];
    const char* last;
    const char* pos;
    size_t pos_off;
    size_t ins_len;
    size_t suffix;
    static char tmp[CFG_BUF_SIZE];

    if (!find_settings_object(buf, *len, &open, &close)) {
        return 0;
    }
    val_start = find_json_value(open + 1, close, key_lit, &val_end);
    if (val_start) {
        return replace_range(buf, len, val_start, val_end, value_text);
    }

    // Missing key: insert before the object's closing brace. Keep any
    // existing trailing whitespace before '}' by inserting after the last
    // non-whitespace character.
    last = close;
    while (last > open + 1 && is_ws(last[-1])) {
        last--;
    }
    if (last > open + 1 && last[-1] != ',') {
        snprintf(ins, sizeof(ins), ",\n    %s: %s%s", key_lit, value_text,
                 last == close ? "\n  " : "");
    } else {
        snprintf(ins, sizeof(ins), "\n    %s: %s%s", key_lit, value_text,
                 last == close ? "\n  " : "");
    }
    ins_len = strlen(ins);
    pos = last;
    pos_off = (size_t)(pos - buf);
    suffix = *len - pos_off;
    if (pos_off + ins_len + suffix + 1 > sizeof(tmp)) {
        return 0;
    }
    memcpy(tmp, buf, pos_off);
    memcpy(tmp + pos_off, ins, ins_len);
    memcpy(tmp + pos_off + ins_len, pos, suffix);
    *len = pos_off + ins_len + suffix;
    tmp[*len] = 0;
    memcpy(buf, tmp, *len + 1);
    return 1;
}

static size_t build_cfg(const char* in, size_t in_len, char* out,
                        size_t out_size, const char* display_value,
                        int show_fps) {
    char quoted[32];
    const char* bool_text = show_fps ? "true" : "false";
    size_t len;
    const char* open;
    const char* close;

    snprintf(quoted, sizeof(quoted), "\"%s\"", display_value);

    if (in_len == 0) {
        int m = snprintf(out, out_size,
                         "{\n"
                         "  \"settings\": {\n"
                         "    \"display_mode\": \"%s\",\n"
                         "    \"show_fps\": %s\n"
                         "  }\n"
                         "}\n",
                         display_value, bool_text);
        return m > 0 && (size_t)m < out_size ? (size_t)m : 0;
    }
    if (in_len >= out_size) {
        return 0;
    }
    memcpy(out, in, in_len);
    out[in_len] = 0;
    len = in_len;

    if (find_settings_object(out, len, &open, &close)) {
        if (!set_settings_key(out, &len, "\"display_mode\"", quoted)) {
            return 0;
        }
        if (!set_settings_key(out, &len, "\"show_fps\"", bool_text)) {
            return 0;
        }
        return len;
    }

    // No settings object yet: add one before the final closing brace of the
    // builder JSON, preserving all existing metadata text.
    {
        const char* end = in + in_len;
        const char* c = NULL;
        const char* trim;
        int comma;
        int m;

        for (const char* p = end; p > in; p--) {
            if (p[-1] == '}') {
                c = p - 1;
                break;
            }
        }
        if (!c) {
            return 0;
        }
        trim = c;
        while (trim > in && is_ws(trim[-1])) {
            trim--;
        }
        comma = trim > in && trim[-1] != '{' && trim[-1] != '[';
        m = snprintf(out, out_size,
                     "%.*s%s\n  \"settings\": {\n"
                     "    \"display_mode\": \"%s\",\n"
                     "    \"show_fps\": %s\n"
                     "  }\n"
                     "}%s",
                     (int)(trim - in), in, comma ? "," : "", display_value,
                     bool_text, c + 1);
        if (m <= 0 || (size_t)m >= out_size) {
            return 0;
        }
        return (size_t)m;
    }
}

static void save_settings(void) {
    static char in[CFG_BUF_SIZE];
    static char out[CFG_BUF_SIZE];
    int in_len = read_cfg(in, sizeof(in));
    size_t out_len;

    if (in_len < 0) {
        in_len = 0;
    }
    out_len = build_cfg(in, (size_t)in_len, out, sizeof(out),
                        Sotn3dsSettingsDisplayModeName(s_display_mode),
                        s_show_fps);
    if (out_len > 0) {
        write_cfg(out, out_len);
    }
}

void Sotn3dsSettingsSetDisplayMode(Sotn3dsDisplayMode mode) {
    if (mode != SOTN3DS_DISPLAY_NO_STRETCH && mode != SOTN3DS_DISPLAY_WIDE) {
        mode = SOTN3DS_DISPLAY_4_3;
    }
    if (mode == s_display_mode) {
        return;
    }
    s_display_mode = mode;
    save_settings();
}

void Sotn3dsSettingsSetShowFps(int enabled) {
    enabled = enabled ? 1 : 0;
    if (enabled == s_show_fps) {
        return;
    }
    s_show_fps = enabled;
    save_settings();
}
