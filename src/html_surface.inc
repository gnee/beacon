/* Private newline JSON protocol. No network endpoint; stdin belongs to the EFL
 * host. EOF or invalid/oversized commands close the isolated renderer. */
static gboolean surface_bundle(Reader *r)
{
   GString *input=g_string_sized_new(8192); char buffer[8192]; gboolean ok=FALSE;
   for (;;) {
      ssize_t n=read(STDIN_FILENO,buffer,sizeof buffer);
      if (n<0 && errno==EINTR) continue;
      if (n<=0) break;
      char *end=memchr(buffer,'\n',(size_t)n); size_t length=end ? (size_t)(end-buffer) : (size_t)n;
      if (input->len+length>96*1024*1024) break;
      g_string_append_len(input,buffer,length);
      if (end) {
         ok=bundle_read(r,input->str,input->len);
         r->commands=g_string_new_len(end+1,(size_t)n-length-1); break;
      }
   }
   g_string_free(input,TRUE); return ok;
}
static gboolean surface_command(Reader *r,const char *line,size_t length)
{
   json_tokener *tok=json_tokener_new(); json_object *root=json_tokener_parse_ex(tok,line,(int)length),*op=NULL,*value=NULL;
   gboolean ok=root && json_tokener_get_error(tok)==json_tokener_success && json_tokener_get_parse_end(tok)==length &&
      json_object_is_type(root,json_type_object) && json_object_object_get_ex(root,"op",&op) && json_object_is_type(op,json_type_string) && strlen(json_object_get_string(op))==(size_t)json_object_get_string_len(op);
   if (ok) {
      const char *name=json_object_get_string(op);
      if (!strcmp(name,"load-images")) remote_clicked(NULL,r);
      else if (!strcmp(name,"trust") && json_object_object_get_ex(root,"allow",&value) && json_object_is_type(value,json_type_boolean))
         trust_set(r,json_object_get_boolean(value));
      else if (!strcmp(name,"open-link") && json_object_object_get_ex(root,"uri",&value) && json_object_is_type(value,json_type_string) && strlen(json_object_get_string(value))==(size_t)json_object_get_string_len(value)) {
         /* Bind explicit confirmation to the URI the user actually saw. */
         if (r->link && !strcmp(r->link,json_object_get_string(value))) link_clicked(NULL,r);
      } else ok=FALSE;
   }
   if (root) json_object_put(root);
   json_tokener_free(tok); return ok;
}
static gboolean surface_lines(Reader *r)
{
   char *end;
   while ((end=memchr(r->commands->str,'\n',r->commands->len))) {
      size_t length=end-r->commands->str;
      if (length>32768 || !surface_command(r,r->commands->str,length)) return FALSE;
      g_string_erase(r->commands,0,length+1);
   }
   return r->commands->len<=32768;
}
static gboolean surface_input(gint fd,GIOCondition condition,gpointer data)
{
   Reader *r=data; char buffer[4096]; (void)condition;
   ssize_t n=read(fd,buffer,sizeof buffer);
   if (n<0 && (errno==EINTR || errno==EAGAIN)) return G_SOURCE_CONTINUE;
   if (n>0) {
      g_string_append_len(r->commands,buffer,n);
      if (surface_lines(r)) return G_SOURCE_CONTINUE;
   }
   r->command_watch=0; gtk_widget_destroy(r->window); return G_SOURCE_REMOVE;
}
static gboolean surface_listen(Reader *r)
{
   fcntl(STDIN_FILENO,F_SETFL,fcntl(STDIN_FILENO,F_GETFL)|O_NONBLOCK);
   surface_state(r);
   if (!surface_lines(r)) { gtk_widget_destroy(r->window); return FALSE; }
   r->command_watch=g_unix_fd_add(STDIN_FILENO,G_IO_IN|G_IO_HUP|G_IO_ERR,surface_input,r);
   return r->command_watch!=0;
}
