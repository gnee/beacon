/* Verified TLS over Ecore TCP, matching the established IMAP transport policy.
 * Avoid the legacy Ecore TLS backend: DNS SNI and default roots are explicit. */
static int smtp_tls_prepare(Eflmail_Smtp *s,const char *ca)
{
   s->tls_context=SSL_CTX_new(TLS_client_method());
   if (!s->tls_context) return -1;
   SSL_CTX_set_verify(s->tls_context,SSL_VERIFY_PEER,NULL);
   if (!SSL_CTX_set_min_proto_version(s->tls_context,TLS1_2_VERSION) ||
       !(ca ? SSL_CTX_load_verify_locations(s->tls_context,ca,NULL) : SSL_CTX_set_default_verify_paths(s->tls_context))) return -1;
   s->ssl=SSL_new(s->tls_context);if (!s->ssl) return -1;
   unsigned char ip[16];int numeric=inet_pton(AF_INET,s->host,ip)==1 || inet_pton(AF_INET6,s->host,ip)==1;
   X509_VERIFY_PARAM *verify=SSL_get0_param(s->ssl);
   X509_VERIFY_PARAM_set_hostflags(verify,X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
   if (numeric) {
      if (!X509_VERIFY_PARAM_set1_ip_asc(verify,s->host)) return -1;
   } else if (!SSL_set_tlsext_host_name(s->ssl,s->host) || !X509_VERIFY_PARAM_set1_host(verify,s->host,0)) return -1;
   BIO *input=BIO_new(BIO_s_mem()),*output=BIO_new(BIO_s_mem());
   if (!input || !output) { BIO_free(input);BIO_free(output);return -1; }
   BIO_set_mem_eof_return(input,-1);BIO_set_mem_eof_return(output,-1);
   SSL_set_bio(s->ssl,input,output);SSL_set_connect_state(s->ssl);return 0;
}
static int smtp_tls_flush(Eflmail_Smtp *s)
{
   char bytes[16384];int n;
   while ((n=BIO_read(SSL_get_wbio(s->ssl),bytes,sizeof bytes))>0)
      if (!s->server || ecore_con_server_send(s->server,bytes,n)!=n) return -1;
   return 0;
}
static void smtp_tls_error(Eflmail_Smtp *s)
{
   long result=SSL_get_verify_result(s->ssl);
   if (result!=X509_V_OK) {
      char text[256];snprintf(text,sizeof text,"SMTP TLS certificate verification failed: %s",X509_verify_cert_error_string(result));
      finish(s,0,text);
   } else finish(s,0,"SMTP TLS handshake or encrypted stream failed");
}
static int smtp_tls_send(Eflmail_Smtp *s,const char *data,int length)
{
   if (!s->ssl || !SSL_is_init_finished(s->ssl)) return -1;
   ERR_clear_error();int n=SSL_write(s->ssl,data,length);
   return n==length && !smtp_tls_flush(s) ? n : -1;
}
static void smtp_tls_receive(Eflmail_Smtp *s,const void *bytes,int length)
{
   ERR_clear_error();
   if (length && BIO_write(SSL_get_rbio(s->ssl),bytes,length)!=length) { finish(s,0,"Could not buffer SMTP TLS data");return; }
   if (!SSL_is_init_finished(s->ssl)) {
      int n=SSL_do_handshake(s->ssl),error=n==1 ? SSL_ERROR_NONE : SSL_get_error(s->ssl,n);
      if (smtp_tls_flush(s)) { finish(s,0,"Could not queue SMTP TLS data");return; }
      if (error!=SSL_ERROR_NONE && error!=SSL_ERROR_WANT_READ) { smtp_tls_error(s);return; }
      if (error==SSL_ERROR_WANT_READ) return;
      status(s,"SMTP TLS verified — waiting for greeting");
   }
   while (s->server && s->state!=FINISHED) {
      char plain[16384];ERR_clear_error();
      int n=SSL_read(s->ssl,plain,sizeof plain),error=n>0 ? SSL_ERROR_NONE : SSL_get_error(s->ssl,n);
      if (smtp_tls_flush(s)) { finish(s,0,"Could not queue SMTP TLS data");return; }
      if (n>0) { smtp_plain_receive(s,plain,(size_t)n);explicit_bzero(plain,(size_t)n); }
      else if (error==SSL_ERROR_WANT_READ) return;
      else if (error==SSL_ERROR_ZERO_RETURN) { finish(s,0,lost_message(s));return; }
      else { smtp_tls_error(s);return; }
   }
}
