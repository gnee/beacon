/* Existing end-to-end fixtures wait for local file intake before exercising
 * their send/save workflow. attachment-work separately holds I/O blocked while
 * asserting real main-loop progress and cancellation. */
static int test_attachment_waiting;
static int test_attachment_wait(Eflmail_Compose *c,char **error)
{
   double deadline=ecore_time_get()+5;test_attachment_waiting=1;
   while (c->attachment_load && ecore_time_get()<deadline) {
      ecore_main_loop_iterate_may_block(EINA_FALSE);usleep(1000);
   }
   test_attachment_waiting=0;
   if (c->attachment_load || c->attachment_status) {
      if (error && !*error) *error=strdup(elm_object_text_get(c->status));
      return -1;
   }
   return 0;
}
static int test_attachment_add(Eflmail_Compose *c,const char *path,char **error)
{
   if (eflmail_compose_attachment_add(c,path,error)) return -1;
   return test_attachment_wait(c,error);
}
