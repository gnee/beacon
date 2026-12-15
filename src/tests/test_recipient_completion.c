#include "../recipient_completion.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static void query(const char *text,size_t cursor,const char *expected)
{
   Eflmail_Completion_Context c={0};assert(!eflmail_completion_context(text,cursor,&c));
   if (strcmp(c.query,expected)) fprintf(stderr,"Query for %s at %zu: got [%s] expected [%s]\n",text,cursor,c.query,expected);
   assert(!strcmp(c.query,expected));eflmail_completion_context_clear(&c);
}
static void complete(const char *text,size_t cursor,const char *name,const char *email,const char *expected)
{
   char *out=NULL,*error=NULL;size_t next=0;
   assert(!eflmail_completion_apply(text,cursor,name,email,&out,&next,&error) && !error);
   assert(!strcmp(out,expected) && next<=strlen(out));free(out);
}
int main(void)
{
   query("alice@example.invalid; jo",strlen("alice@example.invalid; jo"),"jo");
   const char *quoted="\"Doe, Jane\" <jane@example.invalid>,  Al";
   query(quoted,strlen(quoted),"Al");
   query("\"Doe, Ja",8,"Doe, Ja");
   query("\"Al<ice",7,"Al<ice");
   query("Alice <ali",10,"ali");
   query("a@example.invalid, Élo",strlen("a@example.invalid, Élo"),"Élo");
   const char *middle="a@example.invalid, Jo, z@example.invalid";
   complete(middle,strlen("a@example.invalid, Jo"),"Doe, Jane","Jane@EXAMPLE.invalid",
      "a@example.invalid, \"Doe, Jane\" <Jane@example.invalid>, z@example.invalid");
   complete("Élo",strlen("Élo"),"Élodie \"Q\"","Elodie@example.invalid","\"Élodie \\\"Q\\\"\" <Elodie@example.invalid>");
   complete("alice@example.invalid, ali",strlen("alice@example.invalid, ali"),"Alice","alice@example.invalid","alice@example.invalid");
   complete("jo",2,"","j@example.invalid","j@example.invalid");
   const char *comment="a@example.invalid (work, team), jo";
   complete(comment,strlen(comment),"Joe","j@example.invalid","a@example.invalid (work, team), \"Joe\" <j@example.invalid>");
   char *out=(char *)"unchanged",*error=NULL;size_t cursor=123;
   assert(eflmail_completion_apply("bad unfinished, jo",18,"Joe","j@example.invalid",&out,&cursor,&error)<0);
   assert(!strcmp(out,"unchanged") && cursor==123 && error);free(error);error=NULL;
   assert(eflmail_completion_apply("jo",2,"Joe","j@example.invalid, attacker@example.invalid",&out,&cursor,&error)<0);free(error);error=NULL;
   assert(eflmail_completion_apply("jo",2,"Joe","j@example.invalid, j@example.invalid",&out,&cursor,&error)<0);free(error);error=NULL;
   assert(eflmail_completion_apply("jo",2,"Bad\nname","j@example.invalid",&out,&cursor,&error)<0);free(error);error=NULL;
   assert(eflmail_completion_apply("jo",2,"Joe","j@example.invalid\r\nBcc: other@example.invalid",&out,&cursor,&error)<0);free(error);
   Eflmail_Completion_Context context={0};assert(eflmail_completion_context("é",1,&context)<0);
   assert(eflmail_completion_context("bad\n",4,&context)<0);
   char a[33],b[33],shared[33],again[33];
   assert(!eflmail_contact_book_id("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",0,a));
   assert(!eflmail_contact_book_id("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",0,b));assert(strcmp(a,b));
   assert(!eflmail_contact_book_id(NULL,1,shared));assert(!eflmail_contact_book_id("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",1,again));
   assert(!strcmp(shared,again) && strcmp(a,shared) && strcmp(b,shared));
   assert(eflmail_contact_book_id(NULL,0,again)<0);return 0;
}
