/* Elementary owns all reader chrome; the isolated engine owns policy. */
static void html_command(json_object *command)
{
   Html_Job *j=app.html_job;
   if (!j || !j->socket_id) { json_object_put(command); return; }
   char *line=g_strconcat(json_object_to_json_string_ext(command,JSON_C_TO_STRING_PLAIN),"\n",NULL);
   json_object_put(command); int accepted=0;
   g_mutex_lock(&j->mutex);
   if (!j->cancelled && j->commands.length<8 && strlen(line)<=32768) {
      g_queue_push_tail(&j->commands,line); accepted=1;
      char wake=0; (void)write(j->wake[1],&wake,1);
   }
   g_mutex_unlock(&j->mutex);
   if (!accepted) { g_free(line); content_notice_set("HTML reader busy; try the action again."); }
}
static void html_control_action(void *data,Evas_Object *obj,void *event)
{
   (void)event; const char *op=data; Html_Job *j=app.html_job;
   if (!j) return;
   json_object *command=json_object_new_object();
   json_object_object_add(command,"op",json_object_new_string(op));
   if (!strcmp(op,"trust")) json_object_object_add(command,"allow",json_object_new_boolean(elm_check_state_get(obj)));
   if (!strcmp(op,"open-link")) json_object_object_add(command,"uri",json_object_new_string(j->link ? j->link : ""));
   html_command(command);
}
static Evas_Object *html_control_new(const char *text,const char *op,int check)
{
   Evas_Object *object=check ? elm_check_add(app.win) : elm_button_add(app.win);
   elm_object_text_set(object,text);
   evas_object_size_hint_align_set(object,EVAS_HINT_FILL,0.5);
   evas_object_smart_callback_add(object,check ? "changed" : "clicked",html_control_action,(void *)op);
   elm_box_pack_end(app.html_controls,object); evas_object_show(object); return object;
}
static void html_controls_show(void)
{
   if (!app.html_controls) {
      app.html_controls=elm_box_add(app.win);
      evas_object_size_hint_align_set(app.html_controls,EVAS_HINT_FILL,0.5);
      app.html_remote=html_control_new("Load images","load-images",0);
      app.html_trust=html_control_new("Sender (unverified)","trust",1);
      elm_object_tooltip_text_set(app.html_trust,"Only for this sender in this account. The From address is not verified. Offline mode still blocks remote images.");
      app.html_link=html_control_new("Open link","open-link",0);
      elm_object_tooltip_text_set(app.html_remote,"Load remote images for this message only. Other remote content remains blocked. Offline mode blocks remote images.");
      app.html_actions=elm_box_add(app.win); elm_box_horizontal_set(app.html_actions,EINA_TRUE);
      evas_object_size_hint_align_set(app.html_actions,EVAS_HINT_FILL,0.5);
      Evas_Object *actions[]={app.html_remote,app.html_trust,app.html_link};
      for (size_t i=0;i<3;i++) elm_box_unpack(app.html_controls,actions[i]);
      elm_box_pack_end(app.html_actions,app.html_trust);
      elm_box_pack_end(app.html_controls,app.html_actions); evas_object_show(app.html_actions);
      app.html_link_target=elm_label_add(app.win); elm_label_line_wrap_set(app.html_link_target,ELM_WRAP_MIXED);
      evas_object_size_hint_weight_set(app.html_link_target,EVAS_HINT_EXPAND,0);
      evas_object_size_hint_align_set(app.html_link_target,EVAS_HINT_FILL,0.5);
      app.html_status=elm_label_add(app.win); elm_label_line_wrap_set(app.html_status,ELM_WRAP_MIXED);
      evas_object_size_hint_weight_set(app.html_status,EVAS_HINT_EXPAND,0);
      evas_object_size_hint_align_set(app.html_status,EVAS_HINT_FILL,0.5);
      elm_box_pack_end(app.html_controls,app.html_status); evas_object_show(app.html_status);
      Evas_Object *banner=elm_frame_add(app.html_controls);
      elm_object_style_set(banner,"pad_small");
      evas_object_size_hint_weight_set(banner,EVAS_HINT_EXPAND,0);
      evas_object_size_hint_align_set(banner,EVAS_HINT_FILL,.5);
      Evas_Object *line=elm_box_add(banner);elm_box_horizontal_set(line,EINA_TRUE);elm_box_padding_set(line,8,0);
      elm_object_content_set(banner,line);evas_object_show(line);
      app.html_banner_text=elm_label_add(line);elm_label_line_wrap_set(app.html_banner_text,ELM_WRAP_WORD);
      evas_object_size_hint_weight_set(app.html_banner_text,EVAS_HINT_EXPAND,0);
      evas_object_size_hint_align_set(app.html_banner_text,EVAS_HINT_FILL,.5);
      elm_box_pack_end(line,app.html_banner_text);evas_object_show(app.html_banner_text);
      elm_box_pack_end(line,app.html_remote);
      elm_box_pack_end(app.html_controls,banner);evas_object_show(banner);
   }
   elm_box_unpack(app.html_actions,app.html_link); evas_object_hide(app.html_link);
   elm_box_unpack(app.html_controls,app.html_link_target); evas_object_hide(app.html_link_target);
   elm_check_state_set(app.html_trust,EINA_FALSE);
   elm_object_disabled_set(app.html_remote,EINA_TRUE); elm_object_disabled_set(app.html_trust,EINA_TRUE); elm_object_disabled_set(app.html_link,EINA_TRUE);
   elm_object_text_set(app.html_status,"Preparing protected HTML reader…");
   elm_object_text_set(app.html_banner_text,"Beacon blocks remote images for your security and privacy.");
   elm_box_pack_before(app.reader_box,app.html_controls,app.reader_panes); evas_object_show(app.html_controls);
}
static void html_feedback(void *data,Ecore_Thread *thread,void *message)
{
   (void)thread; Html_Job *j=data;UI_SCOPE(j->owner); char *line=message;
   g_mutex_lock(&j->mutex); j->feedback_pending--; g_mutex_unlock(&j->mutex);
   json_tokener *tok=json_tokener_new(); size_t n=strlen(line);
   json_object *root=json_tokener_parse_ex(tok,line,(int)n),*type=NULL,*value=NULL;
   if (app.html_job!=j || !app.html_controls || !root || json_tokener_get_error(tok)!=json_tokener_success ||
       json_tokener_get_parse_end(tok)!=n || !json_object_object_get_ex(root,"type",&type)) goto done;
#ifdef EFLMAIL_TEST_HTML_HOST
   /* Compiled fixture hook only; production never acts on engine requests. */
   if (!strcmp(json_object_get_string(type),"test-action")) {
      if (json_object_object_get_ex(root,"action",&value)) {
         const char *action=json_object_get_string(value);
#ifdef EFLMAIL_HTML_TEST_CHECK
         if (!strcmp(action,"load-images")) EFLMAIL_HTML_TEST_CHECK(!!elm_object_disabled_get(app.html_remote)==!!j->offline);
         if (!strcmp(action,"open-link")) {
            EFLMAIL_HTML_TEST_CHECK(!elm_object_disabled_get(app.html_link) && evas_object_visible_get(app.html_link_target));
            char *shown=elm_entry_markup_to_utf8(elm_object_text_get(app.html_link_target));
            EFLMAIL_HTML_TEST_CHECK(shown && j->link && !strcmp(shown,j->link)); free(shown);
         }
         if (!strcmp(action,"trust") || !strcmp(action,"revoke")) EFLMAIL_HTML_TEST_CHECK(!elm_object_disabled_get(app.html_trust));
#endif
         if (!strcmp(action,"load-images")) evas_object_smart_callback_call(app.html_remote,"clicked",NULL);
         else if (!strcmp(action,"open-link")) evas_object_smart_callback_call(app.html_link,"clicked",NULL);
         else if (!strcmp(action,"trust") || !strcmp(action,"revoke")) {
            elm_check_state_set(app.html_trust,!strcmp(action,"trust"));
            evas_object_smart_callback_call(app.html_trust,"changed",NULL);
         }
      }
      goto done;
   }
#endif
   if (strcmp(json_object_get_string(type),"state")) goto done;
   const char *names[]={"ready","remote","offline","approved","trust_available"}; int flags[5];
   for (size_t i=0;i<5;i++) {
      if (!json_object_object_get_ex(root,names[i],&value) || !json_object_is_type(value,json_type_boolean)) goto done;
      flags[i]=json_object_get_boolean(value);
   }
   if (!json_object_object_get_ex(root,"link",&value) || !json_object_is_type(value,json_type_string) || json_object_get_string_len(value)>4096) goto done;
   g_free(j->link); j->link=g_strdup(json_object_get_string(value));
   char *target=elm_entry_utf8_to_markup(j->link); elm_object_text_set(app.html_link_target,target ? target : ""); free(target);
   elm_object_tooltip_text_set(app.html_link,j->link);
   if (*j->link && !evas_object_visible_get(app.html_link_target)) {
      elm_box_pack_before(app.html_controls,app.html_link_target,app.html_status); evas_object_show(app.html_link_target);
      elm_box_pack_end(app.html_actions,app.html_link); evas_object_show(app.html_link);
   } else if (!*j->link) {
      elm_box_unpack(app.html_controls,app.html_link_target); evas_object_hide(app.html_link_target);
      elm_box_unpack(app.html_actions,app.html_link); evas_object_hide(app.html_link);
   }
   elm_object_text_set(app.html_banner_text,flags[2] ? "Beacon blocks remote images while offline." : flags[1] ?
      "Remote images are allowed for this message. Other remote content remains blocked." :
      "Beacon blocks remote images for your security and privacy.");
#ifdef EFLMAIL_HTML_TEST_CHECK
   EFLMAIL_HTML_TEST_CHECK(strstr(elm_object_text_get(app.html_banner_text),
      flags[2] ? "while offline" : flags[1] ? "allowed for this message" : "Beacon blocks remote images"));
#endif
   elm_object_disabled_set(app.html_remote,!flags[0] || flags[1] || flags[2]);
   elm_object_disabled_set(app.html_trust,!flags[0] || !flags[4]);
   elm_check_state_set(app.html_trust,flags[3]);
   elm_object_disabled_set(app.html_link,!*j->link);
   if (json_object_object_get_ex(root,"status",&value) && json_object_is_type(value,json_type_string) && json_object_get_string_len(value)<=8192) {
      char *markup=elm_entry_utf8_to_markup(json_object_get_string(value));
      elm_object_text_set(app.html_status,markup ? markup : ""); free(markup);
   }
done:
   if (root) json_object_put(root);
   json_tokener_free(tok); g_free(line);
}
