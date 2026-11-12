// SPDX-License-Identifier: AGPL-3.0-or-later
// Minimal ISO9660 reader for the 3DS file loader. The user's Track 1 .bin is
// the only data file on the SD card; files are read from its 2048-byte user
// data. The CD/XA layer reads raw sectors from the same image separately.
#ifndef SOTN3DS_ISO_H
#define SOTN3DS_ISO_H

#include <stdbool.h>
#include <stddef.h>

bool Sotn3dsIsoInit(const char* path);
void Sotn3dsIsoShutdown(void);

// Returns bytes read, or -1 if the file is missing.
int Sotn3dsIsoReadFile(
    const char* path, void* dst, unsigned offset, size_t len);
long Sotn3dsIsoFileSize(const char* path);

// Allocates a NUL-terminated buffer; caller frees it. Returns NULL on error.
void* Sotn3dsIsoReadAll(const char* path, size_t* out_size);

#endif
