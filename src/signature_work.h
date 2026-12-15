#ifndef EFLMAIL_SIGNATURE_WORK_H
#define EFLMAIL_SIGNATURE_WORK_H
#include "signature.h"
typedef struct Eflmail_Signature_Work Eflmail_Signature_Work;
/* One copied immutable request; callback result borrowed. NULL path loads;
 * empty path commits an empty profile; otherwise imports then commits. */
Eflmail_Signature_Work *eflmail_signature_work_start(const char *directory,const char *account,
   const char *identity,const char *path,int download,
   void (*done)(void *,const Eflmail_Signature *,const char *error),void *data);
/* Detach callbacks; request cooperative cancellation. Drain active before Ecore
 * shutdown. A profile already committed remains committed. */
void eflmail_signature_work_free(Eflmail_Signature_Work *);
int eflmail_signature_work_active(void);
#endif
