/* Production EFL host + instrumented real WebKit helper, synthetic bundles only. */
#define _GNU_SOURCE
#include <stdio.h>
static int failures;
#define EFLMAIL_HTML_TEST_CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"CONTROL_FAIL %d: %s\n",__LINE__,#x); } } while (0)
#include "../ui.c"
#include <unistd.h>
static int phase,ticks,completed,lifecycle,layout_moves;
static Eflmail_Content *fixture; static char *sender; static int offline; static char account[33];
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
static Eina_Bool finish(void)
{ completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks>350 || failures) { CHECK(ticks<=350); return finish(); }
   if (!lifecycle && phase==1 && app.html_job && html_embed.plug && layout_moves<3 &&
       app.content && app.content->html && strstr(app.content->html,"embedded-test-case:once") && ticks>10+10*layout_moves) {
      Html_Job *job=app.html_job;unsigned socket=html_embed.socket;Eflmail_Content *content=app.content;
      layout_set(layout_moves==1 ? EFLMAIL_LAYOUT_STACKED : EFLMAIL_LAYOUT_COLUMNS,0);layout_moves++;
      CHECK(app.html_job==job && html_embed.socket==socket && app.content==content && app.selected_uid==99);
   }
   if (!phase) {
      message_list_clear(); clear_live_messages(&app);
      app.mode=UI_ACCOUNT; app.live=app.account_ready=1; app.offline_mode=offline;
      memcpy(app.storage_id,account,33); app.selected_uid=99; app.message_count=1;
      app.live_messages[0]=(Eflmail_FixtureMessage){.uid=99,.subject=strdup("Synthetic embedded HTML"),.from=strdup(sender),.date=strdup("")};
      Elm_Genlist_Item_Class *klass=elm_genlist_item_class_new(); klass->item_style="full"; klass->func.content_get=row_content;
      app.pending_message_selection=elm_genlist_item_append(app.messages,klass,&app.live_messages[0],NULL,ELM_GENLIST_ITEM_NONE,on_message_selected,&app.live_messages[0]);
      elm_genlist_item_class_free(klass);
      content_set(99,fixture); eflmail_content_unref(fixture); fixture=NULL;
      render_message(&app.live_messages[0],"Synthetic embedded reader fixture");
      /* Keep the fixture's link at CSS y=250 visible below native chrome. */
      evas_object_resize(app.win,1600,1200);
      on_html(NULL,NULL,NULL); CHECK(app.html_job && app.html_job->socket_id);
      CHECK(app.html_banner_text && evas_object_visible_get(app.html_banner_text));
      CHECK(strstr(elm_object_text_get(app.html_banner_text),"Beacon blocks remote images"));
      Eina_List *chrome=elm_box_children_get(app.reader_box);
      CHECK(eina_list_data_get(eina_list_prev(eina_list_data_find_list(chrome,app.reader_panes)))==app.html_controls);
      eina_list_free(chrome);
      phase=1; ticks=0;
   } else if (lifecycle && phase==1 && ticks>20 && html_embed.plug && !elm_object_disabled_get(app.html_remote)) {
      on_account_clicked(&app,NULL,NULL);
      CHECK(app.account_popup && !app.html_job && !html_embed.socket && !evas_object_visible_get(app.html_controls));
      evas_object_del(app.account_popup); phase=2; ticks=0;
   } else if (lifecycle && phase==2 && !html_workers) {
      on_html(NULL,NULL,NULL); CHECK(app.html_job);
      /* Cancel before worker launch can complete; switch equal-UID account. */
      content_set(99,app.content); memset(app.storage_id,'b',32);
      CHECK(!app.html_job && !html_embed.socket && !evas_object_visible_get(app.html_controls));
      phase=3; ticks=0;
   } else if (lifecycle && phase==3 && !html_workers) {
      on_html(NULL,NULL,NULL); CHECK(app.html_job); phase=4; ticks=0;
   } else if (lifecycle && phase==4 && ticks>20 && html_embed.plug && !elm_object_disabled_get(app.html_remote)) {
      CHECK(html_workers==1); return finish(); /* Close while engine is active. */
   } else if (!lifecycle && phase==1) {
      if (ticks==30 && html_embed.plug) {
         CHECK(ecore_x_window_parent_get(html_embed.plug)==html_embed.socket);
         int banner_y,banner_h,html_y;
         evas_object_geometry_get(app.html_banner_text,NULL,&banner_y,NULL,&banner_h);
         evas_object_geometry_get(app.reader_panes,NULL,&html_y,NULL,NULL);
         CHECK(banner_h>0 && banner_y+banner_h<=html_y);
         CHECK(evas_object_visible_get(app.html_remote));
         snapshot_window(app.win,"html-embedded");
      }
      if (!app.html_job && !html_workers) {
         const char *notice=elm_object_text_get(app.content_notice);
         CHECK(!notice || !strstr(notice,"unavailable"));
         CHECK(!html_embed.socket && elm_object_part_content_get(app.reader_panes,"left")==app.reader);
         return finish();
      }
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=3 && !(argc==4 && !strcmp(argv[3],"--lifecycle"))) return 2;
   lifecycle=argc==4;
   json_object *root=json_object_from_file(argv[1]),*value=NULL,*images=NULL;
   if (!root || !json_object_object_get_ex(root,"html",&value)) return 2;
   fixture=calloc(1,sizeof *fixture); fixture->references=1; fixture->html=strdup(json_object_get_string(value));
   json_object_object_get_ex(root,"sender",&value); sender=strdup(json_object_get_string(value));
   json_object_object_get_ex(root,"account",&value); snprintf(account,sizeof account,"%s",json_object_get_string(value));
   json_object_object_get_ex(root,"offline",&value); offline=json_object_get_boolean(value);
   json_object_object_get_ex(root,"images",&images); fixture->count=json_object_array_length(images);
   fixture->attachments=calloc(fixture->count,sizeof *fixture->attachments);
   for (size_t i=0;i<fixture->count;i++) {
      json_object *part=json_object_array_get_idx(images,i); Eflmail_Attachment *image=&fixture->attachments[i];
      image->name=strdup("fixture.png"); image->inline_part=1;
      json_object_object_get_ex(part,"cid",&value); image->cid=strdup(json_object_get_string(value));
      json_object_object_get_ex(part,"type",&value); image->type=strdup(json_object_get_string(value));
      json_object_object_get_ex(part,"data",&value); image->data=g_base64_decode(json_object_get_string(value),&image->length);
   }
   json_object_put(root); app.history_directory=argv[2];
   setenv("ELM_ENGINE","software_x11",1); elm_init(1,argv);
   ecore_timer_add(.05,exercise,NULL); char *args[]={argv[0],"--demo",NULL};
   int result=eflmail_ui_run(2,args); CHECK(!html_workers); elm_shutdown(); free(sender); eflmail_content_unref(fixture);
   return result || failures || !completed;
}
