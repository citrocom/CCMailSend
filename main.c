/*
**  main for mailsend - a simple mail sender via SMTP protocol
**
**  Limitations and Comments:
**      I needed to send a alert mail from a bare-bone networked NT machine,
**      but could not find a simple mail sender to do this (not surprised!).
**      so I wrote this one!
**
**
**  Development History:
**      who                  when           why
**      muquit@muquit.com    Mar-23-2001    first cut
**      m.debus@citro-computer.de  Dec-12-2026
**                           [smime] S/MIME signing (-smime-sign ...) by
**                           Markus Debus, CITRO Computer, created with the
**                           help of the AI assistant Claude (Anthropic)
**      m.debus@citro-computer.de  Dec-13-2026
**                           [related] HTML with inline images (-content-id)
**                           as multipart/related, created with the help of
**                           the AI assistant Claude (Anthropic)
**      m.debus@citro-computer.de  Dec-13-2026
**                           [content-id] -content-id applies only to the
**                           next -attach, warnings for unused and duplicate
**                           Content-IDs, created with the help of the AI
**                           assistant Claude (Anthropic)
**      m.debus@citro-computer.de  Dec-17-2026
**                           [ccmailsend] renamed to CCMailSend v1.30 (based
**                           on mailsend 1.20), created with the help of the
**                           AI assistant Claude (Anthropic)
**      m.debus@citro-computer.de  Dec-17-2026
**                           [smime-store] -smime-thumbprint (Windows
**                           certificate store), [smime-encrypt]
**                           -smime-encrypt, created with the help of the AI
**                           assistant Claude (Anthropic)
*/

#define __MAIN__    1

#include "mailsend.h"

#ifdef WINNT
#include <shellapi.h>

/* NEW: convert a UTF-16 string to a malloc'ed UTF-8 string, NULL on error */
static char *wide_to_utf8(const wchar_t *w)
{
    int
        n;
    char
        *u;
    if (w == NULL)
        return(NULL);
    n = WideCharToMultiByte(CP_UTF8,0,w,-1,NULL,0,NULL,NULL);
    if (n <= 0)
        return(NULL);
    u = (char *) malloc((size_t) n);
    if (u == NULL)
        return(NULL);
    (void) WideCharToMultiByte(CP_UTF8,0,w,-1,u,n,NULL,NULL);
    return(u);
}

/*
** Windows passes argv in the ANSI code page (e.g. CP1252), which makes
** umlauts in subject, names and file names unusable for a mail that is
** declared as UTF-8. Re-read the command line as UTF-16 and convert every
** argument to UTF-8. On failure the original argv is kept.
*/
static void get_utf8_args(int *argc,char ***argv)
{
    wchar_t
        **wargv;
    char
        **uargv;
    int
        wargc,
        i;

    wargv = CommandLineToArgvW(GetCommandLineW(),&wargc);
    if (wargv == NULL)
        return;
    uargv = (char **) calloc((size_t) wargc + 1,sizeof(char *));
    if (uargv == NULL)
    {
        LocalFree(wargv);
        return;
    }
    for (i = 0; i < wargc; i++)
    {
        uargv[i] = wide_to_utf8(wargv[i]);
        if (uargv[i] == NULL)
        {
            LocalFree(wargv);
            return; /* keep the ANSI argv (small leak, we are starting up) */
        }
    }
    LocalFree(wargv);
    *argc = wargc;
    *argv = uargv;
}
#endif /* WINNT */


/* exits after writing the usage */
static void usage(void)
{
    char
        **p;

    static char
        *options[]=
        {
"  -copyright            - show copyright information",
"  -4                    - Force to use IPv4 address of SMTP server",
"  -6                    - Force to use IPv6 address of SMTP server",
"  -smtp hostname/IP*    - Hostname/IP address of the SMTP server",
"  -port SMTP port       - SMTP port",
"  -domain    domain     - domain name for SMTP HELO/EHLO",
"  -t    to,to..*        - email address/es of the recipient/s",
"  -cc   cc,cc..         - carbon copy address/es",
"  +cc                   - do not ask for Carbon Copy",
"  -ct   seconds         - Connect timeout. Default is 5 seconds",
#if defined(SO_RCVTIMEO)
/* default 10 seconds (was 5) */
"  -read-timeout seconds - Read timeout. Default is 10 seconds",
#endif /* SO_RCVTIMEO */
"  -bc   bcc,bcc..       - blind carbon copy address/es",
"  +bc                   - do not ask for Blind carbon copy",
"  +D                    - do not add Date header",
"  -f    address*        - email address of the sender",
"  -sub  subject         - subject",
"  -list_address file    - a file containing a list of email addresses",
"  -log file             - write log messages to this file",
"  -cs   character set   - for text/plain attachments (default is us-ascii)",
"  -separator character  - separator used with -attach. Default is comma (,)",
"                          If used must be specified before -attach",
"  -enc-type type        - encoding type. base64, 8bit, 7bit etc.",
"                          Default is base64. Special type is \"none\"",
"  -aname name           - name of the attachment. Default is filename",
"  -content-id id        - content-id of the next -attach only. Give it",
"                          right before the -attach of the image",
"  -mime-type type       - MIME type",
"  -disposition val      - \"attachment\" or \"inline\". Default is \"attachment\"",
"  -attach file,mime_type,[i/a] (i=inline,a=attachment)",
"                        - attach this file as attachment or inline",
"  -show-attach          - show attachment in verbose mode, default is no",
"  -show-mime-types      - show the compiled in MIME types",
"  -M    \"one line msg\"  - attach this one line text message",
"  -content-type type    - Content type. Default: multipart/mixed",
"  -msg-body path        - Path of the file to include as body of mail",
"  -embed-image image    - Path of image to embed in HTML",
/* new option -alt-text */
"  -alt-text file|auto   - add a plain text version of the HTML part",
"                          (multipart/alternative). \"auto\" creates it from",
"                          the HTML. The HTML part is -msg-body, the first",
"                          inline text/html -attach or -M with text/html.",
"                          Inline parts with -content-id are kept with the",
"                          HTML (multipart/related). The charset of a text",
"                          file is the -cs value before -alt-text",
"  -H    \"header\"        - Add custom Header",
"  -name \"Full Name\"     - add name in the From header",
"  -v                    - verbose mode",
"  -V                    - show version info",
"  -w                    - wait for a CR after sending the mail",
"  -rt  email_address    - add Reply-To header",
"  -rrr email_address    - request read receipts to this address",
"  -rp                   - return-path address",
"  -ssl                  - SMTP over SSL",
/* -starttls mandatory, new options -cafile and -no-verify */
"  -starttls             - use STARTTLS (mandatory: abort if not available)",
"  -cafile file          - verify server certificate against CAs in PEM file",
"  -no-verify            - do NOT verify the server certificate (insecure!)",
/* [smime] S/MIME signing and encryption */
"  -smime-sign           - sign the mail with S/MIME (see doc/smime.md)",
"  -smime-cert file      - certificate and key: PFX/P12 or PEM",
"  -smime-key file       - private key (PEM), if not in -smime-cert",
"  -smime-chain file     - intermediate certificates to include (PEM, or",
"                          one certificate in DER format, .cer)",
"  -smime-pass-file file - password of the key: first line of the file",
"  -smime-pass password  - password of the key (visible in the process",
"                          list, better use -smime-pass-file or the",
"                          environment variable MAILSEND_SMIME_PASS)",
"  -smime-opaque         - opaque-signed (application/pkcs7-mime) instead",
"                          of clear-signed (multipart/signed)",
"  -smime-no-from-check  - only warn if the From address is not in the",
"                          certificate (default: abort with exit code 13)",
/* [smime-store], [smime-encrypt] */
"  -smime-thumbprint hex - Windows: certificate and key from the personal",
"                          certificate store (current user, then local",
"                          machine), SHA-1 thumbprint; also for keys that",
"                          can not be exported (smart card, token)",
"  -smime-encrypt        - encrypt the mail with S/MIME (AES-256), also",
"                          together with -smime-sign",
"  -smime-encrypt-cert file - certificate(s) of the recipients (PEM, may",
"                          hold several, or DER .cer); give it once per",
"                          file. With -smime-sign the sender is added",
"  -smime-no-recip-check - only warn if a recipient has no certificate or",
"                          his certificate is not meant for encryption",
"                          (default: abort with exit code 15)",
"  -auth                 - try CRAM-MD5,LOGIN,PLAIN in that order",
"  -auth-cram-md5        - use AUTH CRAM-MD5 authentication",
"  -auth-plain           - use AUTH PLAIN authentication",
"  -auth-login           - use AUTH LOGIN authentication",
"  -user username        - username for ESMTP authentication",
"  -pass password        - password for ESMTP authentication",
"  -example              - show examples",
"  -ehlo                 - force EHLO",
"  -info                 - show SMTP server information",
"  -help                 - shows this help",
"  -q                    - quiet",
            (char *) NULL
        };
    (void) printf("\n");
    (void) printf(" Version: %.1024s\n\n",MAILSEND_VERSION + 5);
    (void) printf(" Copyright: %.1024s\n\n",NO_SPAM_STATEMENT);
#ifdef HAVE_OPENSSL
    (void) fprintf(stdout," (Compiled with OpenSSL version: %s)\n",
                   MS_OPENSSL_VERSION_TEXT);
#else
    (void) fprintf(stdout," (Not compiled with OpenSSL)\n");
#endif /* HAVE_OPENSSL */

    (void) printf(" usage: CCMailSend [options]\n");
    (void) printf(" Where the options are:\n");

    for (p=options; *p != NULL; p++)
        (void) printf("%s\n",*p);

    (void) fprintf(stdout,"\n The options with * must be specified\n");
    (void) fprintf(stdout,
" Environment variables:\n"
"  SMTP_USER_PASS for plain text password (-pass)\n"
"  MAILSEND_SMIME_PASS for the password of the S/MIME key\n"
"  (order: -smime-pass-file, -smime-pass, MAILSEND_SMIME_PASS)\n"
"\n"
" Exit codes:\n"
"  0  mail accepted by the server\n"
"  1  invalid options, local file problems, other errors\n"
"  2  could not connect: connection refused (port closed or no service\n" /* / */
"     on this port), rarely another network error (e.g. network\n"
"     unreachable)\n"
"  3  TLS error (handshake, certificate, STARTTLS not available)\n"
"  4  authentication failed or not possible\n"
"  5  rejected by the server (greeting, EHLO, sender, recipient, mail)\n"
"  6  connection lost or no reply from the server after the connection\n"
"     was established (-read-timeout)\n"
"  7  host name of the SMTP server could not be resolved (DNS)\n"
"  8  connection timed out: no answer within -ct seconds (server down,\n"
"     wrong address or blocked by a firewall)\n"
"  9  S/MIME: certificate or key file missing or not readable\n"
" 10  S/MIME: wrong or missing password for the key\n"
" 11  S/MIME: private key does not match the certificate\n"
" 12  S/MIME: certificate expired or not yet valid\n"
" 13  S/MIME: From address is not in the certificate\n"
" 14  S/MIME: signing failed\n"
" 15  S/MIME: a recipient has no certificate, or encryption failed\n"
"\n"
" Codes 2, 7 and 8 mean \"could not connect\". The reason is also shown\n"
" in the error message and in the last line of the log file (-log):\n"
" \"Finished, exit code N (reason)\"\n");
}

#if 0
static void show_examplesX(void)
{
    (void) fprintf(stdout," Example (Note: type without newline):\n");
(void) fprintf(stdout,
" Show server info\n"
" ================\n"
" CCMailSend -v -info -port 587 -smtp smtp.gmail.com\n"
" CCMailSend -v -info -ssl -port 465 -smtp smtp.gmail.com\n"
" CCMailSend -v -info -smtp smtp.example.com -ct 2\n\n");

(void) fprintf(stdout,
" STARTTLS + AUTHENTICATION\n"
" =========================\n");
(void) fprintf(stdout,
" CCMailSend -to user@gmail.com -from user@gmail.com\n"
" -starttls -port 587 -auth\n"
" -smtp smtp.gmail.com\n"
" -sub test +cc +bc -v\n"
" -user you -pass \"your_password\"\n");
(void) fprintf(stdout,
" Note: Password can be set by env var SMTP_USER_PASS instead of -pass\n\n");

(void) fprintf(stdout,
" SSL + AUTHENTICATION\n"
" ====================\n");
(void) fprintf(stdout,
" CCMailSend -to user@gmail.com -from user@gmail.com\n"
" -ssl -port 465 -auth\n"
" -smtp smtp.gmail.com\n"
" -sub test +cc +bc -v\n"
" -user you -pass \"your_password\"\n\n");
(void) fprintf(stdout,
" As -auth is specified, CRAM-MD5, LOGIN, PLAIN will be tried in that order.\n"
" Use -auth-cram-md5, -auth-plan, -auth-login for specific auth mechanism.\n\n"
" Note: Password can be set by env var SMTP_USER_PASS instead of -pass\n\n");

(void) fprintf(stdout,
" Attachments\n"
" ===========\n");
(void) fprintf(stdout,
" CCMailSend -f user@example.com -smtp 10.100.30.1\n"
"  -t user@example.com -sub test -attach \"file.txt,text/plain\"\n"
"  -attach \"/usr/file.gif,image/gif\" -attach \"file.jpeg,image/jpg\"\n\n");

(void) fprintf(stdout,
" The name of the attachment will be file.gif and file.jpeg.\n"
" If you want the name to be different, add the fourth argument with -attach.\n"
" Note: you MUST have to give the attachment type in this case\n\n");

(void) fprintf(stdout,
" CCMailSend -f user@example.com -smtp 10.100.30.1\n"
"  -t user@example.com -sub test -attach \"file.txt,text/plain\"\n"
"  -attach \"/usr/file.gif,image/gif,a,bar.gif\" -attach \"file.jpeg,image/jpg\"\n\n");


(void) fprintf(stdout,
" CCMailSend -f user@example.com -smtp 192.168.0.2\n"
"  -t user@example.com -sub test +cc +bc\n"
"  -attach \"c:\\file.gif,image/gif\" -M \"Sending a GIF file\"\n\n");

(void) fprintf(stdout,
" CCMailSend -f user@example.com -smtp 192.168.0.2\n"
"  -t user@example.com -sub test +cc +bc -cs \"ISO-8859-1\"\n"
"  -attach \"file2.txt,text/plain\"\n\n");

(void) fprintf(stdout,
" Inline Attachment\n"
" =================\n");
    (void) fprintf(stdout,
" CCMailSend -f user@example.com -d example.com -smtp 10.100.30.1\n"
"  -t user@example.com -sub test -attach \"nf.jpg,image/jpeg,i\"\n"
"  -M \"body line1: content disposition is inline\"\n"
"  -M \"body line2: this is line2 of the body\"\n\n");
}
#endif /* if 0 */

/*
** open the log file before all other options are parsed, so
** that errors in options and everything else is logged. Before, -log was
** only active from its position on the command line.
** returns 0 on success (or no -log), -1 if the log file can not be opened
*/
static int open_log_early(int argc,char **argv)
{
    int
        i;
    for (i = 1; i < argc - 1; i++)
    {
        if (argv[i][0] == '-' && strncmp("log",argv[i] + 1,3) == 0)
        {
            g_log_fp = fopen(argv[i + 1],"a");
            if (g_log_fp == NULL)
            {
                errorMsg("Could not open log file %s for writing (%s)",
                         argv[i + 1],strerror(errno));
                return(-1);
            }
            mutilsSafeStrcpy(g_log_file,argv[i + 1],sizeof(g_log_file)-1);
            return(0);
        }
    }
    return(0);
}

/*
** write the command line to the log, the password masked
*/
static void log_command_line(int argc,char **argv)
{
    char
        line[8192];
    size_t
        len;
    int
        i,
        mask_next = 0;
    const char
        *a;

    (void) snprintf(line,sizeof(line),"Command line:");
    for (i = 0; i < argc; i++)
    {
        a = mask_next ? "*****" : argv[i];
        /* -pass is also accepted as -pa... (see option parsing) */
        mask_next = (argv[i][0] == '-' && strncmp("pa",argv[i] + 1,2) == 0);
        if (argv[i][0] == '-' && strcmp(argv[i] + 1,"smime-pass") == 0)
            mask_next = 1; /* [smime] */
        len = strlen(line);
        if (len + strlen(a) + 4 >= sizeof(line))
            break;
        if (*a == '\0' || strpbrk(a," \t") != NULL)
            (void) snprintf(line + len,sizeof(line) - len," \"%s\"",a);
        else
            (void) snprintf(line + len,sizeof(line) - len," %s",a);
    }
    write_log("%s\n",line);
}

/*
** crash and abort handlers. They write a last line to the log
** file, so a crash can be told apart from a hanging or killed process
** (in that case the "Finished" line is missing).
*/
#ifdef WINNT
static LONG WINAPI crash_filter(EXCEPTION_POINTERS *ep)
{
    unsigned long
        code = 0;
    void
        *addr = NULL;
    if (ep != NULL && ep->ExceptionRecord != NULL)
    {
        code = (unsigned long) ep->ExceptionRecord->ExceptionCode;
        addr = ep->ExceptionRecord->ExceptionAddress;
    }
    log_stderr("\nCRASH: unhandled exception 0x%08lX at address %p (%s)\n",
               code,addr,MAILSEND_VERSION + 5);
    write_log("Finished abnormally (crash)\n");
    close_log();
    return(EXCEPTION_EXECUTE_HANDLER); /* terminate, exit code = exception */
}

static BOOL WINAPI abort_handler(DWORD ev)
{
    const char
        *what = "terminated";
    switch (ev)
    {
        case CTRL_C_EVENT:        what = "Ctrl+C"; break;
        case CTRL_BREAK_EVENT:    what = "Ctrl+Break"; break;
        case CTRL_CLOSE_EVENT:    what = "console window closed"; break;
        case CTRL_LOGOFF_EVENT:   what = "user logoff"; break;
        case CTRL_SHUTDOWN_EVENT: what = "system shutdown"; break;
    }
    log_stderr("\nAborted (%s)\n",what);
    write_log("Finished abnormally (aborted)\n");
    close_log();
    return(FALSE); /* continue with the default handler: terminate */
}
#else
static void crash_signal(int sig)
{
    log_stderr("\nCRASH: signal %d (%s)\n",sig,MAILSEND_VERSION + 5);
    write_log("Finished abnormally (crash)\n");
    close_log();
    signal(sig,SIG_DFL);
    raise(sig);
}

static void abort_signal(int sig)
{
    log_stderr("\nAborted by signal %d\n",sig);
    write_log("Finished abnormally (aborted)\n");
    close_log();
    signal(sig,SIG_DFL);
    raise(sig);
}
#endif /* WINNT */

static void install_crash_handlers(void)
{
#ifdef WINNT
    (void) SetUnhandledExceptionFilter(crash_filter);
    (void) SetConsoleCtrlHandler(abort_handler,TRUE);
#else
    signal(SIGSEGV,crash_signal);
    signal(SIGBUS,crash_signal);
    signal(SIGFPE,crash_signal);
    signal(SIGILL,crash_signal);
    signal(SIGABRT,crash_signal);
    signal(SIGINT,abort_signal);
    signal(SIGTERM,abort_signal);
    signal(SIGHUP,abort_signal);
#endif /* WINNT */
}

/*
** Copy a command line value into a fixed size buffer. Values that do not
** fit are an error (before they were truncated silently, which led to
** mysterious authentication failures with long passwords).
** returns 0 on success, -1 if the value is too long
*/
static int copy_arg(char *dst,size_t dstsize,const char *value,
                    const char *what)
{
    size_t
        len = strlen(value);
    if (len >= dstsize)
    {
        errorMsg("%s is too long (%lu characters, maximum is %lu)",
                 what,(unsigned long) len,(unsigned long) (dstsize - 1));
        return(-1);
    }
    memcpy(dst,value,len + 1);
    return(0);
}

/*
** Header/command injection protection: values that end up in SMTP
** commands or mail headers must not contain CR or LF. Otherwise e.g. a
** subject "x\r\nBcc: someone" taken from a script variable would add
** headers or recipients.
** returns 0 if ok, -1 (after an error message) otherwise
*/
static int check_no_crlf(const char *value,const char *what)
{
    if (value != NULL && strpbrk(value,"\r\n") != NULL)
    {
        errorMsg("Line breaks (CR/LF) are not allowed in %s",what);
        return(-1);
    }
    return(0);
}

static int check_attachment_list(Sll *list,const char *what)
{
    Sll
        *l;
    Attachment
        *a;
    int
        err = 0;
    for (l = list; l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a == NULL)
            continue;
        err |= check_no_crlf(a->attachment_name,what);
        err |= check_no_crlf(a->mime_type,what);
        err |= check_no_crlf(a->charset,what);
        err |= check_no_crlf(a->content_id,what);
        err |= check_no_crlf(a->content_transfer_encoding,what);
        err |= check_no_crlf(a->content_disposition,what);
    }
    return(err ? -1 : 0);
}

/*
** [content-id] warn about a -content-id without a following -attach and
** about the same Content-ID on more than one attachment. Markus Debus,
** CITRO Computer, created with the help of the AI assistant Claude
** (Anthropic)
*/
static void check_content_ids(void)
{
    Sll
        *l,
        *l2;
    Attachment
        *a,
        *b;

    if (*g_content_id != '\0')
    {
        log_stderr("Warning: -content-id %s is not followed by -attach, "
                   "it is ignored. Give -content-id right before the "
                   "-attach of the image\n",g_content_id);
        write_log("Warning: -content-id %s not followed by -attach, "
                  "ignored\n",g_content_id);
        *g_content_id = '\0';
    }
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a == NULL || a->content_id == NULL)
            continue;
        for (l2 = l->next; l2; l2 = l2->next)
        {
            b = (Attachment *) l2->data;
            if (b && b->content_id && strcmp(a->content_id,b->content_id) == 0)
            {
                log_stderr("Warning: Content-ID %s is used by %s and %s\n",
                           a->content_id,
                           a->file_path ? a->file_path : "?",
                           b->file_path ? b->file_path : "?");
                write_log("Warning: Content-ID %s used more than once\n",
                          a->content_id);
            }
        }
    }
}

static int check_all_for_crlf(char *from,char *to,char *cc,char *bcc,
                              char *sub,char *smtp_server,
                              char *helo_domain,char *rt,char *rrr,
                              char *return_path_addr)
{
    Sll
        *l;
    Address
        *ad;
    int
        err = 0;

    err |= check_no_crlf(from,"the sender address (-f)");
    /*
    ** the original -t/-cc/-bc strings are written into the To:/Cc: headers
    ** as they are. The address list below is split at white space, so a
    ** CR/LF would not be seen there.
    */
    err |= check_no_crlf(to,"the recipient addresses (-t)");
    err |= check_no_crlf(cc,"the Cc addresses (-cc)");
    err |= check_no_crlf(bcc,"the Bcc addresses (-bc)");
    err |= check_no_crlf(sub,"the subject (-sub)");
    err |= check_no_crlf(smtp_server,"the SMTP server name (-smtp)");
    err |= check_no_crlf(helo_domain,"the domain (-domain)");
    err |= check_no_crlf(rt,"the Reply-To address (-rt)");
    err |= check_no_crlf(rrr,"the read receipt address (-rrr)");
    err |= check_no_crlf(return_path_addr,"the return path (-rp)");
    err |= check_no_crlf(g_from_name,"the sender name (-name)");
    err |= check_no_crlf(g_charset,"the character set (-cs)");
    err |= check_no_crlf(g_content_type,"the content type (-content-type)");
    err |= check_no_crlf(g_mime_type,"the MIME type (-mime-type)");
    err |= check_no_crlf(g_content_id,"the content id (-content-id)");
    err |= check_no_crlf(g_content_transfer_encoding,"the encoding (-enc-type)");
    err |= check_no_crlf(g_attach_name,"the attachment name (-aname)");
    err |= check_no_crlf(getenv("NOTIFY_RCPT"),"NOTIFY_RCPT");

    for (l = getAddressList(); l; l = l->next)
    {
        ad = (Address *) l->data;
        if (ad != NULL)
            err |= check_no_crlf(ad->address,"an e-mail address");
    }
    for (l = get_custom_header_list(); l; l = l->next)
        err |= check_no_crlf((char *) l->data,"a custom header (-H)");

    err |= check_attachment_list(get_attachment_list(),"an attachment (-attach)");
    err |= check_attachment_list(get_oneline_attachment_list(),"a -M part");
    err |= check_attachment_list(get_embed_image_attachment_list(),"an embedded image");
    err |= check_attachment_list(get_msg_body_attachment_list(),"the message body (-msg-body)");

    return(err ? -1 : 0);
}

int main(int argc,char **argv)
{
    char
        *x,
        *y,
        buf[BUFSIZ],
        encrypted_pass[128], /* 80 bytes actually */
        *cipher=NULL,
        *option;

    int
        smtp_info=0,
        is_mime=0,
        add_dateh=1,
        port=(-1),
        rc = (-1),
        no_cc=1,
        no_bcc=1,
        i;

    char
        *address_file=NULL,
        *helo_domain=NULL,
        *smtp_server=NULL,
        *attach_file=NULL,
        *msg_body_file=NULL, /* back in 1.17b15 */ 
        *the_msg=NULL,
        *custom_header=NULL,
        *to=NULL,
        *save_to=NULL,
        *save_cc=NULL,
        *save_bcc=NULL,
        *from=NULL,
        *sub=NULL,
        *cc=NULL,
        *bcc=NULL,
        *rt=NULL,
        *rrr=NULL,
        *return_path_addr=NULL;

#ifdef WINNT
    /* Windows: command line as UTF-8 */
    get_utf8_args(&argc,&argv);
    /* show UTF-8 text (verbose output, errors) correctly in the console */
    (void) SetConsoleOutputCP(CP_UTF8);
#endif /* WINNT */

    g_verbose=0;
    g_connect_timeout = DEFAULT_CONNECT_TIMEOUT; /* 5 secs */
    g_read_timeout = DEFAULT_READ_TIMEOUT; /* 10 secs */
    g_exit_code = MS_EXIT_OK;
    g_quiet=0;
    g_wait_for_cr=0;
    g_do_auth=0;
    g_esmtp=0;
    g_auth_plain=0;
    g_auth_cram_md5=0;
    g_auth_login=0;
    g_do_ssl=0;
    g_do_starttls=0;
    g_log_fp = NULL;
    g_show_attachment_in_log = 0;
    g_use_protocol = MSOCK_USE_AUTO; /* detect IPv4 or IPv6 */
    g_force = MUTILS_FALSE;
    g_tls_verify = 1; /* verify server certificate by default */
    memset(g_cafile, 0, sizeof(g_cafile));
    /* [smime] */
    g_smime_sign = 0;
    g_smime_opaque = 0;
    g_smime_no_from_check = 0;
    memset(g_smime_cert, 0, sizeof(g_smime_cert));
    memset(g_smime_key, 0, sizeof(g_smime_key));
    memset(g_smime_chain, 0, sizeof(g_smime_chain));
    memset(g_smime_pass_file, 0, sizeof(g_smime_pass_file));
    memset(g_smime_pass, 0, sizeof(g_smime_pass));
    memset(g_smime_thumbprint, 0, sizeof(g_smime_thumbprint));
    g_smime_encrypt = 0;
    g_smime_no_recip_check = 0;

    memset(g_log_file,0,sizeof(g_log_file));
    memset(g_username,0,sizeof(g_username));
    memset(g_userpass,0,sizeof(g_userpass));
    memset(encrypted_pass, 0, sizeof(encrypted_pass));
    memset(g_from_name,0,sizeof(g_from_name));
	memset(g_content_type,0,sizeof(g_content_type));
    memset(g_attach_sep, 0, sizeof(g_attach_sep));
    memset(g_attach_name, 0, sizeof(g_attach_name));
    memset(g_content_transfer_encoding, 0, sizeof(g_content_transfer_encoding));
    memset(g_mime_type, 0, sizeof(g_mime_type));
    memset(g_content_id, 0, sizeof(g_content_id));
    memset(g_alt_text, 0, sizeof(g_alt_text));
    memset(g_alt_text_charset, 0, sizeof(g_alt_text_charset));

    /* (void) strcpy(g_content_transfer_encoding,"base64"); */ /* no default */
    (void) strcpy(g_content_disposition,"attachment");
    (void) strcpy(g_attach_sep,",");
    (void) strcpy(g_charset,MS_DEFAULT_CHARSET);
    /*
        No default for mime_type, we will detect from file extension
        if no mime type is specified with -mime-type
    */
    /*
    (void) strcpy(g_mime_type,"text/plain");
    */


    /*
    ** log file first, then handlers, start line and command line
    */
    install_crash_handlers();
    msock_set_msg_func(mailsend_msock_msg);
    if (open_log_early(argc,argv) != 0)
    {
        rc = 1;
        goto ExitProcessing;
    }
    if (g_log_fp != NULL)
    {
        write_log("----- %s started -----\n",
                  strncmp(MAILSEND_VERSION,"@(#) ",5) == 0 ?
                  MAILSEND_VERSION + 5 : MAILSEND_VERSION);
        log_command_line(argc,argv);
        /* connect diagnostics of libmsock into the log (console: -v only) */
        msock_set_debug(1);
    }

    for  (i=1; i < argc; i++)
    {
        option=argv[i];
        switch (*(option+1))
        {
            case 'a':
            {
                if (strncmp("attach",option+1,6) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing file to attach");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        attach_file=argv[i];
                        add_attachment_to_list(attach_file);
                    }
                }
                else if (strcmp("alt-text",option+1) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing file or \"auto\" with -alt-text");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_alt_text,argv[i],sizeof(g_alt_text)-1);
                        /* the charset of the text file: -cs given so far */
                        mutilsSafeStrcpy(g_alt_text_charset,g_charset,
                                         sizeof(g_alt_text_charset)-1);
                        if (strcmp(g_alt_text,"auto") != 0)
                        {
                            FILE
                                *afp = fopen(g_alt_text,"rb");
                            if (afp == NULL)
                            {
                                errorMsg("Could not open -alt-text file: %s",
                                         g_alt_text);
                                rc = 1;
                                goto ExitProcessing;
                            }
                            (void) fclose(afp);
                        }
                    }
                }
                else if (strncmp("aname",option+1,5) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing attachment name");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_attach_name,argv[i],sizeof(g_attach_name)-1);
                    }
                }
                else if (strncmp("auth-plain",option+1,
                            strlen("auth-plain"))==0)
                {
                    if (*option == '-')
                    {
                        g_auth_plain=1;
                    }
                }
                else if (strncmp("auth-cram-md5",option+1,
                            strlen("auth-cram-md5"))==0)
                {
                    if (*option == '-')
                    {
                        g_auth_cram_md5=1;
                    }
                }
                else if (strncmp("auth-login",option+1,
                            strlen("auth-login"))==0)
                {
                    if (*option == '-')
                    {
                        g_auth_login=1;
                    }
                }
                else if (strncmp("auth",option+1,
                            strlen("auth"))==0)
                {
                    if (*option == '-')
                    {
                        g_auth_plain=1;
                        g_auth_login=1;
                        g_auth_cram_md5=1;
                        g_auth_login=1;
                        g_do_auth=1;
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }
                break;
            }

            case 'b':
            {
                if (strncmp("bcc",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing BCc address/es");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        bcc=argv[i];
                        save_bcc=mutilsStrdup(bcc);

                        /* collapse all spaces to a comma */
                        mutilsSpacesToChar(bcc,',');
                        addAddressToList(bcc,"Bcc");
                    }
                    else if (*option == '+')
                    {
                        no_bcc=1;
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }
                break;
            }

            case '4':
            {
                if (strncmp("4", option + 1,1) == 0)
                {
                    if (*option == '-')
                    {
                        g_use_protocol = MSOCK_USE_IPV4;
                    }
                }
                break;
            }

            case '6':
            {
                if (strncmp("6", option + 1,1) == 0)
                {
                    if (*option == '-')
                    {
                        g_use_protocol = MSOCK_USE_IPV6;
                    }
                }

                break;
            }



            case 'c':
            {
                /* new option -cafile */
                if (strcmp("cafile",option+1) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing CA file with -cafile");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_cafile,argv[i],sizeof(g_cafile)-1);
                    }
                }
                else if (strncmp("cc",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing Cc address/es");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        cc=argv[i];
                        save_cc=mutilsStrdup(cc);

                        /* collapse all spaces to a comma */
                        mutilsSpacesToChar(cc,',');
                        addAddressToList(cc,"Cc");
                    }
                    else if (*option == '+')
                    {
                        no_cc=1;
                    }
                }
                else if (strncmp("cs",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing character set");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_charset,argv[i],sizeof(g_charset)-1);
                    }

                }
                else if (strncmp("ct", option + 1, 2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing connect timeout with -ct");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        g_connect_timeout = atoi(argv[i]);
                    }
                }
                else if (strncmp("content-type", option+1, 12)==0) 
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing content-type value");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_content_type,argv[i],sizeof(g_content_type)-1);
                    }
                }
                else if (strncmp("content-disposition", option + 1, 12) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing content-disposition value");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if ((strcmp(argv[i],"inline") == 0) || strcmp(argv[i], "attachment") == 0)
                        {
                            mutilsSafeStrcpy(g_content_disposition,argv[i],
                                    sizeof(g_content_disposition)-1);
                        }
                        else
                        {
                            errorMsg("Invalid value for -content-disposition");
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }
                else if (strncmp("content-id", option + 1, 10) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing content-id value");
                            rc = 1;
                            goto ExitProcessing;
                        }

                        mutilsSafeStrcpy(g_content_id,argv[i],sizeof(g_content_id)-1);
                    }

                }
                else if (strncmp("copyright", option + 1, 5) == 0)
                {
                    print_copyright();
                    rc = 0;
                    goto ExitProcessing;
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }
                break;
            }

            case 'D':
            {
                if (strncmp("D",option+1,1) == 0)
                {
                    if (*option == '+')
                    {
                        add_dateh=0;
                    }
                }
                break;
            }


            case 'd':
            {
                if (strncmp("domain",option+1,6) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing domain name");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        helo_domain=argv[i];
                    }
                }
                else if (strncmp("disposition", option + 1, 6) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing content disposition value");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if ((strcmp(argv[i],"inline") == 0) || strcmp(argv[i], "attachment") == 0)
                        {
                            mutilsSafeStrcpy(g_content_disposition,argv[i],sizeof(g_content_disposition)-1);
                        }
                        else
                        {
                            errorMsg("Invalid value for -disposition");
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }

                break;
            }

            case 'e':
            {
                if (strncmp("example",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        show_examples();
                        rc = 1;
                        goto ExitProcessing;
                    }
                }
                else if (strncmp("ehlo",option+1,4) == 0)
                {
                    if (*option == '-')
                    {
                        g_esmtp=1;
                    }
                }
                else if (strncmp("enc-type",option+1,5) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing encoding type");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_content_transfer_encoding,
                                argv[i],
                                sizeof(g_content_transfer_encoding)-1);
                    }
                }
                else if (strncmp("embed-image", option + 1, 7) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing image for -embed-image");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        add_embed_image_to_attachment_list(argv[i]);
                        /* TODO */
                    }

                }
                break;
            }

            case 'f':
            {
                if (strncmp("from",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing From address/es");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        from=argv[i];
                    }
                }
                break;
            }

            case 'x':
            {
                if (strncmp("xforce",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        g_force = MUTILS_TRUE;
                    }
                }
                break;
            }

            case 'h':
            {
                if (strncmp("help",option+1,1) == 0)
                {
                    usage();
                    rc = 0;
                    goto ExitProcessing;
                }
                /* won't be here */
                break;
            }

            case 'i':
            {
                if (strncmp("info",option+1,2) == 0)
                {
                    smtp_info=1;
                }
                break;
            }

            case 'l':
            {
                if (strncmp("list_address",option+1,3) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing address list file"); 
                            rc = 1;
                            goto ExitProcessing;
                        }
                        address_file=argv[i];
                    }
                }

                if (strncmp("log",option+1,3) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing address log file"); 
                            rc = 1;
                            goto ExitProcessing;
                        }
                        /* the log file was already opened by open_log_early() */
                    }
                }
                break;
            }

            case 'p':
            {
                if (strncmp("port",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing SMTP Port with -port");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        port=atoi(argv[i]);
                    }
                }
                else if (strncmp("pass",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing password with -pass");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if (copy_arg(g_userpass,sizeof(g_userpass), /* error instead of truncation */
                                     argv[i],"Password (-pass)") != 0)
                        {
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }

                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }
                break;
            }

            case 'H':
            {
                if (strncmp("Header",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing custom header");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        custom_header=argv[i];
                        add_customer_header_to_list(custom_header);
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }

                break;
            }


            case 'M':
            {
                if (strncmp("Message",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing text message");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        the_msg=xStrdup(argv[i]);
                        add_oneline_to_attachment_list(the_msg);
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }

                break;
            }

            case 'm':
            {
                if (strncmp("mime-type",option+1,9) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing mime type");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(g_mime_type,argv[i],sizeof(g_mime_type)-1);
                    }
                }
                else if (strncmp("msg-body",option+1,5) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing path of message body file");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        msg_body_file = argv[i];
                        add_msg_body_to_attachment_list(argv[i]);
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }
                break;
            }

            case 'n':
            {
                /* new option -no-verify */
                if (strcmp("no-verify",option+1) == 0)
                {
                    if (*option == '-')
                    {
                        g_tls_verify = 0;
                    }
                }
                else if (strncmp("name",option+1,3) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing Name with -n");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if (copy_arg(g_from_name,sizeof(g_from_name), /* error instead of truncation */
                                     argv[i],"Name (-name)") != 0)
                        {
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }

                break;
            }

            case 's':
            {
                /* [smime] S/MIME signing options */
                if (strncmp("smime-",option+1,6) == 0)
                {
                    const char
                        *o = option + 7;
                    char
                        *dst = NULL;
                    size_t
                        dsz = 0;
                    if (*option != '-')
                    {
                        /* +smime-... is ignored like other +options */
                    }
                    else if (strcmp(o,"sign") == 0)
                        g_smime_sign = 1;
                    else if (strcmp(o,"opaque") == 0)
                        g_smime_opaque = 1;
                    else if (strcmp(o,"no-from-check") == 0)
                        g_smime_no_from_check = 1;
                    else if (strcmp(o,"cert") == 0)
                        dst = g_smime_cert, dsz = sizeof(g_smime_cert);
                    else if (strcmp(o,"key") == 0)
                        dst = g_smime_key, dsz = sizeof(g_smime_key);
                    else if (strcmp(o,"chain") == 0)
                        dst = g_smime_chain, dsz = sizeof(g_smime_chain);
                    else if (strcmp(o,"pass-file") == 0)
                        dst = g_smime_pass_file, dsz = sizeof(g_smime_pass_file);
                    else if (strcmp(o,"pass") == 0)
                        dst = g_smime_pass, dsz = sizeof(g_smime_pass);
                    /* [smime-store], [smime-encrypt] */
                    else if (strcmp(o,"thumbprint") == 0)
                        dst = g_smime_thumbprint, dsz = sizeof(g_smime_thumbprint);
                    else if (strcmp(o,"encrypt") == 0)
                        g_smime_encrypt = 1;
                    else if (strcmp(o,"no-recip-check") == 0)
                        g_smime_no_recip_check = 1;
                    else if (strcmp(o,"encrypt-cert") == 0)
                    {
                        i++;
                        if (i == argc || *argv[i] == '\0')
                        {
                            errorMsg("Missing value with %s",option);
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if (smime_add_encrypt_cert(argv[i]) != 0)
                        {
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                    else
                    {
                        errorMsg("Unknown option %s",option);
                        rc = 1;
                        goto ExitProcessing;
                    }
                    if (dst != NULL)
                    {
                        i++;
                        if (i == argc || *argv[i] == '\0')
                        {
                            errorMsg("Missing value with %s",option);
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if (strlen(argv[i]) >= dsz)
                        {
                            errorMsg("Value of %s is too long",option);
                            rc = 1;
                            goto ExitProcessing;
                        }
                        mutilsSafeStrcpy(dst,argv[i],(int) dsz - 1);
                    }
                }
                else if (strncmp("smtp",option+1,3) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing smtp server");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        smtp_server=argv[i];
                    }
                }
                else if (strncmp("subject",option+1,3) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing subject with -sub");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        sub=argv[i];
                    }
                }
                else if (strncmp("ssl", option + 1, 3) == 0)
                {
#ifdef HAVE_OPENSSL
                    g_do_ssl=1;
#else
                    log_stderr("Error: '-ssl' not available, not compiled with OpenSSL\n");
                    rc = 1;
                    goto ExitProcessing;
#endif /* HAVE_OPENSSL */

                }
                else if (strncmp("starttls",option+1,3) == 0)
                {
#ifdef HAVE_OPENSSL
                    g_do_starttls=1;
#else
                    log_stderr("Error: '-starttls' not available, not compiled with OpenSSL\n");
                    rc = 1;
                    goto ExitProcessing;
                    
#endif /* HAVE_OPENSSL */
                }
                else if (strncmp("show-attach", option + 1, 9) == 0)
                {
                    g_show_attachment_in_log = 1;
                }
                else if (strncmp("show-mime-types",option+1,9) == 0)
                {
                    show_mime_types();
                    rc = 0;
                    goto ExitProcessing;
                }

                else if (strncmp("separator", option + 1, 4) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing separator");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        (void) snprintf(g_attach_sep,sizeof(g_attach_sep)-1,"%s",argv[i]);
                        if (strlen(g_attach_sep) != 1)
                        {
                            errorMsg("Invalid separator character specified");
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }

                break;
            }

            case 'u':
            {
                if (strncmp("user",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            errorMsg("Missing smtp server");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        if (copy_arg(g_username,sizeof(g_username), /* error instead of truncation */
                                     argv[i],"User name (-user)") != 0)
                        {
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }

                break;
            }



            case 'v':
            {
                if (strncmp("verbose",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        g_verbose=1;
                        msock_set_debug(g_verbose);
                    }
                }
                break;
            }

            case 'q':
            {
                if (strncmp("quiet",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        g_quiet=1;
                    }
                }
                break;
            }
            

            case 'V':
            {
                log_stderr("Version: %.1024s\n",MAILSEND_VERSION + 5);
#ifdef HAVE_OPENSSL
                log_stderr("Compiled with OpenSSL: %s\n",
                               MS_OPENSSL_VERSION_TEXT);
#else
                log_stderr("Not compiled with OpenSSL, some auth methods will be unavailable\n");
#endif /* ! HAVE_OPENSSL */
                rc = 0;
                goto ExitProcessing;
                break;
            }

           case 't':
           {
                if (strncmp("to",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            log_stderr("Error: missing to addresses\n");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        to=argv[i];
                        save_to=mutilsStrdup(to);
                        if (save_to == NULL)
                        {
                            errorMsg("memory allocation problem for -to");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        save_to=fix_to(save_to);
                        to=fix_to(to);
                        /* collapse all spaces to a comma */
                        mutilsSpacesToChar(to,',');

                        /* add addresses to a singly linked list */
                        addAddressToList(to,"To");
                        /* Note: to is modified now! */
                    }
                }
                break;
            }

            case 'r':
            {
                if (strncmp("rrr",option+1,3) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            log_stderr("Error: missing to addresses for -rrr\n");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        rrr=mutilsStrdup(argv[i]);
                        if (rrr == NULL)
                        {
                            errorMsg("memory allocation problem for -rrr");
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }
                else if (strncmp("rt",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            log_stderr("Error: missing to addresses for -rt\n");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        rt=mutilsStrdup(argv[i]);
                        if (rt == NULL)
                        {
                            errorMsg("memory allocation problem for -rt");
                            rc = 1;
                            goto ExitProcessing;
                        }
                    }
                }
                else if (strncmp("rp",option+1,2) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            log_stderr("Error: missing return-path address for -rp\n");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        return_path_addr=argv[i];
                    }
                }
                else if (strncmp("read-timeout",option+1,12) == 0)
                {
                    if (*option == '-')
                    {
                        i++;
                        if (i == argc)
                        {
                            log_stderr("Error: missing to addresses for -read_timeout\n");
                            rc = 1;
                            goto ExitProcessing;
                        }
                        g_read_timeout = atoi(argv[i]);
                    }
                }
                else
                {
                    errorMsg("Unknown flag: %s\n",option);
                    rc = 1;
                    goto ExitProcessing;
                }

                break;
            }

            case 'w':
            {
                if (strncmp("wait",option+1,1) == 0)
                {
                    if (*option == '-')
                    {
                        g_wait_for_cr=1;
                    }
                }

                break;
            }

            default:
            {
                log_stderr("Error: Unrecognized option: %s\n",
                               option);
                rc = 1;
                goto ExitProcessing;
            }


        }
    }

#ifdef WINNT
    /* read the password as UTF-16 too, so umlauts arrive as UTF-8 */
    {
        const wchar_t
            *wx = _wgetenv(L"SMTP_USER_PASS");
        x = wx ? wide_to_utf8(wx) : NULL;
    }
#else
    x=getenv("SMTP_USER_PASS");
#endif /* WINNT */
    y=NULL;
    if (x && y)
    {
        log_stderr("SMTP_USER_PASS and SMTP_USER_PASS_ENC can not be set. Exiting..\n");
        rc = 1;
        goto ExitProcessing;
    }
    if (x)
    {
        if (*g_userpass == '\0')
        {
            if (copy_arg(g_userpass,sizeof(g_userpass),x, /* error instead of truncation */
                         "Password (SMTP_USER_PASS)") != 0)
            {
                rc = 1;
                goto ExitProcessing;
            }
        }
    }

#ifdef HAVE_OPENSSL
    if (g_do_ssl && g_do_starttls)
    {
        log_stderr("Options -ssl and -starttls are mutually exclusive\n");
        rc = 1;
        goto ExitProcessing;
    }
#endif /* HAVE_OPENSSL */

    /* only set up TLS when it can be used (-ssl, -starttls, -info) */
    if (g_do_ssl || g_do_starttls || smtp_info)
    {
        if (initialize_openssl(cipher) != 0)
        {
            errorMsg("Could not initialize TLS");
            rc = g_exit_code ? g_exit_code : MS_EXIT_TLS;
            goto ExitProcessing;
        }
    }

    if (port == -1)
        port=MAILSEND_SMTP_PORT;
    if (smtp_info)
    {
        if (smtp_server == NULL)
            smtp_server="localhost";
    }
    if (smtp_info && smtp_server)
    {
        if (helo_domain == NULL)
            helo_domain="localhost";
        rc = show_smtp_info(smtp_server,port,helo_domain);
        if (rc < 0)
            rc = g_exit_code ? g_exit_code : MS_EXIT_USAGE;
        goto ExitProcessing;
    }


    /*
    print_attachment_list();
    print_oneline_attachment_list();
    */

    /*
    ** attaching a file or a one line message will make the mail a 
    ** MIME mail
    */
    if (attach_file || the_msg || msg_body_file)
    {
        is_mime=1;
    }

    if (smtp_server == NULL)
    {
        memset(buf,0,sizeof(buf));
        x=askFor(buf,sizeof(buf)-1,"SMTP server address/IP: ",EMPTY_NOT_OK);
        if (x)
            smtp_server=xStrdup(x);
    }

    if (helo_domain == NULL)
    {
        /*
        memset(buf,0,sizeof(buf));
        x=askFor(buf,sizeof(buf)-1,"Domain: ",EMPTY_NOT_OK);
        if (x)
            helo_domain=xStrdup(x);
        */
        /* use localhost */
        helo_domain=xStrdup("localhost");
    }

    if (from == NULL)
    {
        memset(buf,0,sizeof(buf));
        x=askFor(buf,sizeof(buf)-1,"From: ",EMPTY_NOT_OK);
        if (x)
            from=xStrdup(x);
    }

    /* if address file specified, add the addresses to the list as well */
    if (address_file != NULL)
    {
        addAddressesFromFileToList(address_file);
        printAddressList();
    }

   /*
    ** The To address must be speicifed, even if the file with the list of
    ** addresses is specified. The specified To will be shown in the 
    ** envelope. None of the To, Cc and Bcc from the address list file will
    ** be shown anywhre.. that's how I like it. I hate long To, Cc or Bcc.
    ** muquit@muquit.com, Thu Mar 29 11:56:45 EST 2001 
    */

    if (save_to == NULL)
    {
        /* don't ask for To add addresses are specified with -l file */
        if (getAddressList() == NULL)
        {
            memset(buf,0,sizeof(buf));
            x=askFor(buf,sizeof(buf)-1,"To: ",EMPTY_NOT_OK);
            if (x)
            {
                save_to=xStrdup(x);
                addAddressToList(x,"To");
            }
        }
    }

    /*
    ** if msg file specified, dont ask for unneeded things, as it could
    ** be used from other programs, and it will wait for input
    ** muquit@muquit.com Tue Apr 10 18:02:12 EST 2001 
    */

#ifdef WINNT
    if (attach_file == NULL && isInConsole(_fileno(stdin)))
#else
    if (attach_file == NULL && isatty(fileno(stdin)))
#endif /* WINNT */
    {
        if (save_cc == NULL && !no_cc)
        {
            memset(buf,0,sizeof(buf));
            x=askFor(buf,sizeof(buf)-1,"Carbon copy: ",EMPTY_OK);
            if (x)
            {
                save_cc=xStrdup(x);
                addAddressToList(x,"Cc");
            }
        }

        if (save_bcc == NULL && ! no_bcc)
        {
            memset(buf,0,sizeof(buf));
            x=askFor(buf,sizeof(buf)-1,"Blind Carbon copy: ",EMPTY_OK);
            if (x)
            {
                save_bcc=xStrdup(x);
                addAddressToList(x,"BCc");
            }
        }

        if (sub == NULL)
        {
            memset(buf,0,sizeof(buf));
            x=askFor(buf,sizeof(buf)-1,"Subject: ",EMPTY_OK);
            if (x)
                sub=xStrdup(x);
        }

        /*
        ** ask for credentials only if authentication was requested; TLS
        ** alone does not need them (e.g. a relay with STARTTLS but no AUTH).
        ** Before, -ssl/-starttls always asked for user and password.
        */
        if (g_do_auth || g_auth_login || g_auth_plain || g_auth_cram_md5)
        {
            if (*g_username == '\0')
            {
                memset(buf,0,sizeof(buf));
                x=askFor(buf,sizeof(buf)-1,"Auth user: ",EMPTY_NOT_OK);
                if (x)
                {
                    if (copy_arg(g_username,sizeof(g_username),x, /* error instead of truncation */
                                 "User name") != 0)
                    {
                        rc = 1;
                        goto ExitProcessing;
                    }
                }
            }

            if (*g_userpass == '\0')
            {
                log_stderr("\nPlease specify auth password with -pass\n");
                log_stderr("Or by environment variable SMTP_USER_PASS\n");
                rc = 1;
                goto ExitProcessing;
            }
        }
    }

    /* reject CR/LF (header/command injection) */
    /* -alt-text needs an HTML part, check before connecting */
    if (alt_text_check() != 0)
    {
        rc = 1;
        goto ExitProcessing;
    }

    check_content_ids();

    if (check_all_for_crlf(from,save_to,save_cc,save_bcc,sub,smtp_server,
                           helo_domain,rt,rrr,return_path_addr) != 0)
    {
        rc = 1;
        goto ExitProcessing;
    }

    rc=validateMusts(from,save_to,smtp_server,helo_domain);
    if (rc != 0)
    {
        rc = 1;
        goto ExitProcessing;
    }

    /*
    ** [smime] load and check certificate and key before connecting, so
    ** that a wrong password etc. never leaves a half sent mail
    */
    if (!g_smime_sign &&
        (*g_smime_cert || *g_smime_key || *g_smime_chain ||
         *g_smime_pass_file || *g_smime_pass || g_smime_opaque ||
         g_smime_no_from_check || *g_smime_thumbprint))
    {
        errorMsg("S/MIME signing options need -smime-sign");
        rc = 1;
        goto ExitProcessing;
    }
    /* [smime-store] the store has certificate and key, no files */
    if (*g_smime_thumbprint &&
        (*g_smime_cert || *g_smime_key || *g_smime_pass_file || *g_smime_pass))
    {
        errorMsg("-smime-thumbprint can not be used together with "
                 "-smime-cert, -smime-key or a password");
        rc = 1;
        goto ExitProcessing;
    }
    /* [smime-encrypt] */
    if (!g_smime_encrypt && g_smime_no_recip_check)
    {
        errorMsg("-smime-no-recip-check needs -smime-encrypt");
        rc = 1;
        goto ExitProcessing;
    }
    if (MS_SMIME_ACTIVE && smime_prepare(from) != 0)
    {
        rc = g_exit_code ? g_exit_code : MS_EXIT_USAGE;
        goto ExitProcessing;
    }

#ifdef UNIX
    signal(SIGPIPE,SIG_IGN);
#endif /* UNIX */

#if 0
    {
        MutilsTime
            mt;
        char
            timebuf[64];
        mutils_time_now(&mt);
        mutils_time_fmt(&mt, timebuf, sizeof(timebuf));
        log_stderr("timebuf: %s\n",timebuf);
        return 1;
    }
#endif /* 0 */

    /* version is logged at the start (open_log_early) */
    rc=send_the_mail(from,save_to,save_cc,save_bcc,sub,smtp_server,port,
                helo_domain,attach_file,msg_body_file,the_msg,is_mime,rrr,rt,add_dateh,return_path_addr);

    if (rc == 0)
    {
        if (isInteractive())
        {
            if (!g_quiet)
            {
                (void) printf("Mail sent successfully\n");
                (void) fflush(stdout);
            }
        }
        if (!g_quiet)
        {
            write_log("Mail sent successfully\n");
        }
    }
    else
    {
        if (isInteractive())
        {
            (void) printf("Could not send mail\n");
        }
        write_log("Could not send mail\n");
    }

    if (isInteractive())
    {
        if (g_wait_for_cr)
        {
            printf("\nPress Enter to Exit: ");
            x=fgets(buf,sizeof(buf)-1,stdin);
        }
    }

    if (rc != 0)
    {
        /* specific exit code of the first detected error (see -help) */
        rc = g_exit_code ? g_exit_code : MS_EXIT_USAGE;
    }

ExitProcessing:
    smime_cleanup(); /* [smime] */
    memset(g_smime_pass, 0, sizeof(g_smime_pass));
    log_finish(rc); /* last line: "Finished, exit code N" */
    close_log();
    return (rc);
}
