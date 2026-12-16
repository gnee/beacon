#ifndef EFLMAIL_UI_ICONS_H
#define EFLMAIL_UI_ICONS_H
#include <Elementary.h>
#include <string.h>
/* Resolve from the user's current theme; absent names leave text fallbacks. */
static inline Evas_Object *eflmail_ui_icon_add(Evas_Object *parent,const char *name)
{
   Evas_Object *icon=elm_icon_add(parent);
   if (!icon || !elm_icon_standard_set(icon,name)) {
      if (icon) evas_object_del(icon);
      return NULL;
   }
   elm_image_resizable_set(icon,EINA_TRUE,EINA_TRUE);
   evas_object_show(icon);return icon;
}
/* Keep the action's text useful even when a theme has no matching icon. */
static inline Eina_Bool eflmail_action_icon_set(Evas_Object *button,const char *name)
{
   if (!button || !name) return EINA_FALSE;
   Evas_Object *existing=elm_object_part_content_get(button,"icon");
   const char *type=existing ? elm_object_widget_type_get(existing) : NULL;
   if (type && !strcmp(type,"Elm_Icon")) {
      const char *current=elm_icon_standard_get(existing);
      if (current && !strcmp(current,name)) return EINA_TRUE;
   }
   Evas_Object *icon=eflmail_ui_icon_add(button,name);
   if (!icon) return EINA_FALSE;
   elm_object_part_content_set(button,"icon",icon);return EINA_TRUE;
}
#endif
