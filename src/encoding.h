#ifndef EFLMAIL_ENCODING_H
#define EFLMAIL_ENCODING_H
#include <stddef.h>
/* Standard base64 without whitespace. Encode returns a NUL-terminated string
 * (empty input gives ""). Decode is strict: length must be a multiple of four,
 * only the standard alphabet is accepted, padding may appear only at the end
 * and canonical trailing bits are required. Decoded bytes are caller-owned. */
char *eflmail_base64_encode(const unsigned char *, size_t);
int eflmail_base64_decode(const char *, size_t, unsigned char **, size_t *);
#endif
