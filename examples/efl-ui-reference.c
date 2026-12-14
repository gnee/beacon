/* Standalone API reference, not the eflmail implementation. */
#include <Elementary.h>
#include <stdlib.h>
#include <string.h>

static char *
row_text(void *data, Evas_Object *obj, const char *part)
{
   (void)obj;
   if (strcmp(part, "elm.text")) return NULL;
   /* The genlist owns and frees the returned string. */
   return strdup((const char *)data);
}

static void
expand(Evas_Object *obj)
{
   evas_object_size_hint_weight_set(obj, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(obj, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_show(obj);
}

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   (void)argc;
   (void)argv;
   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);
   Evas_Object *win = elm_win_util_standard_add("efl-reference", "EFL API reference");
   elm_win_autodel_set(win, EINA_TRUE);

   Evas_Object *box = elm_box_add(win);
   expand(box);
   elm_win_resize_object_add(win, box);

   Evas_Object *columns = elm_panes_add(win);
   expand(columns);
   elm_box_pack_end(box, columns);
   elm_panes_content_left_size_set(columns, 0.20);

   Evas_Object *folders = elm_list_add(win);
   expand(folders);
   elm_list_item_append(folders, "Inbox", NULL, NULL, NULL, NULL);
   elm_list_item_append(folders, "Drafts", NULL, NULL, NULL, NULL);
   elm_list_go(folders);
   elm_object_part_content_set(columns, "left", folders);

   Evas_Object *details = elm_panes_add(win);
   expand(details);
   elm_panes_content_left_size_set(details, 0.45);
   elm_object_part_content_set(columns, "right", details);

   Evas_Object *messages = elm_genlist_add(win);
   expand(messages);
   Elm_Genlist_Item_Class *klass = elm_genlist_item_class_new();
   klass->item_style = "default";
   klass->func.text_get = row_text;
   /* Literal row data stays valid for the lifetime of the items. */
   elm_genlist_item_append(messages, klass, "Welcome", NULL,
                          ELM_GENLIST_ITEM_NONE, NULL, NULL);
   elm_genlist_item_append(messages, klass, "Calendar reminder", NULL,
                          ELM_GENLIST_ITEM_NONE, NULL, NULL);
   elm_genlist_item_class_free(klass);
   elm_object_part_content_set(details, "left", messages);

   Evas_Object *reader = elm_entry_add(win);
   expand(reader);
   elm_entry_editable_set(reader, EINA_FALSE);
   elm_entry_scrollable_set(reader, EINA_TRUE);
   /* Static trusted markup only. Escape external plain text before display. */
   elm_entry_entry_set(reader, "<b>Offline reference</b><br/>No account or network is used.");
   elm_object_part_content_set(details, "right", reader);

   Evas_Object *status = elm_label_add(win);
   elm_object_text_set(status, "Reference widgets only — no mail connection");
   evas_object_show(status);
   elm_box_pack_end(box, status);

   evas_object_resize(win, 1000, 600);
   evas_object_show(win);
   elm_run();
   return 0;
}
ELM_MAIN()
