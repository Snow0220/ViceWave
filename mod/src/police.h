#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { POLICE_ROLE_NONE, POLICE_ROLE_DISPATCHER, POLICE_ROLE_OFFICER, POLICE_ROLE_AIR, POLICE_ROLE_MILITARY };

bool police_open(const wchar_t *path);
void police_close(void);
bool police_ready(void);
const char *police_intel(uint64_t offset, uint32_t stream, unsigned *role, unsigned *length);
