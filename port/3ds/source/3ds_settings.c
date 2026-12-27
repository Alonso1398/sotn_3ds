// SPDX-License-Identifier: AGPL-3.0-or-later
// Persistent 3DS-local settings stored in sotn3ds.cfg alongside the builder
// metadata (schema/title/disc/features/...). Only the "display_mode" value is
// touched; all other JSON text is preserved byte-for-byte.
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

void Sotn3dsSettingsLoad(void) {
    static char buf[CFG_BUF_SIZE];

    s_display_mode = SOTN3DS_DISPLAY_4_3;
    if (read_cfg(buf, sizeof(buf)) >= 0) {
        s_display_mode = (Sotn3dsDisplayMode)parse_display_mode(buf);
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

static size_t make_minimal_cfg(char* out, size_t out_size, const char* value) {
    int n = snprintf(out, out_size,
                     "{\n"
                     "  \"settings\": {\n"
                     "    \"display_mode\": \"%s\"\n"
                     "  }\n"
                     "}\n",
                     value);
    return n > 0 && (size_t)n < out_size ? (size_t)n : 0;
}

static size_t update_existing_cfg(const char* in, size_t in_len, char* out,
                                  size_t out_size, const char* value) {
    const char* key = strstr(in, "\"display_mode\"");
    const char* p;
    const char* end;
    const char* close;
    const char* trim;
    size_t n;
    size_t value_len = strlen(value);

    if (key) {
        p = strchr(key + strlen("\"display_mode\""), ':');
        if (p) {
            p = strchr(p + 1, '"');
            if (p) {
                end = strchr(p + 1, '"');
                if (end) {
                    size_t prefix = (size_t)(p + 1 - in);
                    size_t suffix = in_len - (size_t)(end - in);
                    if (prefix + value_len + suffix + 1 > out_size) {
                        return 0;
                    }
                    memcpy(out, in, prefix);
                    memcpy(out + prefix, value, value_len);
                    memcpy(out + prefix + value_len, end, suffix);
                    out[prefix + value_len + suffix] = 0;
                    return prefix + value_len + suffix;
                }
            }
        }
    }

    // No display_mode yet: add a top-level "settings" object before the final
    // closing brace of the builder JSON.
    close = NULL;
    for (n = in_len; n > 0; n--) {
        if (in[n - 1] == '}') {
            close = in + n - 1;
            break;
        }
    }
    if (!close) {
        return 0;
    }
    trim = close;
    while (trim > in && (trim[-1] == ' ' || trim[-1] == '\t' ||
                         trim[-1] == '\r' || trim[-1] == '\n')) {
        trim--;
    }
    {
        int comma = trim > in && trim[-1] != '{' && trim[-1] != '[';
        int m = snprintf(out, out_size,
                         "%.*s%s\n  \"settings\": {\n"
                         "    \"display_mode\": \"%s\"\n"
                         "  }\n"
                         "}%s",
                         (int)(trim - in), in, comma ? "," : "", value,
                         close + 1);
        if (m <= 0 || (size_t)m >= out_size) {
            return 0;
        }
        return (size_t)m;
    }
}

void Sotn3dsSettingsSetDisplayMode(Sotn3dsDisplayMode mode) {
    static char in[CFG_BUF_SIZE];
    static char out[CFG_BUF_SIZE];
    const char* value;
    size_t out_len = 0;
    int in_len;

    if (mode != SOTN3DS_DISPLAY_NO_STRETCH && mode != SOTN3DS_DISPLAY_WIDE) {
        mode = SOTN3DS_DISPLAY_4_3;
    }
    if (mode == s_display_mode) {
        return;
    }
    s_display_mode = mode;
    value = Sotn3dsSettingsDisplayModeName(mode);
    in_len = read_cfg(in, sizeof(in));
    if (in_len <= 0) {
        out_len = make_minimal_cfg(out, sizeof(out), value);
    } else {
        out_len = update_existing_cfg(in, (size_t)in_len, out, sizeof(out),
                                      value);
        if (out_len == 0) {
            out_len = make_minimal_cfg(out, sizeof(out), value);
        }
    }
    if (out_len > 0) {
        write_cfg(out, out_len);
    }
}
