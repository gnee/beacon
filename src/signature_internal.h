#ifndef EFLMAIL_SIGNATURE_INTERNAL_H
#define EFLMAIL_SIGNATURE_INTERNAL_H
#include "signature.h"
/* resolve returns an existing/new asset index; used only for img sources. */
int eflmail_signature_normalize(const char *,Eflmail_Signature *,
   int (*resolve)(void *,const char *,const char *,char **),void *,char **);
const char *eflmail_signature_image_type(const unsigned char *,size_t,unsigned *width,unsigned *height);
char *eflmail_signature_identity(const char *);
#endif
