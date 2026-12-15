/* App wiring only: contacts keep their own pinned account/book context. */
static void main_close_requested(void *,Evas_Object *,void *);
static int contacts_enabled(void)
{ const char *value=getenv("EFLMAIL_CONTACTS");return !value || strcmp(value,"0"); }
static char *contacts_directory(Eflmail_App *a)
{
   const char *directory=a->history_directory ? a->history_directory : a->google_options.directory;
   return directory ? g_strdup(directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
}
static void contacts_closed(void *data)
{
   Eflmail_App *a=data;a->contacts=NULL;
   if (a->close_after_contacts) { a->close_after_contacts=0;main_close_requested(a,NULL,NULL); }
}
static void contacts_changed(void *data,const char *book)
{
   Eflmail_App *a=data;
   if (a->compose && a->contacts && a->compose->contacts_directory && !strcmp(a->compose->contacts_directory,a->contacts->directory))
      eflmail_contact_completion_refresh(a->compose->completion,book);
}
static void contacts_save_failed(void *data,Evas_Object *obj,void *event)
{
   (void)obj;Eflmail_App *a=data;a->close_after_contacts=0;
   /* A refused save keeps the application alive: revoke root quitting even
    * when the contacts window belongs to a hidden account. */
   primary_app.quitting=0;
   conn_on_status(a,event && *(const char *)event ? (const char *)event :
      "Contact operation failed; the window remains open with your edits.");
}
static void open_contacts(Eflmail_App *a,const char *directory,const char *account,const char *label,int shared)
{
   if (!contacts_enabled()) return;
   if (a->contacts) {
      if (strcmp(a->contacts->account_id,account) || strcmp(a->contacts->directory,directory))
         conn_on_status(a,"The contacts window keeps its original account. Save or close it before opening another account.");
      else if (shared>=0 && a->contacts->shared_mode!=shared) {
         elm_check_state_set(a->contacts->shared,shared);evas_object_smart_callback_call(a->contacts->shared,"changed",NULL);
      }
      elm_win_raise(a->contacts->win);return;
   }
   a->contacts=eflmail_contacts_ui_open(a->win,directory,account,label,shared>0,contacts_closed,contacts_changed,a);
   if (a->contacts) evas_object_smart_callback_add(a->contacts->win,"contacts,save,error",contacts_save_failed,a);
   else conn_on_status(a,"Select an account with available local storage before opening contacts.");
}
static void on_contacts_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_App *a=data;
   if (!a->account_ready || strlen(a->storage_id)!=32) { conn_on_status(a,"Open a saved account before managing its contacts.");return; }
   char *directory=contacts_directory(a);open_contacts(a,directory,a->storage_id,a->account.username,-1);free(directory);
}
static void compose_contacts_manage(void *data,Evas_Object *obj,void *event)
{
   (void)obj;Eflmail_App *a=data;Eflmail_Compose *c=event;
   if (!c || a->compose!=c || !c->completion) return;
   open_contacts(a,c->contacts_directory,c->draft_account,c->account.username,c->completion->shared_mode);
}
