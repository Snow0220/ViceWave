#pragma once
#include <stddef.h>
#include <string.h>
/* Match the status strings emitted by make_police_sidecar.py. */
static const char *unit_name(const char *value, size_t *length)
{
    static const char *const suffix[] = {"待部署","已设置","部署中","在途","已到场",
        "撤离中","返航中","已撤离","不可用"};
    if (!strncmp(value,"等待",strlen("等待"))) value += strlen("等待");
    *length = strlen(value);
    for (size_t i=0;i<sizeof suffix / sizeof suffix[0];i++) {
        size_t n = strlen(suffix[i]);
        if (*length > n && !strcmp(value + *length - n,suffix[i])) {
            *length -= n;
            break;
        }
    }
    return value;
}
static int same_unit(const char *a, const char *b)
{
    size_t na, nb;
    a = unit_name(a,&na);
    b = unit_name(b,&nb);
    return na == nb && !memcmp(a,b,na);
}
