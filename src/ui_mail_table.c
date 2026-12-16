#define _GNU_SOURCE
#include "ui_mail_table.h"
#include <efl_canvas_group.eo.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Evas_Object *icon_add(Evas_Object *parent,const char *name,const char *tip)
{
   Evas_Object *icon=eflmail_ui_icon_add(parent,name);
   if (!icon) return NULL;
   if (tip) elm_object_tooltip_text_set(icon,tip);
   evas_object_show(icon);return icon;
}
char *eflmail_mail_date_label(const char *raw)
{
   if (!raw || !*raw) return strdup("—");
   time_t value=curl_getdate(raw,NULL);struct tm local;char text[48];
   if (value==(time_t)-1 || !localtime_r(&value,&local) || !strftime(text,sizeof text,"%d/%m/%y %H:%M",&local)) return strdup(raw);
   return strdup(text);
}
static Evas_Object *text_add(Evas_Object *parent,const char *text,int bold,int right)
{
   Evas_Object *label=elm_label_add(parent);char *safe=elm_entry_utf8_to_markup(text ? text : ""),*markup=NULL;
   if (safe) asprintf(&markup,"<align=%s>%s%s%s</align>",right ? "right" : "left",bold ? "<b>" : "",safe,bold ? "</b>" : "");
   elm_label_ellipsis_set(label,EINA_TRUE);elm_object_text_set(label,markup ? markup : "");
   free(markup);free(safe);evas_object_size_hint_weight_set(label,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(label,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_show(label);return label;
}
static Evas_Object *indicator(Evas_Object *parent,const char *name,const char *fallback,const char *tip)
{
   Evas_Object *obj=name ? icon_add(parent,name,tip) : NULL;
   if (!obj) { obj=text_add(parent,fallback,0,0);if (tip) elm_object_tooltip_text_set(obj,tip); }
   return obj;
}
static void transparent(Evas_Object *object)
{
   Eina_List *members=efl_isa(object,EFL_CANVAS_GROUP_CLASS) ? evas_object_smart_members_get(object) : NULL,*node;Evas_Object *child;
   EINA_LIST_FOREACH(members,node,child) transparent(child);
   eina_list_free(members);evas_object_pass_events_set(object,EINA_TRUE);
}
static Evas_Object *columns_add(Evas_Object *parent,const Eflmail_Mail_Row *row)
{
   Evas_Object *grid=elm_grid_add(parent);elm_grid_size_set(grid,1000,100);
   evas_object_size_hint_weight_set(grid,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(grid,EVAS_HINT_FILL,EVAS_HINT_FILL);
   int height=(int)(28*elm_config_scale_get());if (height<24) height=24;
   evas_object_size_hint_min_set(grid,0,height);
   int header=!row,bold=header || !row->seen;
   Evas_Object *attachment=header ? indicator(grid,"mail-attachment","+","Attachments") :
      row->attachment_state==1 ? indicator(grid,"mail-attachment","+","Has attachments") :
      indicator(grid,NULL,row->attachment_state<0 ? "?" : "",row->attachment_state<0 ? "Attachment information unavailable" : "No attachments");
   Evas_Object *subject=text_add(grid,header ? "Subject" : row->subject && *row->subject ? row->subject : "(no subject)",bold,0);
   Evas_Object *read=indicator(grid,header || row->seen ? "mail-read" : "mail-unread",header || row->seen ? "✓" : "●",header ? "Read status" : row->seen ? "Read" : "Unread");
   Evas_Object *correspondent=text_add(grid,header ? "Correspondent" : row->correspondent && *row->correspondent ? row->correspondent : "—",bold,0);
   char *date=header ? NULL : eflmail_mail_date_label(row->date);
   Evas_Object *when=text_add(grid,header ? "Date" : date,bold,1);free(date);
   elm_grid_pack(grid,attachment,0,15,30,70);elm_grid_pack(grid,subject,40,0,380,100);
   elm_grid_pack(grid,read,430,15,40,70);elm_grid_pack(grid,correspondent,480,0,290,100);elm_grid_pack(grid,when,780,0,210,100);
   elm_object_tree_focus_allow_set(grid,EINA_FALSE);
   if (!header) transparent(grid);
   evas_object_show(grid);return grid;
}
Evas_Object *eflmail_mail_row_add(Evas_Object *parent,const Eflmail_Mail_Row *row)
{ return row ? columns_add(parent,row) : NULL; }
Evas_Object *eflmail_mail_header_add(Evas_Object *parent)
{
   Evas_Object *layout=elm_layout_add(parent);
   if (!elm_layout_theme_set(layout,"genlist","item/full","default")) { evas_object_del(layout);return NULL; }
   evas_object_size_hint_weight_set(layout,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(layout,EVAS_HINT_FILL,0);
   elm_object_part_content_set(layout,"elm.swallow.content",columns_add(layout,NULL));
   evas_object_show(layout);return layout;
}
