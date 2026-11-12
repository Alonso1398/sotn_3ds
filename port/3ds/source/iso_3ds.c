// SPDX-License-Identifier: AGPL-3.0-or-later
// Minimal ISO9660 reader over a raw PlayStation MODE1/MODE2 2352 Track 1 image.
#include "iso_3ds.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RAW_SECTOR 2352
#define USER_SIZE 2048
#define PVD_LBA 16
#define MAX_ENTRIES 1024
#define MAX_NAME 128
#define MAX_PATH 160
#define MAX_DEPTH 32

typedef struct {
    char path[MAX_PATH];
    unsigned lba;
    unsigned size;
} IsoEntry;

typedef struct {
    unsigned lba;
    unsigned size;
    unsigned char flags;
    unsigned char name_len;
    char name[MAX_NAME];
} IsoRecord;

static FILE* image;
static unsigned sector_size = RAW_SECTOR;
static unsigned user_offset = 24;
static IsoEntry* entries;
static int entry_count;
static int entry_capacity;

static int ci_equal(const char* a, const char* b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int read_user_sector(unsigned lba, unsigned char* out) {
    if (!image) {
        return 0;
    }
    if (fseek(image, (long)lba * sector_size + user_offset, SEEK_SET) != 0) {
        return 0;
    }
    return fread(out, 1, USER_SIZE, image) == USER_SIZE;
}

static int parse_record(
    const unsigned char* data, size_t data_len, unsigned offset,
    IsoRecord* rec) {
    unsigned length = data[offset];
    if (length == 0) {
        return 0;
    }
    if (length < 34 || (size_t)offset + length > data_len) {
        return -1;
    }
    const unsigned char* p = data + offset;
    rec->lba = (unsigned)p[2] | ((unsigned)p[3] << 8) | ((unsigned)p[4] << 16) |
               ((unsigned)p[5] << 24);
    rec->size = (unsigned)p[10] | ((unsigned)p[11] << 8) |
                ((unsigned)p[12] << 16) | ((unsigned)p[13] << 24);
    rec->flags = p[25];
    rec->name_len = p[32];
    unsigned n = rec->name_len;
    if (n >= sizeof(rec->name)) {
        n = sizeof(rec->name) - 1;
    }
    memcpy(rec->name, p + 33, n);
    rec->name[n] = '\0';
    return (int)length;
}

static void add_entry(const char* path, unsigned lba, unsigned size) {
    if (entry_count >= MAX_ENTRIES) {
        return;
    }
    if (entry_count == entry_capacity) {
        int next = entry_capacity ? entry_capacity * 2 : 128;
        IsoEntry* grown = realloc(entries, (size_t)next * sizeof(*entries));
        if (!grown) {
            return;
        }
        entries = grown;
        entry_capacity = next;
    }
    IsoEntry* e = &entries[entry_count++];
    strncpy(e->path, path, sizeof(e->path) - 1);
    e->path[sizeof(e->path) - 1] = '\0';
    e->lba = lba;
    e->size = size;
}

static void walk_directory(const char* prefix, unsigned lba, unsigned size, int depth) {
    if (depth > MAX_DEPTH) {
        return;
    }
    unsigned sectors = (size + USER_SIZE - 1) / USER_SIZE;
    unsigned char* dir = malloc((size_t)sectors * USER_SIZE);
    if (!dir) {
        return;
    }
    for (unsigned i = 0; i < sectors; i++) {
        if (!read_user_sector(lba + i, dir + (size_t)i * USER_SIZE)) {
            free(dir);
            return;
        }
    }

    unsigned offset = 0;
    while (offset < size) {
        IsoRecord rec;
        int length = parse_record(dir, (size_t)sectors * USER_SIZE, offset, &rec);
        if (length == 0) {
            offset = ((offset / USER_SIZE) + 1) * USER_SIZE;
            continue;
        }
        if (length < 0) {
            break;
        }
        offset += (unsigned)length;
        if (rec.name[0] == '\0' || rec.name[0] == '\x01') {
            continue;
        }
        char name[MAX_NAME];
        strncpy(name, rec.name, sizeof(name) - 1);
        name[sizeof(name) - 1] = '\0';
        char* semi = strchr(name, ';');
        if (semi) {
            *semi = '\0';
        }
        size_t n = strlen(name);
        while (n > 0 && name[n - 1] == '.') {
            name[--n] = '\0';
        }
        if (name[0] == '\0') {
            continue;
        }

        char path[MAX_PATH];
        if (prefix[0]) {
            snprintf(path, sizeof(path), "%s/%s", prefix, name);
        } else {
            snprintf(path, sizeof(path), "%s", name);
        }
        if (rec.flags & 0x02) {
            walk_directory(path, rec.lba, rec.size, depth + 1);
        } else {
            add_entry(path, rec.lba, rec.size);
        }
    }
    free(dir);
}

static const char* strip_data_prefix(const char* path) {
    static const char prefix[] = "disks/us/";
    const size_t n = sizeof(prefix) - 1;
    if (strncmp(path, prefix, n) == 0) {
        return path + n;
    }
    return path;
}

static const IsoEntry* find_entry(const char* path) {
    path = strip_data_prefix(path);
    for (int i = 0; i < entry_count; i++) {
        if (ci_equal(entries[i].path, path)) {
            return &entries[i];
        }
    }
    return NULL;
}

bool Sotn3dsIsoInit(const char* path) {
    if (image) {
        return true;
    }
    image = fopen(path, "rb");
    if (!image) {
        return false;
    }
    fseek(image, 0, SEEK_END);
    long size = ftell(image);
    if (size <= 0 || size % RAW_SECTOR != 0) {
        fclose(image);
        image = NULL;
        return false;
    }

    // PlayStation images are usually MODE2/2352 (user data at +24); Saturn
    // ones are MODE1/2352 (+16). Find the ISO9660 PVD.
    unsigned char pvd[USER_SIZE];
    int found = 0;
    static const unsigned offsets[] = {24, 16, 0};
    for (unsigned i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        if (fseek(image, (long)PVD_LBA * RAW_SECTOR + offsets[i], SEEK_SET) != 0) {
            break;
        }
        if (fread(pvd, 1, USER_SIZE, image) == USER_SIZE && pvd[0] == 1 &&
            memcmp(pvd + 1, "CD001", 5) == 0) {
            user_offset = offsets[i];
            found = 1;
            break;
        }
    }
    if (!found) {
        fclose(image);
        image = NULL;
        return false;
    }

    sector_size = RAW_SECTOR;
    entry_count = 0;
    entry_capacity = 0;
    entries = NULL;

    IsoRecord root;
    if (parse_record(pvd, USER_SIZE, 156, &root) <= 0) {
        Sotn3dsIsoShutdown();
        return false;
    }
    walk_directory("", root.lba, root.size, 0);
    return true;
}

void Sotn3dsIsoShutdown(void) {
    if (image) {
        fclose(image);
        image = NULL;
    }
    free(entries);
    entries = NULL;
    entry_count = 0;
    entry_capacity = 0;
}

long Sotn3dsIsoFileSize(const char* path) {
    const IsoEntry* e = find_entry(path);
    return e ? (long)e->size : -1;
}

int Sotn3dsIsoReadFile(
    const char* path, void* dst, unsigned offset, size_t len) {
    const IsoEntry* e = find_entry(path);
    if (!e) {
        return -1;
    }
    if (offset >= e->size) {
        return 0;
    }
    if (len > e->size - offset) {
        len = e->size - offset;
    }
    unsigned char sector[USER_SIZE];
    size_t done = 0;
    unsigned pos = offset;
    while (done < len) {
        unsigned lba = e->lba + pos / USER_SIZE;
        unsigned within = pos % USER_SIZE;
        if (!read_user_sector(lba, sector)) {
            return done > 0 ? (int)done : -1;
        }
        size_t take = USER_SIZE - within;
        if (take > len - done) {
            take = len - done;
        }
        memcpy((unsigned char*)dst + done, sector + within, take);
        done += take;
        pos += (unsigned)take;
    }
    return (int)done;
}

void* Sotn3dsIsoReadAll(const char* path, size_t* out_size) {
    const IsoEntry* e = find_entry(path);
    if (!e) {
        return NULL;
    }
    unsigned char* buf = malloc((size_t)e->size + 1);
    if (!buf) {
        return NULL;
    }
    int got = Sotn3dsIsoReadFile(path, buf, 0, e->size);
    if (got < 0) {
        free(buf);
        return NULL;
    }
    buf[(size_t)e->size] = '\0';
    if (out_size) {
        *out_size = (size_t)e->size;
    }
    return buf;
}
