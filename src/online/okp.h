/* Stands in for okplay's own okp.h so that third_party/okplay/rr_fix.c builds unchanged on phones. */
#ifndef RR95_ONLINE_OKP_H
#define RR95_ONLINE_OKP_H

#include <stdint.h>
#include <stddef.h>

typedef uint32_t DWORD;
#define __cdecl

void okp_log(int level, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* There is no okplay.ini on a phone: every rr_* key keeps its tested default. */
static inline int GetPrivateProfileIntA(const char *section, const char *key, int value, const char *file)
{
    (void)section; (void)key; (void)file;
    return value;
}

#endif
