/* OpenSSL memory BIOs over Ecore TCP: EFL's legacy TLS backend omits SNI.
 * Socket ownership, scheduling and queued writes remain with Ecore_Con. */
static void imap_tls_clear(Eflmail_Connection *conn)
{
   SSL_free(conn->tls); conn->tls=NULL;
   SSL_CTX_free(conn->tls_context); conn->tls_context=NULL;
}
static int imap_tls_prepare(Eflmail_Connection *conn)
{
   imap_tls_clear(conn);
   conn->tls_context=SSL_CTX_new(TLS_client_method());
   if (!conn->tls_context) return -1;
   SSL_CTX_set_verify(conn->tls_context,SSL_VERIFY_PEER,NULL);
   if (!SSL_CTX_set_min_proto_version(conn->tls_context,TLS1_2_VERSION) ||
       !(conn->ca_file ? SSL_CTX_load_verify_locations(conn->tls_context,conn->ca_file,NULL) :
                        SSL_CTX_set_default_verify_paths(conn->tls_context))) return -1;
   conn->tls=SSL_new(conn->tls_context);
   if (!conn->tls) return -1;
   unsigned char ip[16];
   int numeric=inet_pton(AF_INET,conn->host,ip)==1 || inet_pton(AF_INET6,conn->host,ip)==1;
   X509_VERIFY_PARAM *verify=SSL_get0_param(conn->tls);
   X509_VERIFY_PARAM_set_hostflags(verify,X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
   if (numeric) {
      if (!X509_VERIFY_PARAM_set1_ip_asc(verify,conn->host)) return -1;
   } else if (!SSL_set_tlsext_host_name(conn->tls,conn->host) || !X509_VERIFY_PARAM_set1_host(verify,conn->host,0)) return -1;
   BIO *input=BIO_new(BIO_s_mem()),*output=BIO_new(BIO_s_mem());
   if (!input || !output) { BIO_free(input); BIO_free(output); return -1; }
   BIO_set_mem_eof_return(input,-1); BIO_set_mem_eof_return(output,-1);
   SSL_set_bio(conn->tls,input,output); SSL_set_connect_state(conn->tls);
   return 0;
}
static int imap_tls_flush(Eflmail_Connection *conn)
{
   char buffer[16384]; int n;
   BIO *output=SSL_get_wbio(conn->tls);
   while ((n=BIO_read(output,buffer,sizeof buffer))>0)
      if (!conn->svr || ecore_con_server_send(conn->svr,buffer,n)!=n) return -1;
   return 0;
}
static void imap_tls_error(Eflmail_Connection *conn)
{
   long result=SSL_get_verify_result(conn->tls);
   if (result!=X509_V_OK) {
      char message[256]; snprintf(message,sizeof message,"TLS certificate verification failed: %s",X509_verify_cert_error_string(result));
      fail(conn,message);
   } else fail(conn,"IMAP TLS handshake or encrypted stream failed");
}
static int imap_tls_send(Eflmail_Connection *conn,const char *data,int length)
{
   if (!conn->tls || !SSL_is_init_finished(conn->tls)) return -1;
   ERR_clear_error();
   int n=SSL_write(conn->tls,data,length);
   return n==length && !imap_tls_flush(conn) ? n : -1;
}
static void imap_tls_receive(Eflmail_Connection *conn,const void *data,int length)
{
   ERR_clear_error();
   if (length && BIO_write(SSL_get_rbio(conn->tls),data,length)!=length) { fail(conn,"Could not buffer IMAP TLS data"); return; }
   if (!SSL_is_init_finished(conn->tls)) {
      int n=SSL_do_handshake(conn->tls),error=n==1 ? SSL_ERROR_NONE : SSL_get_error(conn->tls,n);
      if (imap_tls_flush(conn)) { fail(conn,"Could not queue IMAP TLS data"); return; }
      if (error!=SSL_ERROR_NONE && error!=SSL_ERROR_WANT_READ) { imap_tls_error(conn); return; }
      if (error==SSL_ERROR_WANT_READ) return;
      conn->state=ST_GREETING;
      set_status(conn,"TLS verified — waiting for greeting");
   }
   while (conn->svr && conn->state!=ST_FAILED) {
      char plain[16384]; ERR_clear_error();
      int n=SSL_read(conn->tls,plain,sizeof plain),error=n>0 ? SSL_ERROR_NONE : SSL_get_error(conn->tls,n);
      if (imap_tls_flush(conn)) { fail(conn,"Could not queue IMAP TLS data"); return; }
      if (n>0) { imap_plain_receive(conn,plain,n); explicit_bzero(plain,(size_t)n); }
      else if (error==SSL_ERROR_WANT_READ) return;
      else if (error==SSL_ERROR_ZERO_RETURN) { transient_fail(conn,"TLS connection closed"); return; }
      else { imap_tls_error(conn); return; }
   }
}
