/*
**  various utility routines for mailsend
**
**
**  Development History:
**      who                  when           why
**      muquit@muquit.com    Mar-26-2001    first cut
*/

#include "mailsend.h"
#include "copyright.h"

#define DAY_MIN     (24 * HOUR_MIN) /* minutes in a day */
#define HOUR_MIN    60      /* minutes in an hour */
#define MIN_SEC     60      /* seconds in a minute */

static struct _MimeType 
{
    char
        *ext,
        *val;
} s_mime_type[] =
{
#include "mime_types.h"
};


/*
** returns a positive number if the file descriptor is connected to
** console. 0 if not
*/
int isInConsole(int fd)
{
    int
        rc;
    rc=_isatty(fd);
    return (rc);
}

int isInteractive(void)
{
#ifdef WINNT
        if (isInConsole(_fileno(stdout)))
            return(1);
        else
            return(0);
#else
        if (isatty(fileno(stdout)))
            return(1);
        else
            return(0);
#endif /* ! WINNT */
 
    return(0);

}

/*
** arg: type
** at this time valid types are: "base64", "none"
*/
int get_encoding_type(const char *type)
{
    if (type == NULL || *type == '\0')
    {
        return ENCODE_BASE64;
    }
    if (strncmp("base64", type, 6) == 0)
    {
        return ENCODE_BASE64;
    }
    else if (strncmp("none", type, 4) == 0)
    {
        return ENCODE_NONE;
    }

    return ENCODE_BASE64;
}

int get_content_disposition(const char *disposition)
{
    if (disposition == NULL || *disposition == '\0')
    {
        return CONTENT_DISPOSITION_ATTACHMENT;
    }
    if (strncmp("attachment", disposition, 10) == 0)
    {
        return CONTENT_DISPOSITION_ATTACHMENT;
    }
    else if (strncmp("inline", disposition, 6) == 0)
    {
        return CONTENT_DISPOSITION_INLINE;
    }
    return CONTENT_DISPOSITION_ATTACHMENT;
}

/*
** duplicate a string. exits on failure
*/
char *xStrdup (const char *string)
{
    char
        *tmp;

    if (string == (char *) NULL || *string == '\0')
        return ((char *) NULL);

    /* malloc twice as much memory.  */
    tmp = (char *) malloc ((int) strlen(string)+1);

    if (tmp == (char *) NULL)
    {
        log_stderr("Error: mystrdup(): memory allocation problem\n");
        exit_error();
    }
    /* it's safe to copy this way */
    (void) strcpy(tmp, string);
    return (tmp);
}

void log_info(const char *fmt, ...)
{
    va_list
        args;

    va_start(args, fmt);
    va_end(args);
}

void log_debug(const char *fmt, ...)
{
}

void log_error(const char *fmt, ...)
{
}

void log_fatal(const char *fmt, ...)
{
}

/*
** log core. Writes text to the log file (-log): a time stamp at
** the beginning of every line, CR and empty lines removed, fflush() after
** every call, so the log is complete up to the moment of a crash.
*/
static int s_log_line_start = 1;

static void log_vwrite(const char *format,va_list args)
{
    char
        text[16384],
        timebuf[64];
    const char
        *p;
    MutilsTime
        mt;

    if (g_log_fp == NULL)
        return;
    (void) vsnprintf(text,sizeof(text),format,args);
    for (p = text; *p; p++)
    {
        if (*p == '\r')
            continue;
        if (s_log_line_start)
        {
            if (*p == '\n')
                continue;               /* no empty lines */
            mutils_time_now(&mt);
            mutils_time_fmt(&mt,timebuf,sizeof(timebuf));
            (void) fprintf(g_log_fp,"%s: ",timebuf);
            s_log_line_start = 0;
        }
        (void) fputc(*p,g_log_fp);
        if (*p == '\n')
            s_log_line_start = 1;
    }
    (void) fflush(g_log_fp);
}

static void log_write(const char *format,...)
{
    va_list
        args;
    va_start(args,format);
    log_vwrite(format,args);
    va_end(args);
}

void errorMsg(char *format,...)
{
    va_list
        args;

    va_start(args,format);
    (void) fprintf (stderr,"Error: ");
    vfprintf(stderr,format,args);
    log_stderr("\n");
    (void) fflush(stderr);
    va_end(args);

    if (g_log_fp != NULL)
    {
        /* args was consumed by the first vfprintf(), use a fresh copy */
        log_write("Error: ");
        va_start(args,format);
        log_vwrite(format,args);
        va_end(args);
        log_write("\n");
    }
}

void showVerbose(char *format,...)
{
    va_list
        args;

    if (g_verbose == 1 && !g_quiet && isInConsole(_fileno(stdout)))
    {
        va_start(args,format);
        vfprintf(stdout,format,args);
        (void) fflush(stdout);
        va_end(args);
    }

    if (g_log_fp != NULL)
    {
        va_start(args,format);
        log_vwrite(format,args);
        va_end(args);
    }
}

void print_info(char *format,...)
{
    va_list
        args;

    if (!g_quiet)
    {
        va_start(args,format);
        vfprintf(stdout,format,args);
        (void) fflush(stdout);
        va_end(args);
    }
    if (g_log_fp != NULL)
    {
        va_start(args,format);
        log_vwrite(format,args);
        va_end(args);
    }
}

/*
** messages that were written to stderr only (fprintf(stderr,..))
** now go to stderr AND to the log file
*/
void log_stderr(const char *format,...)
{
    va_list
        args;

    va_start(args,format);
    vfprintf(stderr,format,args);
    (void) fflush(stderr);
    va_end(args);
    if (g_log_fp != NULL)
    {
        va_start(args,format);
        log_vwrite(format,args);
        va_end(args);
    }
}

/*
** hook for the messages of libmsock (connect, socket errors,
** timeouts): errors to stderr + log, diagnostics like verbose output
*/
void mailsend_msock_msg(int level,const char *msg)
{
    if (level == MSOCK_MSG_ERROR)
        log_stderr("%s",msg);
    else
        showVerbose("%s",msg);
}

void write_log(char *format,...)
{
    va_list
        args;

    if (g_log_fp == NULL)
        return;

    va_start(args,format);
    log_vwrite(format,args);
    va_end(args);
}

/*
** last line of a run. If it is missing in the log, mailsend
** crashed or was killed.
** with the reason of the exit code if one is known (exit code 2)
*/
void log_finish(int code)
{
    if (g_log_fp == NULL)
        return;
    if (!s_log_line_start)
        log_write("\n");
    /* with the reason, e.g. why exit code 2 */
    if (code != 0 && code == g_exit_code && g_exit_reason[0] != '\0')
        log_write("Finished, exit code %d (%s)\n",code,g_exit_reason);
    else
        log_write("Finished, exit code %d\n",code);
}

void close_log(void)
{
    if (g_log_fp != NULL)
    {
        (void) fclose(g_log_fp);
        g_log_fp = NULL;
    }
}

void exit_ok(void)
{
    log_finish(0);
    close_log();
    exit(0);
}

void exit_error(void)
{
    int
        code = g_exit_code ? g_exit_code : MS_EXIT_USAGE;
    log_finish(code);
    close_log();
    exit(code);
}


/*
** Initialize TheMail structure. returns pointer to the TheMail sturcture on
** success, NULL on failure.
*/
TheMail *newTheMail(void)
{
    TheMail
        *the_mail=(TheMail *) NULL;

    the_mail=(TheMail *) malloc(sizeof(TheMail));
    if (the_mail == (TheMail *) NULL)
    {
        log_stderr("initTheMail(): malloc failed\n");
        return ((TheMail *) NULL);
    }
    memset(the_mail,0,sizeof(TheMail));

    return (the_mail);
}

Address *newAddress(void)
{
    Address
        *a;

    a=(Address *) malloc(sizeof(Address));
    if (a == (Address *) NULL)
    {
        log_stderr(" newAddress() malloc failed\n");
        return((Address *) NULL);
    }
    memset(a,0,sizeof(Address));

    return (a);
}


int validateMusts(char *from,char *to,char *smtp_server,char *helo_domain)
{
    int
        err=0;

    if (getAddressList() == NULL)
    {
        if (to == (char *) NULL)
        {
            errorMsg("No To address/es specified. Speicfy with: -t to,to,..");
            err++;
        }
    }

    if (from == (char *) NULL)
    {
        errorMsg("No From address specified. Specify with: -f");
        err++;
    }


    if (smtp_server == (char *) NULL)
    {
        errorMsg("No SMTP server address or IP specified. Specify with -smtp");
        err++;
    }


    if (helo_domain == (char *) NULL)
    {
        errorMsg("No domain specified. Specify with: -d");
        err++;
    }

    if (err)
        return (-1);

    return (0);
}

#ifdef WINNT
/*
** Text typed at the Windows console arrives in the console input code page
** (e.g. CP850), but mailsend declares its text as UTF-8. Convert it in
** place. Only for real console input: redirected files and pipes are
** passed unchanged (their encoding is unknown, UTF-8 is assumed).
** returns 0 on success (or nothing to do), -1 if it could not be converted
*/
int console_input_to_utf8(char *buf,size_t bufsize)
{
    UINT
        cp;
    int
        wn,
        un;
    wchar_t
        *w;

    if (buf == NULL || *buf == '\0' || bufsize == 0)
        return(0);
    if (!isInConsole(_fileno(stdin)))
        return(0);
    cp = GetConsoleCP();
    if (cp == 0 || cp == CP_UTF8)
        return(0);

    wn = MultiByteToWideChar(cp,0,buf,-1,NULL,0);
    if (wn <= 0)
        return(-1);
    w = (wchar_t *) malloc((size_t) wn * sizeof(wchar_t));
    if (w == NULL)
        return(-1);
    (void) MultiByteToWideChar(cp,0,buf,-1,w,wn);
    un = WideCharToMultiByte(CP_UTF8,0,w,-1,NULL,0,NULL,NULL);
    if (un <= 0 || (size_t) un > bufsize)
    {
        free(w);
        return(-1);
    }
    (void) WideCharToMultiByte(CP_UTF8,0,w,-1,buf,un,NULL,NULL);
    free(w);
    return(0);
}
#endif /* WINNT */

char *askFor(char *buf,int buflen,char *label,int ask)
{
	char *s;

    if (label == NULL || *label == '\0')
        return (NULL);

again:
    if (isInConsole(_fileno(stdin)))
    {
        (void) fprintf(stdout,"%s",label);
        (void) fflush(stdout);
        (void) fflush(stderr);
    }

	s = fgets(buf,buflen,stdin);
    if (s == NULL)
    {
        /* EOF or read error: asking again would loop forever */
        if (isInConsole(_fileno(stdin)))
            (void) fprintf(stdout,"\n");
        return (NULL);
    }
    if (*buf == '\0' || *buf == '\n' ||
        (buf[0] == '\r' && buf[1] == '\n'))
    {
        if (ask == EMPTY_NOT_OK)
            goto again;
    }

    mutilsChopNL(buf);
#ifdef WINNT
    (void) console_input_to_utf8(buf,(size_t) buflen);
#endif /* WINNT */

    return (buf);
}

/*
** remote mailto from To
** remote mailto: from the address
**  mailto:foo => foo
** mailto: => mailto:
** mailto:x => "x"
** mailto: x => " x"
*/
char *fix_to(char *to)
{
    char
        *p=to;

    if (to == NULL || *to == '\0')
        return(p);

    /* mailto:foo */
    if (strlen(to) > 7 && mutilsStrncasecmp(to,"mailto:",7) == 0)
    {
        p=to;
        p=p+7;
        return(p);
    }

    return(p);
}

/**
 * return filepath and mime_type
 * @param str   String of the form "file,mime_type" 
 *              example: "c:\usr\local\foo.txt,text/plain"
 *              "/usr/local/foo.html,text/html"
 * @param filepath returns
 * @param fp_size  size of the buffer filepath
 * @param mime_type returns
 * @param mt_size size of the buffer mime_type
 *
 * @return 0 on success, -1 otherwise
 * 
 * Note: it will not expand "~ $" etc in the filepath
 * This function is used when a body is attached with -m flag
 *              
 */
int get_filepath_mimetype(char *str,char *filepath,int fp_size,char *mype_type,int mt_size)
{

    int
        separator,
        rc=0;
    char
        *fp,
        *mt;
    separator = *g_attach_sep;
    if ((mt=strchr(str,separator)))
    {
        *mt++='\0';
    }
    else
    {
        errorMsg("Could not determine mime-type from input: %s\n",str);
        return(-1);
    }
    mutilsSafeStrcpy(mype_type,mt,mt_size-1);

    /* get the filepath out */
    fp=str;
    mutilsSafeStrcpy(filepath,fp,fp_size-1);
    return(rc);
}

/*
** Create the SSL context and the SSL object.
**
** Unless -no-verify is given, the server certificate is verified:
**   - with -cafile <file>: against the CA certificates in that PEM file
**   - on Windows (OpenSSL >= 3.2): against the Windows certificate store
**     ("org.openssl.winstore:"), additionally OpenSSL's default paths
**   - elsewhere: against OpenSSL's default CA paths
**
** returns 0 on success, -1 on failure
*/
int initialize_openssl(char *cipher)
{
#ifdef HAVE_OPENSSL
    SSL_CTX *ssl_ctx=(SSL_CTX *) NULL;
    SSL *ssl=NULL;
#if OPENSSL_VERSION_NUMBER < 0x10100000L
    SSL_library_init();
    SSL_load_error_strings();
    OpenSSL_add_all_algorithms();
#endif
    ssl_ctx=SSL_CTX_new(SSLv23_client_method());
    if (ssl_ctx == NULL)
    {
        errorMsg("Could not create SSL context\n");
        set_exit_code(MS_EXIT_TLS);
        return(-1);
    }
    if (cipher)
    {
        if (!SSL_CTX_set_cipher_list(ssl_ctx,cipher))
        {
            errorMsg("Could not set cipher list %s\n",cipher);
            set_exit_code(MS_EXIT_TLS);
        return(-1);
        }
    }

    if (g_tls_verify)
    {
        SSL_CTX_set_verify(ssl_ctx,SSL_VERIFY_PEER,NULL);
        if (*g_cafile != '\0')
        {
            if (!SSL_CTX_load_verify_locations(ssl_ctx,g_cafile,NULL))
            {
                errorMsg("Could not load CA certificates from file: %s",
                         g_cafile);
                ERR_print_errors_fp(stderr);
                set_exit_code(MS_EXIT_TLS);
        return(-1);
            }
            showVerbose("Using CA certificates from: %s\n",g_cafile);
        }
        else
        {
#if defined(WINNT) && OPENSSL_VERSION_NUMBER >= 0x30200000L
            if (!SSL_CTX_load_verify_store(ssl_ctx,"org.openssl.winstore:"))
            {
                errorMsg("Could not load the Windows certificate store. "
                         "Use -cafile <file.pem>");
                ERR_print_errors_fp(stderr);
                set_exit_code(MS_EXIT_TLS);
        return(-1);
            }
            showVerbose("Using the Windows certificate store for verification\n");
#endif
            /* OpenSSL defaults (SSL_CERT_FILE / SSL_CERT_DIR etc.) */
            (void) SSL_CTX_set_default_verify_paths(ssl_ctx);
            ERR_clear_error();
        }
    }
    else
    {
        SSL_CTX_set_verify(ssl_ctx,SSL_VERIFY_NONE,NULL);
    }

    ssl=SSL_new(ssl_ctx);
    if (ssl == NULL)
    {
        errorMsg("SSL_new() failed\n");
        set_exit_code(MS_EXIT_TLS);
        return(-1);
    }
    /* set ssl to msock's static */
    msock_set_ssl(ssl);

#endif /* HAVE_OPENSSL */
    return(0);
}

/*
** Perform the TLS handshake on an already connected socket (used for
** -ssl as well as for STARTTLS). Sets SNI and, if verification is on,
** the expected host name / IP address of the server certificate.
**
** returns 0 on success, -1 on failure
*/
int tls_handshake(SOCKET sfd,const char *host)
{
#ifdef HAVE_OPENSSL
    SSL
        *ssl;
    int
        is_ip = 0,
        rc;
    long
        vr;

    ssl=msock_get_ssl();
    if (ssl == NULL)
    {
        errorMsg("TLS is not initialized");
        set_exit_code(MS_EXIT_TLS);
        return(-1);
    }
    if (!SSL_set_fd(ssl,(int) sfd))
    {
        errorMsg("Failed to attach socket to TLS");
        set_exit_code(MS_EXIT_TLS);
        return(-1);
    }

    if (host != NULL && *host != '\0')
    {
        /* X509_VERIFY_PARAM_set1_ip_asc() only succeeds for IP addresses */
        if (g_tls_verify)
        {
            is_ip = X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl),host);
            if (!is_ip)
            {
                ERR_clear_error();
#if OPENSSL_VERSION_NUMBER >= 0x10100000L
                if (!SSL_set1_host(ssl,host))
#else
                if (!X509_VERIFY_PARAM_set1_host(SSL_get0_param(ssl),host,0))
#endif
                {
                    errorMsg("Could not set expected host name %s",host);
                    set_exit_code(MS_EXIT_TLS);
        return(-1);
                }
            }
        }
        else
        {
            /* only needed to decide whether SNI makes sense */
            is_ip = (strspn(host,"0123456789.") == strlen(host) ||
                     strchr(host,':') != NULL);
        }
        /* SNI: only for host names, not for IP addresses */
        if (!is_ip)
        {
            (void) SSL_set_tlsext_host_name(ssl,host);
        }
    }

    /* must set back to msock's static */
    msock_set_ssl(ssl);
    rc=SSL_connect(ssl);
    if (rc < 1)
    {
        vr = SSL_get_verify_result(ssl);
        if (g_tls_verify && vr != X509_V_OK)
        {
            errorMsg("TLS certificate verification failed for %s: %s\n"
                     "       Use -cafile <file.pem> to trust a specific CA, or "
                     "-no-verify (insecure) to skip the check",
                     host ? host : "server",
                     X509_verify_cert_error_string(vr));
        }
        else
        {
            errorMsg("TLS handshake failed");
            ERR_print_errors_fp(stderr);
        }
        set_exit_code(MS_EXIT_TLS);
        return(-1);
    }
    if (!g_tls_verify)
    {
        showVerbose("WARNING: server certificate NOT verified (-no-verify)\n");
    }
    print_cert_info(ssl);
    /* tell msock everything is ssl after that */
    msock_turn_ssl_on();
    return(0);
#else
    errorMsg("Not compiled with OpenSSL, TLS is not available");
    set_exit_code(MS_EXIT_TLS);
        return(-1);
#endif /* HAVE_OPENSSL */
}

/**
 * Calculate Date for RFC822 Date: header
 *
 * @param when     time since unix epoch
 * @param datebuf  returns NULL terminated date string.
 *                  Example: Wed, 17 May 2006 13:55:35 -0400
 * @param bufsiz   size of buffer dates. It's callers responsibily to make sure 
 *                 datebuf contains enough space. It must be at least 64 bytes. 
 *                 Usually it'll contain 31 bytes.
 *
 * returns 0 on success, -1 on failure
 *
 * The code is adapted from postfix. 
 *
 * Changes I made:
 *  - I use fixed size buffers instead of dynamic ones.
 *  - I don't use %e to calcuate day of the week, instead I use %d. Windows strftime
 *    does not have %e.
 *  - I don't add timzone name.
 *
 * Reference: http://cr.yp.to/immhf/date.html
 */
int rfc822_date(time_t when,char *datebuf,int bufsiz)
{
    char
        ts1[32],
        ts2[32];

    struct tm
        *lt;

    struct tm
        gmt;

    int
        gmtoff;

    if (bufsiz < 64)
    {
        log_stderr("buffer size of date must be > 31, it is %d\n",bufsiz);
        return(-1);
    }

    memset(datebuf,0,bufsiz);
    memset(ts1,0,sizeof(ts1));
    memset(ts2,0,sizeof(ts2));

    gmt=*gmtime(&when);
    lt=localtime(&when);

    gmtoff = (lt->tm_hour - gmt.tm_hour) * HOUR_MIN + lt->tm_min - gmt.tm_min;
    if (lt->tm_year < gmt.tm_year)
    gmtoff -= DAY_MIN;
    else if (lt->tm_year > gmt.tm_year)
    gmtoff += DAY_MIN;
    else if (lt->tm_yday < gmt.tm_yday)
    gmtoff -= DAY_MIN;
    else if (lt->tm_yday > gmt.tm_yday)
    gmtoff += DAY_MIN;
    if (lt->tm_sec <= gmt.tm_sec - MIN_SEC)
    gmtoff -= 1;
    else if (lt->tm_sec >= gmt.tm_sec + MIN_SEC)
    gmtoff += 1;

    /*
    ** windows strftime does not have %e, so I'll use %d instead.
    ** day 1 - 9 can be written as 01 - 09 
    */
    (void) strftime(ts1,sizeof(ts1)-1,"%a, %d %b %Y %H:%M:%S ",lt);
    if (gmtoff < -DAY_MIN || gmtoff > DAY_MIN)
    {
        log_stderr("UTC time offset %d is larger than one day",gmtoff);
        return(-1);
    }

    (void) snprintf(ts2,sizeof(ts2)-1,"%+03d%02d",
            (int) (gmtoff / HOUR_MIN),(int) (abs(gmtoff) % HOUR_MIN));

    /* put everything in the buffer. it's usually 31 bytes */
    (void) snprintf(datebuf,bufsiz,"%s%s",ts1,ts2);

    /* I will not add timezone name, it's not required */

    return(0);
}

/*
** return 0 on success, -1 on failure
** super simple naive funtion to detect if a file is 
** binary or not.. it's just to prevent attaching binary file
** if no encoding type is specified. It's not a simple task
** to detect if a file is binary or not correctly.
*/
int guess_file_type(char *file,unsigned int *flag)
{
    char
        buf[513];

    int
        i,
        c,
        cr_found=0,
        nbytes,
        buflen;

    FILE
        *fp=NULL;

    *flag=0;

    buflen=sizeof(buf)-1;
    fp=fopen(file,"rb");
    if (fp == NULL)
    {
        errorMsg("Could not open file %s for reading (%s)\n",
                file,ERR_STR);
        return(-1);
    }
    while(!feof(fp))
    {
        nbytes=fread(buf,1,buflen,fp);
        if ((nbytes != buflen) && ferror(fp))
        {
            errorMsg("Read error in guess_file_type\n");
            goto ExitProcessing;
        }
        for (i=0; i < nbytes; i++)
        {
            c=buf[i];
            if (cr_found)
            {
                cr_found=0;
                if (c == '\n')
                    continue;
            }
            if (c == '\r')
            {
                cr_found=1;
                *flag |= FILE_TYPE_DOS;
            }
            else if (c == '\n')
            {
                *flag |= FILE_TYPE_UNIX;
            }
            else if ((c < 32 || c > 126) && c != '\t')
            {
                *flag |= FILE_TYPE_BINARY;
                (void) fclose(fp);
                return(0);
            }
        }
    }

    if (fp)
        (void) fclose(fp);
    return(0);
ExitProcessing:
    if (fp)
        (void) fclose(fp);
    return(-1);
    
}

/*
static int unix2dos(FILE *ifp,FILE *ofp)
{
    int
        n,
        j,
        k,
        c,
        c2;
    char
        buf2[BUFSIZ+1],
        buf[BUFSIZ+1];
    if (ifp == NULL || ofp == NULL)
        return(-1);
#ifdef WINNT
        _setmode(_fileno(ofp),_O_BINARY);
#endif
        while(!feof(ifp))
        {
            n=fread(buf,1,BUFSIZ,ifp);
            (void) fprintf(stderr,"n=\"%d\"\n",n);
            k=0;
           for (j=0; j < n; j++)
            {
                c=buf[j];
                if (c == '\n')
                {
                    (void) fprintf(stderr,"j=%d\n",j);
                    buf2[k++]='\r';
                }
                buf2[k++]=c;
            }
            c2=fwrite(buf2,sizeof(char),k,ofp);
            if (c2 != k)
            {
                perror("fwrite");
                return(1);
            }
        }
}
*/

void print_copyright(void)
{
    char
        **p;

    for (p = mailsend_copyright; *p != NULL; p++)
    {
        (void) fprintf(stdout,"%s\n",*p);
    }
    (void) fflush(stdout);
}

/*
**  Return the MIME type of the file
**  Parameters:
**    path - path of the file
**  Return Values:
**   mime type 
**  Side Effects:
**   none
**  Comments:
**   If no extension is found, "text/plain" will be returned
**  Development History:
*/
char *get_mime_type(char *path)
{
    char
        *npath = NULL,
        *ext = NULL;

    char
        *text_plain = "text/plain";
    int
        i;

    if (path == NULL || *path == '\0')
    {
        return(text_plain);
    }

    /* Issue #140. path was modified */
    npath = xStrdup(path);
    ext = mutilsExtensionLower(npath);
    for (i=0; i < sizeof(s_mime_type)/sizeof(*s_mime_type); i++)
    {
        if (strcmp(s_mime_type[i].ext, ext) == 0)
        {
            if (npath != NULL)
            {
                (void) free((char *) npath);
            }
            return (s_mime_type[i].val);
        }
    }
    if (npath != NULL)
    {
        (void) free((char *) npath);
    }

    return(text_plain);
}

void show_mime_types()
{
    int
        i;
    for (i=0; i < sizeof(s_mime_type)/sizeof(*s_mime_type); i++)
    {
        (void) fprintf(stdout,"%s\t%s\n",
                s_mime_type[i].val,
                s_mime_type[i].ext);
    }

}

#ifdef HAVE_OPENSSL
void print_cert_info(SSL *ssl)
{
    X509
        *cert=NULL;
    X509_NAME
        *sub=NULL,
        *issuer=NULL;
    char
        buf[BUFSIZ];

    /* also logged without -v (showVerbose writes the log file) */
    if (!g_verbose && g_log_fp == NULL)
        return;

    showVerbose("Cipher: %s\n",SSL_get_cipher(ssl));
    showVerbose("Certificate information:\n");
    cert=SSL_get_peer_certificate(ssl);
    if (cert == NULL)
    {
        errorMsg("No peer certificate found\n");
        return;
    }
    /* get subject name */
    sub=X509_get_subject_name(cert);
    if (sub == NULL)
    {
        errorMsg("Could not get subject name in certificate\n");
    }
    X509_NAME_oneline(sub,buf,sizeof(buf)-1);
    showVerbose("Subject: %s\n",buf);

    issuer=X509_get_issuer_name(cert);
    if (issuer == NULL)
    {
        errorMsg("Could not get issuer name in certificate\n");
    }
    X509_NAME_oneline(issuer,buf,sizeof(buf)-1);
    showVerbose("Issuer: %s\n",buf);
}

/*
** params:
**  challenge:   base64 encoded challenge
**  user         username
**  seceret      password
**
** Returns: NULL terminated base64 encoded CRAM-MD5 material on success, 
** NULL on failure
*/
char *encode_cram_md5(char *challenge,char *user,char *secret)
{
    unsigned char
        *data;

    unsigned long
        data_len;

    unsigned char
        hmac_md5[EVP_MAX_MD_SIZE];

    unsigned int
        hmac_len = 0;

    int
        i;

    char
        *b64;

    char
        hex[33],
        buf[BUFSIZ];
    if (challenge == NULL || *challenge == '\0' ||
        user == NULL || *user == '\0' ||
        secret == NULL || *secret == '\0')
        return(NULL);

    showVerbose("Server Challenge: %s\n",challenge);

    /* decode the challenge */
    data=mutils_decode_base64((unsigned char *) challenge,strlen(challenge),&data_len);
    if (data == NULL)
    {
        errorMsg("Could not base64 decode CRAM-MD5 challenge: %s",challenge);
        return(NULL);
    }
    /* the decoded data is not NUL terminated */
    showVerbose("Challenge After decoding: %.*s\n",(int) data_len,data);

    /*
    ** take HMAC-MD5 of the challenge. The one-shot HMAC() function exists
    ** in all OpenSSL/LibreSSL versions and is not deprecated in OpenSSL 3
    ** (unlike the HMAC_CTX_* / HMAC_Init/Update/Final API used before).
    */
    if (HMAC(EVP_md5(),secret,(int) strlen(secret),
             data,(size_t) data_len,hmac_md5,&hmac_len) == NULL ||
        hmac_len != 16)
    {
        free(data);
        errorMsg("Could not calculate HMAC-MD5 for CRAM-MD5");
        return(NULL);
    }
    free(data);

    /* convert the digest to hex */
    memset(hex,0,sizeof(hex));
    for (i=0; i < 16; i++)
    {
        (void) sprintf(hex+2*i,"%02x",hmac_md5[i]);
    }

    /* do not log the response, it allows offline password guessing */
    (void) snprintf(buf,sizeof(buf)-1,"%s %s",user,hex);
    /* base64 encode "user hex_digest" */
#if 0
    b64=mutils_encode_base64((unsigned char *) buf,strlen(buf),&b64len);
    if (b64len <= 0)
        return(NULL);
    /* mutils_encode_base64 adds CRLF */
    if (b64len > 2)
        b64[b64len-2]='\0';
#endif
    b64 = mutils_encode_base64_noformat(buf,strlen(buf));
    if (b64 == NULL)
    {
        errorMsg("Could not base64 encode CRAM-MD5 response");
        return (NULL);
    }

    return(b64);
}
#else

char *encode_cram_md5(char *challenge,char *user,char *secret)
{
    errorMsg("Must be compiled with OpenSSL in order to get CRAM-MD5 support\n");
    return(NULL);
}
#endif /* HAVE_OPENSSL */


/*
** ---------------------------------------------------------------------
** Header encoding for non-ASCII text (umlauts etc.)
** ---------------------------------------------------------------------
*/

/* NEW: 1 if the string contains bytes that are not allowed raw in a header */
int header_needs_encoding(const char *s)
{
    const unsigned char
        *p;
    if (s == NULL)
        return(0);
    for (p = (const unsigned char *) s; *p; p++)
    {
        if (*p >= 0x80 || (*p < 0x20 && *p != '\t'))
            return(1);
    }
    return(0);
}

/* NEW: 1 if s is valid UTF-8 */
int is_valid_utf8(const char *s)
{
    const unsigned char
        *p = (const unsigned char *) s;
    int
        n,
        i;
    if (s == NULL)
        return(0);
    while (*p)
    {
        if (*p < 0x80)                   { p++; continue; }
        else if (*p >= 0xC2 && *p <= 0xDF) n = 1;
        else if (*p >= 0xE0 && *p <= 0xEF) n = 2;
        else if (*p >= 0xF0 && *p <= 0xF4) n = 3;
        else return(0);
        for (i = 1; i <= n; i++)
        {
            if ((p[i] & 0xC0) != 0x80)
                return(0);
        }
        p += n + 1;
    }
    return(1);
}

/*
** RFC 2047 "B" encoding of a header text.
** If the text is plain ASCII it is returned unchanged (as a copy).
** Charset is UTF-8 if the input is valid UTF-8, ISO-8859-1 otherwise.
** fold: 1 = separate encoded-words with CRLF SP (for header bodies like
**       Subject), 0 = with a single space (for use inside a parameter).
** Returns a malloc'ed string, NULL on error. Caller must free().
*/
char *rfc2047_encode(const char *in,int fold)
{
    const char
        *charset,
        *p;
    char
        *out,
        *b64;
    size_t
        inlen,
        outsize,
        outlen = 0,
        chunk;
    int
        utf8;

    if (in == NULL)
        return(NULL);
    if (!header_needs_encoding(in))
        return(strdup(in));

    utf8 = is_valid_utf8(in);
    charset = utf8 ? "UTF-8" : "ISO-8859-1";
    inlen = strlen(in);
    /*
    ** one encoded-word per <= 45 input bytes (>= 42 bytes when a UTF-8
    ** character is not split) -> at most inlen/40+1 words, each with
    ** 60 base64 chars + "=?" charset "?B?" "?=" + separator (<= 3)
    */
    outsize = (inlen / 40 + 1) * (60 + strlen(charset) + 12) + 1;
    out = (char *) malloc(outsize);
    if (out == NULL)
        return(NULL);
    *out = '\0';

    p = in;
    while (*p)
    {
        /* max 45 bytes per encoded-word (=> 60 base64 chars, word <= 75) */
        chunk = strlen(p);
        if (chunk > 45)
        {
            chunk = 45;
            /* never split a UTF-8 multi-byte character */
            if (utf8)
            {
                while (chunk > 0 && (((unsigned char) p[chunk]) & 0xC0) == 0x80)
                    chunk--;
            }
        }
        b64 = mutils_encode_base64_noformat(p,(int) chunk);
        if (b64 == NULL)
        {
            free(out);
            return(NULL);
        }
        outlen += (size_t) snprintf(out + outlen, outsize - outlen,
                                    "%s=?%s?B?%s?=",
                                    (p == in) ? "" : (fold ? "\r\n " : " "),
                                    charset, b64);
        free(b64);
        p += chunk;
    }
    return(out);
}

/*
** RFC 2231 encoding of a parameter value: UTF-8''percent-encoded
** Returns a malloc'ed string, NULL on error. Caller must free().
*/
char *rfc2231_encode(const char *in)
{
    static const char
        hex[] = "0123456789ABCDEF",
        attr_chars[] = "!#$&+-.^_`|~";
    const unsigned char
        *p;
    char
        *out,
        *o;
    const char
        *charset;

    if (in == NULL)
        return(NULL);
    charset = is_valid_utf8(in) ? "UTF-8" : "ISO-8859-1";
    out = (char *) malloc(strlen(charset) + 2 + strlen(in) * 3 + 1);
    if (out == NULL)
        return(NULL);
    o = out + sprintf(out,"%s''",charset);
    for (p = (const unsigned char *) in; *p; p++)
    {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || (*p != '\0' && strchr(attr_chars,*p)))
        {
            *o++ = (char) *p;
        }
        else
        {
            *o++ = '%';
            *o++ = hex[*p >> 4];
            *o++ = hex[*p & 0x0F];
        }
    }
    *o = '\0';
    return(out);
}

/*
** Return a quoted-string for an ASCII value: "..." with \ and " escaped.
** Returns a malloc'ed string, NULL on error. Caller must free().
*/
char *quote_string(const char *in)
{
    const char
        *p;
    char
        *out,
        *o;
    if (in == NULL)
        return(NULL);
    out = (char *) malloc(strlen(in) * 2 + 3);
    if (out == NULL)
        return(NULL);
    o = out;
    *o++ = '"';
    for (p = in; *p; p++)
    {
        if (*p == '"' || *p == '\\')
            *o++ = '\\';
        *o++ = *p;
    }
    *o++ = '"';
    *o = '\0';
    return(out);
}

/*
** Display name for From: - RFC 2047 encoded if it contains non-ASCII
** characters, otherwise quoted if it contains RFC 5322 specials.
** Returns a malloc'ed string, NULL on error. Caller must free().
*/
char *encode_display_name(const char *name)
{
    if (name == NULL)
        return(NULL);
    if (header_needs_encoding(name))
        return(rfc2047_encode(name,0));
    if (strpbrk(name,"()<>[]:;@\\,.\"") != NULL)
        return(quote_string(name));
    return(strdup(name));
}

/*
** Create a Message-ID (RFC 5322 3.6.4): <time.random@domain>
** The domain is taken from the sender address (the HELO name is often
** just "localhost"), the random part from the OpenSSL CSPRNG if available.
** returns 0 on success, -1 on failure
*/
int make_message_id(char *buf,size_t bufsize,const char *from,
                    const char *helo_domain)
{
    unsigned char
        rnd[12];
    char
        hex[sizeof(rnd) * 2 + 1];
    const char
        *domain = NULL,
        *at;
    size_t
        i,
        dlen;
    static const char
        hexdigits[] = "0123456789abcdef";

    if (buf == NULL || bufsize < 64)
        return(-1);

    if (from != NULL && (at = strrchr(from,'@')) != NULL && at[1] != '\0')
        domain = at + 1;
    else if (helo_domain != NULL && *helo_domain != '\0')
        domain = helo_domain;
    else
        domain = "localhost";
    /* only plain domain characters, stop at '>' or spaces etc. */
    dlen = strspn(domain,"abcdefghijklmnopqrstuvwxyz"
                         "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_[]:");
    if (dlen == 0)
    {
        domain = "localhost";
        dlen = strlen(domain);
    }

#ifdef HAVE_OPENSSL
    if (RAND_bytes(rnd,(int) sizeof(rnd)) != 1)
#endif /* HAVE_OPENSSL */
    {
        for (i = 0; i < sizeof(rnd); i++)
            rnd[i] = (unsigned char) (rand() & 0xff);
    }
    for (i = 0; i < sizeof(rnd); i++)
    {
        hex[2 * i]     = hexdigits[rnd[i] >> 4];
        hex[2 * i + 1] = hexdigits[rnd[i] & 0x0f];
    }
    hex[sizeof(hex) - 1] = '\0';

    (void) snprintf(buf,bufsize,"<%lx.%s.ccmailsend@%.*s>",
                    (unsigned long) time(NULL),hex,(int) dlen,domain);
    return(0);
}

/* NEW: remember the exit code of the first error (see MS_EXIT_* in mailsend.h) */
void set_exit_code(int code)
{
    if (g_exit_code == MS_EXIT_OK)
        g_exit_code = code;
}

/*
** like set_exit_code(), with a short reason that is written
** to the last line of the log ("Finished, exit code 2 (...)")
*/
void set_exit_code_reason(int code,const char *reason)
{
    if (g_exit_code == MS_EXIT_OK)
    {
        g_exit_code = code;
        (void) snprintf(g_exit_reason,sizeof(g_exit_reason),"%s",
                        reason ? reason : "");
    }
}

/*
** strdup that also copies "" (xStrdup returns NULL for "")
*/
char *ms_strdup0(const char *s)
{
    size_t
        n = s ? strlen(s) : 0;
    char
        *d = (char *) malloc(n + 1);
    if (d == NULL)
        return(NULL);
    if (n)
        memcpy(d,s,n);
    d[n] = '\0';
    return(d);
}

/*
** HTML -> plain text for "-alt-text auto"
**
** A simple converter, good enough for typical HTML mail templates:
**   - <script>, <style>, <head>, <title> and comments are removed
**   - block elements (p, div, br, tr, li, h1-h6, table, ...) become line breaks,
**     li gets "- ", td/th a space, hr a line of dashes
**   - <a href="url">text</a> becomes "text (url)" if the url is not the text
**   - <img alt="x"> becomes "[x]" (images without alt text are dropped)
**   - entities (&auml; &#228; &#xE4; &nbsp; ...) are decoded and written in
**     the charset of the HTML part: UTF-8 or a single byte charset
**     (ISO-8859-1/-15, Windows-1252); characters that do not exist there
**     are replaced by an ASCII equivalent or "?"
**   - white space is collapsed, at most one empty line in a row
**
** in:      HTML text (NUL terminated)
** charset: charset of the HTML (and of the result), NULL = UTF-8
** returns: malloc'ed text, NULL on memory error
*/
typedef struct
{
    char   *s;
    size_t  len;
    size_t  size;
} H2TBuf;

static int h2t_putc(H2TBuf *b,char c)
{
    if (b->len + 2 > b->size)
    {
        size_t
            nsize = b->size ? b->size * 2 : 4096;
        char
            *n = (char *) realloc(b->s,nsize);
        if (n == NULL)
            return(-1);
        b->s = n;
        b->size = nsize;
    }
    b->s[b->len++] = c;
    b->s[b->len] = '\0';
    return(0);
}

static int h2t_puts(H2TBuf *b,const char *s)
{
    while (*s)
    {
        if (h2t_putc(b,*s++) != 0)
            return(-1);
    }
    return(0);
}

/* last character written, '\n' at the start */
static char h2t_last(H2TBuf *b)
{
    return(b->len ? b->s[b->len - 1] : '\n');
}

/* line break, but never more than one empty line */
static void h2t_newline(H2TBuf *b,int blank_line)
{
    /* remove trailing spaces of the current line */
    while (b->len && b->s[b->len - 1] == ' ')
        b->s[--b->len] = '\0';
    if (b->len == 0)
        return;
    if (h2t_last(b) != '\n')
        (void) h2t_putc(b,'\n');
    if (blank_line && !(b->len >= 2 && b->s[b->len - 2] == '\n'))
        (void) h2t_putc(b,'\n');
}

/* write one Unicode code point in the target charset */
static void h2t_put_cp(H2TBuf *b,unsigned long cp,int utf8,int cp1252,int latin9)
{
    const char
        *ascii = NULL;

    if (cp == 0xA0)             /* &nbsp; */
        cp = ' ';
    if (cp == 0xAD)             /* soft hyphen */
        return;
    if (utf8)
    {
        if (cp < 0x80)
            (void) h2t_putc(b,(char) cp);
        else if (cp < 0x800)
        {
            (void) h2t_putc(b,(char) (0xC0 | (cp >> 6)));
            (void) h2t_putc(b,(char) (0x80 | (cp & 0x3F)));
        }
        else if (cp < 0x10000)
        {
            (void) h2t_putc(b,(char) (0xE0 | (cp >> 12)));
            (void) h2t_putc(b,(char) (0x80 | ((cp >> 6) & 0x3F)));
            (void) h2t_putc(b,(char) (0x80 | (cp & 0x3F)));
        }
        else if (cp < 0x110000)
        {
            (void) h2t_putc(b,(char) (0xF0 | (cp >> 18)));
            (void) h2t_putc(b,(char) (0x80 | ((cp >> 12) & 0x3F)));
            (void) h2t_putc(b,(char) (0x80 | ((cp >> 6) & 0x3F)));
            (void) h2t_putc(b,(char) (0x80 | (cp & 0x3F)));
        }
        return;
    }
    /* single byte charsets */
    if (cp == 0x20AC)
    {
        if (cp1252)
        {
            (void) h2t_putc(b,(char) 0x80);
            return;
        }
        if (latin9)
        {
            (void) h2t_putc(b,(char) 0xA4);
            return;
        }
        ascii = "EUR";
    }
    else if (cp < 0x100)
    {
        (void) h2t_putc(b,(char) cp);
        return;
    }
    else
    {
        switch (cp)
        {
            case 0x2013: case 0x2014: case 0x2212: ascii = "-";   break;
            case 0x2018: case 0x2019: case 0x201A: ascii = "'";   break;
            case 0x201C: case 0x201D: case 0x201E: ascii = "\"";  break;
            case 0x2022: ascii = "*";   break;
            case 0x2026: ascii = "..."; break;
            case 0x2122: ascii = "(TM)";break;
            default:     ascii = "?";   break;
        }
    }
    (void) h2t_puts(b,ascii);
}

static const struct
{
    const char    *name;
    unsigned long  cp;
} h2t_entities[] =
{
    {"nbsp",0xA0},  {"amp",'&'},     {"lt",'<'},      {"gt",'>'},
    {"quot",'"'},   {"apos",'\''},   {"auml",0xE4},   {"ouml",0xF6},
    {"uuml",0xFC},  {"Auml",0xC4},   {"Ouml",0xD6},   {"Uuml",0xDC},
    {"szlig",0xDF}, {"euro",0x20AC}, {"copy",0xA9},   {"reg",0xAE},
    {"trade",0x2122},{"ndash",0x2013},{"mdash",0x2014},{"hellip",0x2026},
    {"laquo",0xAB}, {"raquo",0xBB},  {"bdquo",0x201E},{"ldquo",0x201C},
    {"rdquo",0x201D},{"lsquo",0x2018},{"rsquo",0x2019},{"sbquo",0x201A},
    {"eacute",0xE9},{"egrave",0xE8}, {"ecirc",0xEA},  {"aacute",0xE1},
    {"agrave",0xE0},{"acirc",0xE2},  {"ccedil",0xE7}, {"oacute",0xF3},
    {"ograve",0xF2},{"ocirc",0xF4},  {"uacute",0xFA}, {"ugrave",0xF9},
    {"iacute",0xED},{"ntilde",0xF1}, {"Eacute",0xC9}, {"deg",0xB0},
    {"middot",0xB7},{"bull",0x2022}, {"shy",0xAD},    {"times",0xD7},
    {"sect",0xA7},  {"para",0xB6},   {"micro",0xB5},  {"plusmn",0xB1},
    {"frac12",0xBD},{"sup2",0xB2},   {"sup3",0xB3},   {"minus",0x2212},
    {NULL,0}
};

/* decode the entity at *p ('&'); returns its length, 0 if not an entity */
static size_t h2t_entity(const char *p,unsigned long *cp)
{
    size_t
        n;
    int
        i;
    char
        name[12];

    if (p[1] == '#')
    {
        char
            *end;
        unsigned long
            v;
        if (p[2] == 'x' || p[2] == 'X')
            v = strtoul(p + 3,&end,16);
        else
            v = strtoul(p + 2,&end,10);
        if (end == p + 2 || end == p + 3 || v == 0 || v > 0x10FFFF)
            return(0);
        *cp = v;
        return((size_t) (end - p) + (*end == ';' ? 1 : 0));
    }
    for (n = 0; n < sizeof(name) - 1 && isalnum((unsigned char) p[1 + n]); n++)
        name[n] = p[1 + n];
    name[n] = '\0';
    if (n == 0 || p[1 + n] != ';')
        return(0);
    for (i = 0; h2t_entities[i].name; i++)
    {
        if (strcmp(h2t_entities[i].name,name) == 0)
        {
            *cp = h2t_entities[i].cp;
            return(n + 2);
        }
    }
    return(0);
}

/* value of attribute attr in the tag text (between '<' and '>'), malloc'ed */
static char *h2t_attr(const char *tag,size_t taglen,const char *attr)
{
    size_t
        alen = strlen(attr),
        i;
    for (i = 0; i + alen < taglen; i++)
    {
        if ((i == 0 || isspace((unsigned char) tag[i - 1])) &&
            mutilsStrncasecmp((char *) tag + i,(char *) attr,alen) == 0)
        {
            size_t
                j = i + alen,
                start,
                end;
            char
                q = 0,
                *v;
            while (j < taglen && isspace((unsigned char) tag[j]))
                j++;
            if (j >= taglen || tag[j] != '=')
                continue;
            j++;
            while (j < taglen && isspace((unsigned char) tag[j]))
                j++;
            if (j < taglen && (tag[j] == '"' || tag[j] == '\''))
                q = tag[j++];
            start = j;
            while (j < taglen && (q ? tag[j] != q :
                   !isspace((unsigned char) tag[j]) && tag[j] != '>'))
                j++;
            end = j;
            v = (char *) malloc(end - start + 1);
            if (v == NULL)
                return(NULL);
            memcpy(v,tag + start,end - start);
            v[end - start] = '\0';
            return(v);
        }
    }
    return(NULL);
}

/* write text with entities decoded and white space collapsed */
static void h2t_text(H2TBuf *b,const char *s,size_t len,int utf8,int cp1252,
                     int latin9,int pre)
{
    size_t
        i = 0,
        n;
    unsigned long
        cp;
    while (i < len)
    {
        char
            c = s[i];
        if (c == '&' && (n = h2t_entity(s + i,&cp)) > 0)
        {
            h2t_put_cp(b,cp,utf8,cp1252,latin9);
            i += n;
            continue;
        }
        if (!pre && (c == ' ' || c == '\t' || c == '\r' || c == '\n'))
        {
            if (h2t_last(b) != ' ' && h2t_last(b) != '\n')
                (void) h2t_putc(b,' ');
            i++;
            continue;
        }
        if (pre && c == '\r')
        {
            i++;
            continue;
        }
        (void) h2t_putc(b,c);
        i++;
    }
}

static int h2t_is(const char *name,const char *list)
{
    /* list: " p div br " */
    char
        tmp[16];
    if (strlen(name) > sizeof(tmp) - 3)
        return(0);
    (void) snprintf(tmp,sizeof(tmp)," %s ",name);
    return(strstr(list,tmp) != NULL);
}

char *html_to_text(const char *html,const char *charset)
{
    H2TBuf
        b = {NULL,0,0};
    const char
        *p = html,
        *t;
    int
        utf8 = 1,
        cp1252 = 0,
        latin9 = 0,
        pre = 0;
    char
        *href = NULL;
    size_t
        a_start = 0;

    if (charset && *charset && mutilsStrcasecmp((char *) charset,"none") != 0)
    {
        utf8 = (mutilsStrncasecmp((char *) charset,"utf-8",5) == 0 ||
                mutilsStrncasecmp((char *) charset,"utf8",4) == 0);
        cp1252 = (strstr(charset,"1252") != NULL);
        latin9 = (strstr(charset,"8859-15") != NULL);
    }
    /* skip a UTF-8 byte order mark */
    if ((unsigned char) p[0] == 0xEF && (unsigned char) p[1] == 0xBB &&
        (unsigned char) p[2] == 0xBF)
        p += 3;

    while (*p)
    {
        char
            name[16];
        size_t
            nl = 0,
            taglen;
        int
            closing = 0;

        if (*p != '<')
        {
            t = strchr(p,'<');
            if (t == NULL)
                t = p + strlen(p);
            h2t_text(&b,p,(size_t) (t - p),utf8,cp1252,latin9,pre);
            p = t;
            continue;
        }
        /* comment */
        if (strncmp(p,"<!--",4) == 0)
        {
            t = strstr(p + 4,"-->");
            p = t ? t + 3 : p + strlen(p);
            continue;
        }
        /* find the end of the tag, quotes may contain '>' */
        {
            char
                q = 0;
            for (t = p + 1; *t; t++)
            {
                if (q)
                {
                    if (*t == q)
                        q = 0;
                }
                else if (*t == '"' || *t == '\'')
                    q = *t;
                else if (*t == '>')
                    break;
            }
        }
        taglen = (size_t) (t - (p + 1));
        if (p[1] == '/')
            closing = 1;
        {
            const char
                *n = p + 1 + closing;
            while (nl < sizeof(name) - 1 && isalnum((unsigned char) n[nl]))
            {
                name[nl] = (char) tolower((unsigned char) n[nl]);
                nl++;
            }
            name[nl] = '\0';
        }

        if (!closing && h2t_is(name," script style head title "))
        {
            /* skip up to the closing tag */
            char
                endtag[24];
            const char
                *e = *t ? t + 1 : t;
            (void) snprintf(endtag,sizeof(endtag),"</%s",name);
            while (*e && mutilsStrncasecmp((char *) e,endtag,strlen(endtag)) != 0)
                e++;
            if (*e)
            {
                const char
                    *gt = strchr(e,'>');
                e = gt ? gt + 1 : e + strlen(e);
            }
            p = e;
            continue;
        }

        if (strcmp(name,"br") == 0)
            h2t_newline(&b,0);
        else if (h2t_is(name," p div table blockquote h1 h2 h3 h4 h5 h6 ul ol pre "))
            h2t_newline(&b,1);
        else if (h2t_is(name," tr dt dd address section article header footer center "))
            h2t_newline(&b,0);
        else if (strcmp(name,"li") == 0 && !closing)
        {
            h2t_newline(&b,0);
            (void) h2t_puts(&b,"- ");
        }
        else if (h2t_is(name," td th ") && !closing)
        {
            if (h2t_last(&b) != ' ' && h2t_last(&b) != '\n')
                (void) h2t_putc(&b,' ');
        }
        else if (strcmp(name,"hr") == 0)
        {
            h2t_newline(&b,0);
            (void) h2t_puts(&b,"------------------------------------------------------------");
            h2t_newline(&b,0);
        }
        else if (strcmp(name,"img") == 0)
        {
            char
                *alt = h2t_attr(p + 1,taglen,"alt");
            if (alt && *alt)
            {
                (void) h2t_putc(&b,'[');
                h2t_text(&b,alt,strlen(alt),utf8,cp1252,latin9,0);
                (void) h2t_putc(&b,']');
            }
            if (alt)
                free(alt);
        }
        else if (strcmp(name,"a") == 0)
        {
            if (!closing)
            {
                if (href)
                    free(href);
                href = h2t_attr(p + 1,taglen,"href");
                a_start = b.len;
            }
            else if (href)
            {
                /* "text (url)", unless the text is the url or a mailto */
                char
                    *u = href;
                if (mutilsStrncasecmp(u,"mailto:",7) == 0)
                    u += 7;
                if (*u && *u != '#' &&
                    mutilsStrncasecmp(u,"javascript:",11) != 0 &&
                    (b.len < a_start || strstr(b.s + a_start,u) == NULL))
                {
                    (void) h2t_puts(&b," (");
                    h2t_text(&b,u,strlen(u),utf8,cp1252,latin9,0);
                    (void) h2t_putc(&b,')');
                }
                free(href);
                href = NULL;
            }
        }
        if (strcmp(name,"pre") == 0)
            pre = !closing;

        p = *t ? t + 1 : t;
    }
    if (href)
        free(href);

    /* trim: no spaces at line starts, no trailing empty lines */
    if (b.s == NULL)
    {
        b.s = ms_strdup0("");
        return(b.s);
    }
    {
        char
            *r = b.s,
            *w = b.s;
        int
            at_start = 1;
        for (; *r; r++)
        {
            if (at_start && *r == ' ' && !pre)
                continue;
            at_start = (*r == '\n');
            *w++ = *r;
        }
        *w = '\0';
        while (w > b.s && (w[-1] == '\n' || w[-1] == ' '))
            *--w = '\0';
    }
    (void) h2t_putc(&b,'\n');
    return(b.s);
}

/*
** read a (text) file into a NUL terminated string
** returns malloc'ed content, NULL on error (message printed)
*/
char *read_text_file(const char *path,size_t max_size)
{
    FILE
        *fp;
    char
        *s = NULL;
    size_t
        len = 0,
        size = 0,
        n;
    char
        chunk[8192];

    fp = fopen(path,"rb");
    if (fp == NULL)
    {
        errorMsg("Could not open file: %s (%s)",path,ERR_STR);
        return(NULL);
    }
    while ((n = fread(chunk,1,sizeof(chunk),fp)) > 0)
    {
        if (len + n + 1 > max_size)
        {
            errorMsg("File is too large (more than %lu bytes): %s",
                     (unsigned long) max_size,path);
            (void) fclose(fp);
            if (s)
                free(s);
            return(NULL);
        }
        if (len + n + 1 > size)
        {
            char
                *ns;
            size = (len + n + 1) * 2;
            ns = (char *) realloc(s,size);
            if (ns == NULL)
            {
                errorMsg("Out of memory reading %s",path);
                (void) fclose(fp);
                if (s)
                    free(s);
                return(NULL);
            }
            s = ns;
        }
        memcpy(s + len,chunk,n);
        len += n;
    }
    (void) fclose(fp);
    if (s == NULL)
        return(ms_strdup0(""));
    s[len] = '\0';
    /* a NUL byte inside would cut the text: treat as an error */
    if (strlen(s) != len)
    {
        errorMsg("File contains NUL bytes, not a text file: %s",path);
        free(s);
        return(NULL);
    }
    return(s);
}
