/* The main loop may receive results for a hidden account. Keep each callback
 * bound to the context which created it; shared toolbar actions use the focus. */
static Eflmail_App primary_app;
static Eflmail_App *current_app=&primary_app,*focused_app=&primary_app;
static int concurrent_enabled,concurrent_closing,ui_common_callbacks;
#ifdef EFLMAIL_TESTING
static const char *multi_test_ca;
#endif
#define app (*current_app)
typedef struct { Eflmail_App *previous,*focus; } Ui_Context;
static void ui_context_restore(Ui_Context *scope)
{ current_app=scope->previous==scope->focus && focused_app!=scope->focus ? focused_app : scope->previous; }
static Ui_Context ui_context_enter(Eflmail_App *value)
{ Ui_Context scope={current_app,focused_app};if (value) current_app=value;return scope; }
#define UI_SCOPE(value) Ui_Context ui_scope __attribute__((cleanup(ui_context_restore)))=ui_context_enter(value)
static Eflmail_App *ui_widget_context(Evas_Object *obj)
{ return obj ? evas_object_data_get(obj,"eflmail-context") : NULL; }
#define UI_WIDGET_SCOPE(obj) UI_SCOPE(ui_widget_context(obj))
typedef struct {
   Eflmail_App *owner;
   Evas_Smart_Cb smart;
   Evas_Object_Event_Cb event;
   void *data;
} Ui_Callback;
static void ui_callback_free(void *data,Evas *canvas,Evas_Object *obj,void *event)
{ (void)canvas;(void)obj;(void)event;free(data); }
static void ui_smart_called(void *data,Evas_Object *obj,void *event)
{
   Ui_Callback *cb=data;Eflmail_App *owner=cb->owner;
   Evas_Smart_Cb callback=cb->smart;void *payload=cb->data;
   UI_SCOPE(owner ? owner : focused_app);
   if (!owner && payload==&primary_app) payload=current_app;
   callback(payload,obj,event);
}
static void ui_event_called(void *data,Evas *canvas,Evas_Object *obj,void *event)
{
   Ui_Callback *cb=data;Eflmail_App *owner=cb->owner;
   Evas_Object_Event_Cb callback=cb->event;void *payload=cb->data;
   UI_SCOPE(owner ? owner : focused_app);
   if (!owner && payload==&primary_app) payload=current_app;
   callback(payload,canvas,obj,event);
}
static void ui_smart_add(Evas_Object *obj,const char *name,Evas_Smart_Cb callback,const void *data)
{
   Ui_Callback *cb=calloc(1,sizeof *cb);if (!cb) return;
   cb->owner=ui_common_callbacks ? NULL : current_app;cb->smart=callback;cb->data=(void *)data;
   evas_object_smart_callback_add(obj,name,ui_smart_called,cb);
   evas_object_event_callback_add(obj,EVAS_CALLBACK_FREE,ui_callback_free,cb);
}
static void ui_event_add(Evas_Object *obj,Evas_Callback_Type type,Evas_Object_Event_Cb callback,const void *data)
{
   Ui_Callback *cb=calloc(1,sizeof *cb);if (!cb) return;
   cb->owner=ui_common_callbacks ? NULL : current_app;cb->event=callback;cb->data=(void *)data;
   evas_object_event_callback_add(obj,type,ui_event_called,cb);
   evas_object_event_callback_add(obj,EVAS_CALLBACK_FREE,ui_callback_free,cb);
}
#define evas_object_smart_callback_add ui_smart_add
#define evas_object_event_callback_add ui_event_add
