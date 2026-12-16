/* Native settings popover anchored to the rightmost toolbar button. */
static void settings_close(void *data,Evas_Object *obj,void *event)
{ (void)data;(void)obj;(void)event;if (settings_menu) evas_object_hide(settings_menu); }
static void settings_open(void *data,Evas_Object *obj,void *event)
{
   (void)data;(void)event;
   if (evas_object_visible_get(settings_menu)) { settings_close(NULL,NULL,NULL);return; }
   Evas_Coord x,y,w,h;evas_object_geometry_get(obj,&x,&y,&w,&h);
   evas_object_move(settings_menu,x+w,y+h);evas_object_show(settings_menu);
}
static void settings_widgets(Evas_Object *bar,int saved_accounts)
{
   Evas_Object *space=elm_box_add(bar);evas_object_size_hint_weight_set(space,EVAS_HINT_EXPAND,0);
   elm_box_pack_end(bar,space);evas_object_show(space);
   settings_button=elm_button_add(bar);elm_object_text_set(settings_button,"☰");
   elm_object_tooltip_text_set(settings_button,"Settings: accounts, offline storage and layout");
   evas_object_smart_callback_add(settings_button,"clicked",settings_open,NULL);
   elm_box_pack_end(bar,settings_button);evas_object_show(settings_button);
   settings_menu=elm_ctxpopup_add(primary_app.win);
   elm_ctxpopup_direction_priority_set(settings_menu,ELM_CTXPOPUP_DIRECTION_DOWN,ELM_CTXPOPUP_DIRECTION_LEFT,ELM_CTXPOPUP_DIRECTION_UP,ELM_CTXPOPUP_DIRECTION_RIGHT);
   Evas_Object *box=elm_box_add(settings_menu);evas_object_show(box);
   elm_object_content_set(settings_menu,box);
   elm_box_pack_end(box,primary_app.account_button);
   evas_object_smart_callback_add(primary_app.account_button,"clicked",settings_close,NULL);
   if (saved_accounts) {
      registry_widgets(box);
      evas_object_smart_callback_add(primary_app.saved_control,"clicked",settings_close,NULL);
   }
   Evas_Object *cache=elm_button_add(box);elm_object_text_set(cache,"Offline storage…");eflmail_action_icon_set(cache,"document-save");
   evas_object_smart_callback_add(cache,"clicked",on_cache_settings,NULL);
   evas_object_smart_callback_add(cache,"clicked",settings_close,NULL);
   elm_box_pack_end(box,cache);evas_object_show(cache);
   layout_widgets(box);
}
