#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *
xstrdup(const char *s)
{
   char *r = strdup(s);
   if (!r) abort();
   return r;
}

/* In-place trim of spaces/tabs/CR; returns pointer to trimmed start. */
static char *
trim(char *s)
{
   char *end;
   while (*s == ' ' || *s == '\t' || *s == '\r') s++;
   end = s + strlen(s);
   while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
      end--;
   *end = '\0';
   return s;
}

static void
set_err(char **err, const char *fmt, const char *line, const char *key)
{
   char buf[512];
   if (fmt)
      snprintf(buf, sizeof buf, fmt, line, key);
   else
      snprintf(buf, sizeof buf, "%s", key);
   if (err) *err = xstrdup(buf);
}

void
eflmail_account_init(Eflmail_Account *acc)
{
   memset(acc, 0, sizeof *acc);
   acc->imap_port = 993;
   acc->imap_tls = 1;
   acc->smtp_port = 465;
   acc->smtp_tls = 1;
}

void
eflmail_account_free(Eflmail_Account *acc)
{
   if (!acc) return;
   free(acc->name);
   free(acc->imap_host);
   free(acc->smtp_host);
   free(acc->username);
   if (acc->password) explicit_bzero(acc->password,strlen(acc->password));
   free(acc->password);
   memset(acc, 0, sizeof *acc);
}

static int
parse_int(const char *v, int min, int max)
{
   char *end = NULL;
   long n;
   if (!v || !*v) return -1;
   n = strtol(v, &end, 10);
   if (!end || *end != '\0') return -1;
   if (n < min || n > max) return -1;
   return (int)n;
}

static int
parse_bool(const char *v)
{
   if (!strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcmp(v, "1"))
      return 1;
   if (!strcasecmp(v, "false") || !strcasecmp(v, "no") || !strcmp(v, "0"))
      return 0;
   return -1;
}

/* Managed profiles encode only to preserve literal #/whitespace. Protection
 * comes from the existing private directory/file permissions, not base64. */
static char *decode_password(const char *text)
{
   const char *alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   size_t n=strlen(text),used=0;if (n%4 || n>87384) return NULL;
   char *out=malloc(n/4*3+1);if (!out) return NULL;
   for (size_t i=0;i<n;i+=4) {
      unsigned value[4];
      for (size_t k=0;k<4;k++) {
         const char *p=strchr(alphabet,text[i+k]);
         if (text[i+k]=='=') value[k]=64;
         else if (p) value[k]=(unsigned)(p-alphabet);
         else goto invalid;
      }
      if (value[0]>=64 || value[1]>=64 || (value[2]==64 && value[3]!=64) ||
          ((value[2]==64 || value[3]==64) && i+4!=n) ||
          (value[2]==64 && (value[1]&15)) || (value[3]==64 && value[2]!=64 && (value[2]&3))) goto invalid;
      out[used++]=(char)((value[0]<<2)|(value[1]>>4));
      if (value[2]!=64) out[used++]=(char)((value[1]<<4)|(value[2]>>2));
      if (value[3]!=64) out[used++]=(char)((value[2]<<6)|value[3]);
   }
   if (memchr(out,0,used)) goto invalid;
   out[used]=0;return out;
invalid:
   explicit_bzero(out,n/4*3+1);free(out);return NULL;
}

static int
set_field(Eflmail_Account *acc, const char *key, const char *val,
          char **err)
{
   if (!strcmp(key, "name"))
   {
      if (!*val) { set_err(err, "empty value for 'name'", "", key); return -1; }
      free(acc->name);
      acc->name = xstrdup(val);
   }
   else if (!strcmp(key, "imap_host"))
   {
      if (!*val) { set_err(err, "empty value for 'imap_host'", "", key); return -1; }
      free(acc->imap_host);
      acc->imap_host = xstrdup(val);
   }
   else if (!strcmp(key, "smtp_host"))
   {
      if (!*val) { set_err(err, "empty value for 'smtp_host'", "", key); return -1; }
      free(acc->smtp_host);
      acc->smtp_host = xstrdup(val);
   }
   else if (!strcmp(key, "username"))
   {
      if (!*val) { set_err(err, "empty value for 'username'", "", key); return -1; }
      free(acc->username);
      acc->username = xstrdup(val);
   }
   else if (!strcmp(key,"password_base64"))
   {
      char *decoded=decode_password(val);
      if (!decoded) { set_err(err,"Invalid encoded password","","");return -1; }
      if (acc->password) explicit_bzero(acc->password,strlen(acc->password));
      free(acc->password);acc->password=decoded;
   }
   else if (!strcmp(key, "password"))
   {
      if (acc->password) explicit_bzero(acc->password,strlen(acc->password));
      free(acc->password);
      acc->password = xstrdup(val);
   }
   else if (!strcmp(key, "imap_port"))
   {
      int n = parse_int(val, 1, 65535);
      if (n < 0) { set_err(err, "invalid 'imap_port' value '%s'", val, ""); return -1; }
      acc->imap_port = n;
   }
   else if (!strcmp(key, "smtp_port"))
   {
      int n = parse_int(val, 1, 65535);
      if (n < 0) { set_err(err, "invalid 'smtp_port' value '%s'", val, ""); return -1; }
      acc->smtp_port = n;
   }
   else if (!strcmp(key, "imap_tls"))
   {
      int b = parse_bool(val);
      if (b < 0) { set_err(err, "invalid 'imap_tls' value '%s'", val, ""); return -1; }
      acc->imap_tls = b;
   }
   else if (!strcmp(key, "smtp_tls"))
   {
      int b = parse_bool(val);
      if (b < 0) { set_err(err, "invalid 'smtp_tls' value '%s'", val, ""); return -1; }
      acc->smtp_tls = b;
   }
   /* unknown keys are ignored */

   return 0;
}

int
eflmail_config_parse_text(const char *text, Eflmail_Account *acc, char **err)
{
   const char *p = text;
   int rc = 0;

   eflmail_account_init(acc);
   if (err) *err = NULL;

   while (*p)
   {
      const char *eol = strchr(p, '\n');
      size_t len = eol ? (size_t)(eol - p) : strlen(p);
      char *line = strndup(p, len);
      char *eq, *key, *val;

      if (!line) { rc = -1; if (err && !*err) *err = xstrdup("out of memory"); break; }

      /* raw keeps the allocation base; trim() may shift line inward */
      char *raw = line;

      /* strip trailing comment and whitespace */
      {
         char *hash = strchr(line, '#');
         if (hash) *hash = '\0';
      }
      line = trim(line);

      if (*line)
      {
         eq = strchr(line, '=');
         if (!eq)
         {
            char msg[600];
            snprintf(msg, sizeof msg, "missing '=' in line: %s", line);
            if (err) *err = xstrdup(msg);
            rc = -1;
            free(raw);
            break;
         }
         *eq = '\0';
         key = trim(line);
         val = trim(eq + 1);

         if (!*key)
         {
            set_err(err, "empty key in line: %s", line, key);
            rc = -1;
            free(raw);
            break;
         }
         if (set_field(acc, key, val, err) < 0)
         {
            rc = -1;
            free(raw);
            break;
         }
      }
      free(raw);
      if (!eol) break;
      p = eol + 1;
   }

   if (rc == 0)
   {
      if (!acc->name || !acc->imap_host || !acc->smtp_host || !acc->username)
      {
         set_err(err, "missing required key (name, imap_host, smtp_host, "
                      "username)", "", "");
         rc = -1;
      }
   }
   return rc;
}

int
eflmail_config_parse_file(const char *path, Eflmail_Account *acc, char **err)
{
   FILE *f = fopen(path, "r");
   char *buf = NULL;
   size_t cap = 0, used = 0;
   int rc;

   if (!f)
   {
      char msg[600];
      snprintf(msg, sizeof msg, "cannot open config file '%s'", path);
      if (err) *err = xstrdup(msg);
      return -1;
   }

   cap = 4096;
   buf = malloc(cap);
   if (!buf) { fclose(f); if (err) *err = xstrdup("out of memory"); return -1; }

   for (;;)
   {
      char chunk[1024];
      size_t n = fread(chunk, 1, sizeof chunk, f);
      if (used + n + 1 > cap)
      {
         char *nb;
         cap = (used + n + 1) * 2;
         nb = realloc(buf, cap);
         if (!nb) { free(buf); fclose(f); if (err) *err = xstrdup("out of memory"); return -1; }
         buf = nb;
      }
      memcpy(buf + used, chunk, n);
      used += n;
      if (n < sizeof chunk) break;
   }
   buf[used] = '\0';
   fclose(f);

   rc = eflmail_config_parse_text(buf, acc, err);
   free(buf);
   return rc;
}