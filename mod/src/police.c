#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include "police.h"

enum { HEADER_BYTES = 16, RECORD_BYTES = 20 };

static const uint8_t *view;
static uint32_t count;
static const uint8_t *records;
static const char *strings;

static uint32_t read_u32(const uint8_t *data)
{
    uint32_t value;
    memcpy(&value, data, sizeof value);
    return value;
}

static uint16_t read_u16(const uint8_t *data)
{
    uint16_t value;
    memcpy(&value, data, sizeof value);
    return value;
}

static uint64_t read_u64(const uint8_t *data)
{
    uint64_t value;
    memcpy(&value, data, sizeof value);
    return value;
}

void police_close(void)
{
    if (view)
        UnmapViewOfFile(view);
    view = NULL;
    count = 0;
    records = NULL;
    strings = NULL;
}

bool police_ready(void)
{
    return view != NULL;
}

bool police_open(const wchar_t *path)
{
    police_close();
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size = {0};
    HANDLE mapping = GetFileSizeEx(file, &size) && size.QuadPart > HEADER_BYTES
        ? CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL) : NULL;
    CloseHandle(file);
    if (!mapping)
        return false;
    const uint8_t *data = (const uint8_t *)MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(mapping);
    if (!data || memcmp(data, "VSPD01", 6)) {
        if (data)
            UnmapViewOfFile(data);
        return false;
    }
    uint32_t entries = read_u32(data + 8);
    uint64_t total = (uint64_t)HEADER_BYTES + (uint64_t)entries * RECORD_BYTES;
    if (total > (uint64_t)size.QuadPart) {
        UnmapViewOfFile(data);
        return false;
    }
    view = data;
    count = entries;
    records = data + HEADER_BYTES;
    strings = (const char *)(data + total);
    return true;
}

const char *police_intel(uint64_t offset, uint32_t stream, unsigned *role, unsigned *length)
{
    if (role)
        *role = 0;
    if (length)
        *length = 0;
    if (!view || !offset)
        return NULL;
    uint32_t low = 0, high = count;
    while (low < high) {
        uint32_t mid = low + (high - low) / 2;
        const uint8_t *record = records + (size_t)mid * RECORD_BYTES;
        uint64_t entry_offset = read_u64(record);
        uint32_t entry_stream = read_u32(record + 8);
        if (entry_offset == offset && entry_stream == stream) {
            uint32_t data = read_u32(record + 12);
            uint16_t text_length = read_u16(record + 16);
            if (role)
                *role = record[18];
            if (length)
                *length = text_length;
            return strings + data;
        }
        if (entry_offset < offset || (entry_offset == offset && entry_stream < stream))
            low = mid + 1;
        else
            high = mid;
    }
    return NULL;
}
