#include "../draft.h"
#include "../attachment.h"
#include "../cache.h"
#include "../rich_text.h"
#include <assert.h>
#include <pthread.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* A loaded draft always carries canonical markup that derives back to its
 * plain body; both sides are compared with CRLF and lone CR normalized to LF,
 * matching eflmail_rich_from_plain mapping every line ending to <br>. */
static void markup_roundtrip(const Eflmail_Draft *d)
{
   assert(d->body_markup);
   char *full=eflmail_rich_to_plain(d->body_markup);
   assert(full);
   const char *body=d->body ? d->body : "",*p=full;
   for (;;) {
      char b=*body,t=*p;
      body++;p++;
      if (b=='\r') { b='\n'; if (*body=='\n') body++; }
      if (t=='\r') { t='\n'; if (*p=='\n') p++; }
      assert(b==t);
      if (!b) break;
   }
   free(full);
}
static void same(const Eflmail_Draft *a,const Eflmail_Draft *b)
{
   assert(!strcmp(a->id,b->id));
   const char *x[]={a->from,a->to,a->cc,a->bcc,a->subject,a->body,a->in_reply_to,a->references};
   const char *y[]={b->from,b->to,b->cc,b->bcc,b->subject,b->body,b->in_reply_to,b->references};
   for (unsigned i=0;i<8;i++) assert(y[i] && !strcmp(x[i] ? x[i] : "",y[i]));
   if (a->body_markup) assert(b->body_markup && !strcmp(a->body_markup,b->body_markup));
   markup_roundtrip(b);
   assert(a->attachment_count==b->attachment_count);
   assert(eflmail_attachment_list_equal(a->attachments,a->attachment_count,b->attachments,b->attachment_count));
}
static void rejected_payload(Eflmail_Store *s,const char *account,const char *id,const char *raw,size_t length)
{
   assert(!eflmail_store_local_put(s,account,id,EFLMAIL_LOCAL_DRAFT,raw,length,NULL));
   Eflmail_Draft out={.id="unchanged"};
   assert(eflmail_draft_load(s,account,id,&out)==EFLMAIL_STORE_INVALID);
   assert(!strcmp(out.id,"unchanged") && !out.body);
   void *saved=NULL; size_t n=0;
   assert(!eflmail_store_local_get(s,account,id,EFLMAIL_LOCAL_DRAFT,&saved,&n));
   assert(n==length && !memcmp(saved,raw,n)); free(saved);
}
typedef struct { Eflmail_Store *store; const char *account; Eflmail_Draft *draft; } Other_Thread;
static void *wrong_thread(void *data)
{
   Other_Thread *q=data; Eflmail_Draft_Page page={0}; Eflmail_Draft loaded={0};
   assert(eflmail_draft_save(q->store,q->account,q->draft,NULL)==EFLMAIL_STORE_THREAD);
   assert(eflmail_draft_load(q->store,q->account,q->draft->id,&loaded)==EFLMAIL_STORE_THREAD);
   assert(eflmail_draft_list(q->store,q->account,NULL,&page)==EFLMAIL_STORE_THREAD);
   return NULL;
}
int main(void)
{
   char dir[]="/tmp/eflmail-drafts-XXXXXX",path[512],a[33],b[33],missing[33]="ffffffffffffffffffffffffffffffff";
   assert(mkdtemp(dir)); snprintf(path,sizeof path,"%s/accounts.sqlite",dir);
   Eflmail_Store *s=NULL; assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"draft-one@example.invalid","Synthetic one",a));
   assert(!eflmail_store_google_account(s,"draft-two@example.invalid","Synthetic two",b));
   static unsigned char attachment_bytes[]={0x00,0x01,0x02,0x7f,0xff,'c','a','f',0xc3,0xa9};
   Eflmail_Attachment attachments[]={
      {.name="café notes.txt",.type="text/plain",.data=attachment_bytes,.length=sizeof attachment_bytes},
      {.name="empty.bin",.type="application/octet-stream",.data=NULL,.length=0},
   };
   Eflmail_Draft d={.from="Auteur <draft-one@example.invalid>",.to="unfinished address,",.cc="cc@example.invalid",
      .bcc="private@example.invalid",.in_reply_to="<parent@fixture.invalid>",.references="<root@fixture.invalid> <parent@fixture.invalid>",.subject="Brouillon café — \"quoted\" & <escaped>",.body="Première ligne\n.dot\r\nLast line\\path\t✓",
      .attachments=attachments,.attachment_count=2};
   assert(!eflmail_draft_id_new(d.id)); assert(strlen(d.id)==32);
   char second[33]; assert(!eflmail_draft_id_new(second)); assert(strcmp(d.id,second));
   assert(!eflmail_draft_save(s,a,&d,NULL));
   void *stored=NULL; size_t stored_length=0;
   assert(!eflmail_store_local_get(s,a,d.id,EFLMAIL_LOCAL_DRAFT,&stored,&stored_length));
   assert(stored && strstr(stored,"\"version\":4") && strstr(stored,"\"body_markup\"") &&
      strstr(stored,"\"attachments\"") &&
      strstr(stored,"café notes.txt") && stored_length>sizeof attachment_bytes);
   free(stored);
   Eflmail_Draft read={0}; assert(!eflmail_draft_load(s,a,d.id,&read)); same(&d,&read);
   assert(read.attachment_count==2 && read.attachments[0].length==sizeof attachment_bytes &&
      !memcmp(read.attachments[0].data,attachment_bytes,sizeof attachment_bytes));
   eflmail_draft_clear(&read);
   Eflmail_Draft other=d; other.body="Other account, same identity";
   assert(!eflmail_draft_save(s,b,&other,NULL));
   assert(!eflmail_draft_load(s,a,d.id,&read)); same(&d,&read); eflmail_draft_clear(&read);
   assert(!eflmail_draft_load(s,b,d.id,&read)); same(&other,&read); eflmail_draft_clear(&read);
   assert(eflmail_draft_load(s,missing,d.id,&read)==EFLMAIL_STORE_NOT_FOUND);
   assert(eflmail_draft_save(s,missing,&d,NULL)==EFLMAIL_STORE_NOT_FOUND);
   /* Interrupted saves and locked database preserve the previous committed text. */
   atomic_bool cancel=1; Eflmail_Draft changed=d; changed.body="Uncommitted replacement";
   assert(eflmail_draft_save(s,a,&changed,&cancel)==EFLMAIL_STORE_CANCELLED);
   assert(!eflmail_draft_load(s,a,d.id,&read)); same(&d,&read); eflmail_draft_clear(&read);
   sqlite3 *lock=NULL; assert(sqlite3_open(path,&lock)==SQLITE_OK);
   assert(sqlite3_exec(lock,"BEGIN IMMEDIATE",NULL,NULL,NULL)==SQLITE_OK);
   assert(eflmail_draft_save(s,a,&changed,NULL)==EFLMAIL_STORE_BUSY);
   assert(sqlite3_exec(lock,"ROLLBACK",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(lock);
   assert(!eflmail_draft_load(s,a,d.id,&read)); same(&d,&read); eflmail_draft_clear(&read);
   /* Updating a stable id creates no duplicate. Empty strings remain valid drafts. */
   d.body="Updated and committed\nSecond line"; assert(!eflmail_draft_save(s,a,&d,NULL));
   Eflmail_Draft empty={0}; memcpy(empty.id,second,33); assert(!eflmail_draft_save(s,a,&empty,NULL));
   assert(!eflmail_draft_load(s,a,second,&read)); same(&empty,&read); eflmail_draft_clear(&read);
   Eflmail_Draft_Page page={0}; assert(!eflmail_draft_list(s,a,NULL,&page)); assert(page.count==2 && !page.has_more);
   /* Bounded, stable pagination: no payload hydration and imports excluded. */
   for (unsigned i=0;i<35;i++) {
      Eflmail_Draft row={.subject="Synthetic page"}; snprintf(row.id,sizeof row.id,"%032x",i+1);
      assert(!eflmail_draft_save(s,a,&row,NULL));
   }
   char import_id[33]="eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee";
   assert(!eflmail_store_local_put(s,a,import_id,EFLMAIL_LOCAL_IMPORT,"Imported",8,NULL));
   assert(eflmail_draft_load(s,a,import_id,&read)==EFLMAIL_STORE_NOT_FOUND);
   Eflmail_Draft wrong_kind={0};memcpy(wrong_kind.id,import_id,33);
   assert(eflmail_draft_save(s,a,&wrong_kind,NULL)==EFLMAIL_STORE_INVALID);
   assert(!eflmail_draft_list(s,a,NULL,&page)); assert(page.count==32 && page.has_more);
   char cursor[33];memcpy(cursor,page.ids[31],33);
   Eflmail_Draft_Page next={0};assert(!eflmail_draft_list(s,a,cursor,&next));assert(next.count==5 && !next.has_more);
   for (size_t i=0;i<next.count;i++) assert(strcmp(next.ids[i],cursor)>0);
   assert(!eflmail_draft_list(s,b,NULL,&next));assert(next.count==1 && !next.has_more);
   /* Wrong thread handles cannot touch the database. */
   Other_Thread q={s,a,&d};pthread_t thread;assert(!pthread_create(&thread,NULL,wrong_thread,&q));assert(!pthread_join(thread,NULL));
   /* Invalid fields / malformed future payloads are not silently rewritten. */
   Eflmail_Draft invalid=d; invalid.body="\xff";
   assert(eflmail_draft_save(s,a,&invalid,NULL)==EFLMAIL_STORE_INVALID);
   char *oversized=calloc(EFLMAIL_DRAFT_TEXT_MAX+2u,1);assert(oversized);memset(oversized,'x',EFLMAIL_DRAFT_TEXT_MAX+1u);invalid.body=oversized;
   assert(eflmail_draft_save(s,a,&invalid,NULL)==EFLMAIL_STORE_INVALID);free(oversized);
   rejected_payload(s,a,second,"",0);
   const char *v3head="{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",";
   const char *bad[]={"not json","{}","null","[]",
      "{\"version\":4,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"future\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[]}",
      "{\"version\":1,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":17}",
      "{\"version\":1,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"bad\\u0000tail\"}",
      "{\"version\":1,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"attachments\":[]}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"missing\"}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":{}}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[{\"name\":\"..\\\\evil\",\"type\":\"text/plain\",\"size\":0,\"data\":\"\"}]}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[{\"name\":\"a\",\"type\":\"text/plain; charset=UTF-8\",\"size\":0,\"data\":\"\"}]}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[{\"name\":\"a\",\"type\":\"text/plain\",\"size\":5,\"data\":\"Zm9v\"}]}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[{\"name\":\"a\",\"type\":\"text/plain\",\"size\":1,\"data\":\"Zh==\"}]}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[],\"extra\":true}",
      "{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[{\"name\":\"a\",\"type\":\"text/plain\",\"size\":0,\"data\":\"\",\"extra\":true}]}",
      "{\"version\":4,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"\",\"body_markup\":\"<B>x</B>\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[]}",
      "{\"version\":4,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"\",\"body\":\"x\",\"body_markup\":\"<b>y</b>\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[]}"};
   for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) rejected_payload(s,a,second,bad[i],strlen(bad[i]));
   char many_json[8192];
   size_t used=snprintf(many_json,sizeof many_json,"%s\"attachments\":[",v3head);
   assert(used<sizeof many_json);
   for (unsigned i=0;i<11;i++) {
      int n=snprintf(many_json+used,sizeof many_json-used,
         "%s{\"name\":\"a\",\"type\":\"text/plain\",\"size\":0,\"data\":\"\"}",i?",":"");
      assert(n>0 && used+(size_t)n<sizeof many_json);
      used+=(size_t)n;
   }
   assert(used+3<sizeof many_json);
   memcpy(many_json+used,"]}",3);used+=2;
   rejected_payload(s,a,second,many_json,used);
   const char empty_v3[]="{\"version\":3,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"Empty v3\",\"body\":\"\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[]}";
   assert(!eflmail_store_local_put(s,a,second,EFLMAIL_LOCAL_DRAFT,empty_v3,sizeof empty_v3-1,NULL));
   assert(!eflmail_draft_load(s,a,second,&read));assert(!strcmp(read.body,"") && !read.attachment_count && !read.attachments);
   eflmail_draft_clear(&read);
   const char legacy[]="{\"version\":1,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"Old draft\",\"body\":\"Legacy text\"}";
   assert(!eflmail_store_local_put(s,a,second,EFLMAIL_LOCAL_DRAFT,legacy,sizeof legacy-1,NULL));
   assert(!eflmail_draft_load(s,a,second,&read));assert(!strcmp(read.body,"Legacy text") && !*read.in_reply_to && !*read.references);eflmail_draft_clear(&read);
   Eflmail_Draft too_many={0};memcpy(too_many.id,second,33);
   Eflmail_Attachment eleven[11];memset(eleven,0,sizeof eleven);
   for (unsigned i=0;i<11;i++) { eleven[i].name="a";eleven[i].type="text/plain"; }
   too_many.attachments=eleven;too_many.attachment_count=11;
   assert(eflmail_draft_save(s,a,&too_many,NULL)==EFLMAIL_STORE_INVALID);
   unsigned char one_byte=0;
   Eflmail_Attachment too_large={.name="large",.type="application/octet-stream",.data=&one_byte,
      .length=EFLMAIL_ATTACHMENT_FILE_MAX+1};
   too_many.attachments=&too_large;too_many.attachment_count=1;
   assert(eflmail_draft_save(s,a,&too_many,NULL)==EFLMAIL_STORE_INVALID);
   Eflmail_Attachment too_big_total[2]={
      {.name="six",.type="application/octet-stream",.data=&one_byte,.length=6u*1024u*1024u},
      {.name="five",.type="application/octet-stream",.data=&one_byte,.length=5u*1024u*1024u},
   };
   too_many.attachments=too_big_total;too_many.attachment_count=2;
   assert(eflmail_draft_save(s,a,&too_many,NULL)==EFLMAIL_STORE_INVALID);
   invalid=d;invalid.references="<ok@host>\r\nBcc: other@example.invalid";assert(eflmail_draft_save(s,a,&invalid,NULL)==EFLMAIL_STORE_INVALID);
   assert(!eflmail_draft_save(s,a,&empty,NULL));
   assert(eflmail_draft_list(s,a,"bad-id",&page)==EFLMAIL_STORE_INVALID);
   /* Actual restart and eviction: durable drafts and private recipients survive. */
   assert(!eflmail_store_cache_budget(s,a,1,NULL));assert(!eflmail_store_cache_clear(s,a,NULL));
   assert(!eflmail_store_close(s));s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_draft_load(s,a,d.id,&read));same(&d,&read);eflmail_draft_clear(&read);
   assert(!eflmail_draft_load(s,b,d.id,&read));same(&other,&read);eflmail_draft_clear(&read);
   assert(!eflmail_draft_list(s,a,NULL,&page));assert(page.count==32 && page.has_more);
   /* Version 4 stores the canonical rich markup next to the exact plain body. */
   Eflmail_Draft rich={.from="Rich <rich@example.invalid>",.to="to@example.invalid",.cc="",.bcc="",
      .subject="Rich café & <markup>",.body="Bold café & more\nSecond line",
      .body_markup="<b>Bold</b> café &amp; more<br>Second <em>line</em>"};
   assert(!eflmail_draft_id_new(rich.id));
   assert(!eflmail_draft_save(s,a,&rich,NULL));
   void *rich_raw=NULL; size_t rich_length=0;
   assert(!eflmail_store_local_get(s,a,rich.id,EFLMAIL_LOCAL_DRAFT,&rich_raw,&rich_length));
   assert(rich_raw && strstr(rich_raw,"\"version\":4") && strstr(rich_raw,"\"body_markup\""));
   free(rich_raw);
   Eflmail_Draft rich_read={0};
   assert(!eflmail_draft_load(s,a,rich.id,&rich_read));
   assert(!strcmp(rich_read.body,rich.body) && !strcmp(rich_read.body_markup,rich.body_markup));
   eflmail_draft_clear(&rich_read);
   Eflmail_Draft mismatch=rich; mismatch.body="Different plain";
   assert(eflmail_draft_save(s,a,&mismatch,NULL)==EFLMAIL_STORE_INVALID);
   /* Drafts written before the <em>/<link> canonical renames stay readable and
    * are canonicalized on the next save. */
   const char legacy_markup[]="{\"version\":4,\"from\":\"\",\"to\":\"\",\"cc\":\"\",\"bcc\":\"\",\"subject\":\"Legacy markup\",\"body\":\"Bold old\",\"body_markup\":\"<b>Bold</b> <i>old</i>\",\"in_reply_to\":\"\",\"references\":\"\",\"attachments\":[]}";
   assert(!eflmail_store_local_put(s,a,second,EFLMAIL_LOCAL_DRAFT,legacy_markup,sizeof legacy_markup-1,NULL));
   assert(!eflmail_draft_load(s,a,second,&read));
   assert(!strcmp(read.body,"Bold old") && !strcmp(read.body_markup,"<b>Bold</b> <i>old</i>"));
   markup_roundtrip(&read);
   assert(!eflmail_draft_save(s,a,&read,NULL));
   eflmail_draft_clear(&read);
   assert(!eflmail_draft_load(s,a,second,&read));
   assert(!strcmp(read.body_markup,"<b>Bold</b> <em>old</em>"));
   markup_roundtrip(&read);eflmail_draft_clear(&read);
   /* Legacy compatibility: lone CR, CRLF and LF all map to <br> markup, the
    * plain body is preserved exactly, and large plain bodies keep their
    * v1-v3 budget with the derived markup bounded separately. */
   Eflmail_Draft endings={.subject="Line endings",.body="First\rSecond\r\nThird\nEnd"};
   assert(!eflmail_draft_id_new(endings.id));
   assert(!eflmail_draft_save(s,a,&endings,NULL));
   Eflmail_Draft endings_read={0};
   assert(!eflmail_draft_load(s,a,endings.id,&endings_read));
   assert(!strcmp(endings_read.body,endings.body) &&
      !strcmp(endings_read.body_markup,"First<br>Second<br>Third<br>End"));
   markup_roundtrip(&endings_read);eflmail_draft_clear(&endings_read);
   size_t plain_n=5u*1024u*1024u,escaped_n=2u*1024u*1024u;
   char *xs=malloc(plain_n+1);assert(xs);memset(xs,'x',plain_n);xs[plain_n]=0;
   Eflmail_Draft large={.subject="Large legacy body",.body=xs};
   assert(!eflmail_draft_id_new(large.id));
   assert(!eflmail_draft_save(s,a,&large,NULL));
   Eflmail_Draft large_read={0};
   assert(!eflmail_draft_load(s,a,large.id,&large_read));
   assert(!strcmp(large_read.body,xs) && !strcmp(large_read.body_markup,xs));
   assert(!eflmail_draft_save(s,a,&large_read,NULL));
   markup_roundtrip(&large_read);eflmail_draft_clear(&large_read);free(xs);
   char *ands=malloc(escaped_n+1);assert(ands);memset(ands,'&',escaped_n);ands[escaped_n]=0;
   Eflmail_Draft escaped={.subject="Escaped legacy body",.body=ands};
   assert(!eflmail_draft_id_new(escaped.id));
   assert(!eflmail_draft_save(s,a,&escaped,NULL));
   Eflmail_Draft escaped_read={0};
   assert(!eflmail_draft_load(s,a,escaped.id,&escaped_read));
   assert(!strcmp(escaped_read.body,ands) && strlen(escaped_read.body_markup)==5u*escaped_n);
   markup_roundtrip(&escaped_read);
   assert(!eflmail_draft_save(s,a,&escaped_read,NULL));
   eflmail_draft_clear(&escaped_read);free(ands);
   /* v5 keeps a separate immutable signature snapshot; body edits and legacy
    * v1-v4 compatibility are unchanged. Sender mismatch never overwrites it. */
   Eflmail_Draft signed_draft={.from="draft-one@example.invalid",.to="unfinished",.body="Own text",.body_markup="Own text"};
   assert(!eflmail_draft_id_new(signed_draft.id));
   signed_draft.signature.identity=strdup("draft-one@example.invalid");signed_draft.signature.html=strdup("<div>Signature</div>");signed_draft.signature.plain=strdup("Signature");
   assert(eflmail_signature_valid(&signed_draft.signature));assert(!eflmail_draft_save(s,a,&signed_draft,NULL));
   Eflmail_Draft signed_read={0};assert(!eflmail_draft_load(s,a,signed_draft.id,&signed_read));
   assert(!strcmp(signed_read.body,"Own text") && eflmail_signature_equal(&signed_read.signature,&signed_draft.signature));eflmail_draft_clear(&signed_read);
   signed_draft.from="draft-two@example.invalid";assert(eflmail_draft_save(s,a,&signed_draft,NULL)==EFLMAIL_STORE_INVALID);
   assert(!eflmail_store_close(s));s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_draft_load(s,a,signed_draft.id,&signed_read) && !strcmp(signed_read.signature.plain,"Signature"));eflmail_draft_clear(&signed_read);
   eflmail_signature_clear(&signed_draft.signature);
   assert(!eflmail_store_close(s));unlink(path);rmdir(dir);return 0;
}
