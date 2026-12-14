#include "../recipients.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
int main(void)
{
 Eflmail_Recipients r={0};char *error=NULL;
 assert(!eflmail_recipients_parse("Auteur <from@EXAMPLE.invalid>","\"Doe, Jane\" <jane@EXAMPLE.invalid>, autre@example.invalid","jane@example.invalid, cc@example.invalid","cc@example.invalid; secret@example.invalid",&r,&error));
 assert(r.count==4 && r.to.count==2 && r.cc.count==1 && r.bcc.count==1 && !strcmp(r.from.address,"from@example.invalid"));
 assert(!strcmp(r.to.rows[0].name,"Doe, Jane"));char *display=eflmail_address_list_format(&r.to);assert(display && strstr(display,"\"Doe, Jane\""));
 Eflmail_Address_List round={0};assert(!eflmail_address_list_parse(display,&round,&error) && round.count==2);free(display);eflmail_address_list_clear(&round);
 char *header=eflmail_address_list_header(&r.to);assert(header && strstr(header,"=?UTF-8?B?") && strstr(header,"<jane@example.invalid>"));free(header);eflmail_recipients_clear(&r);
 assert(!eflmail_recipients_parse("a@example.invalid",NULL,NULL,"hidden@example.invalid",&r,&error));assert(!r.to.count && r.bcc.count==1 && r.count==1);eflmail_recipients_clear(&r);
 assert(!eflmail_address_list_parse("Élodie <user@bücher.example> (a comment, ignored)",&round,&error));assert(!strcmp(round.rows[0].address,"user@xn--bcher-kva.example"));eflmail_address_list_clear(&round);
 assert(!eflmail_address_list_parse("User@example.invalid, user@EXAMPLE.invalid",&round,&error) && round.count==2);eflmail_address_list_clear(&round);
 assert(!eflmail_address_list_parse("a@example.invalid,a@EXAMPLE.invalid",&round,&error) && round.count==1);eflmail_address_list_clear(&round);
 const char *invalid[]={"bad","@example.invalid","a@","a@@x","a..b@example.invalid",".a@example.invalid","a.@example.invalid","a@-example.invalid","a@example-.invalid","a@example..invalid","a@example.invalid,","a@example.invalid,,b@example.invalid","Friends:a@example.invalid;","a@[127.0.0.1]","é@example.invalid","\"a b\"@example.invalid","\"Unclosed <a@example.invalid>","Name <a@example.invalid> suffix","Name <a@example.invalid>>","a@example.invalid\r\nBcc: other@example.invalid","a@example.invalid\n","A\tB <a@example.invalid>","a@example.invalid (unclosed","a@example.invalid )","a@example.invalid; ;b@example.invalid"};
 for (size_t i=0;i<sizeof invalid/sizeof invalid[0];i++) { Eflmail_Address_List unchanged={.count=7};assert(eflmail_address_list_parse(invalid[i],&unchanged,&error)<0);assert(error && unchanged.count==7);free(error);error=NULL; }
 assert(eflmail_recipients_parse("a@example.invalid,b@example.invalid","a@example.invalid",NULL,NULL,&r,&error)<0);free(error);error=NULL;
 assert(eflmail_recipients_parse("a@example.invalid",NULL,NULL,NULL,&r,&error)<0);free(error);error=NULL;
 char many[8192]="";for(int i=0;i<101;i++) { char one[64];snprintf(one,sizeof one,"%su%d@example.invalid",i ? "," : "",i);strcat(many,one); }
 assert(eflmail_address_list_parse(many,&round,&error)<0);free(error);error=NULL;
 Eflmail_Address_List unsafe={.count=1,.rows={{.name="bad\nname",.address="a@example.invalid"}}};assert(!eflmail_address_list_header(&unsafe));
 puts("recipient parsing, bounds, Unicode, deduplication and injection checks passed");return 0;
}
