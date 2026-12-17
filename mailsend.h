#ifndef MAILSEND_H
#define MAILSEND_H

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>

#include <math.h>


#include "mutils.h"
#include "msock.h"
#include "sll.h"

#ifdef UNIX
#include <signal.h>
#endif /* UNIX */

#ifdef HAVE_OPENSSL

#include <openssl/ssl.h>
#include <openssl/rand.h>
#include <openssl/err.h>
#include <openssl/rand.h>
#include <openssl/md5.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>

#endif /* HAVE_OPENSSL */


/*
**  header for mailsend - a simple mail sender via SMTP
**  $Id: mailsend.h,v 1.3 2002/06/22 21:17:29 muquit Exp $
**
**  Development History:
**      who                  when           why
**      muquit@muquit.com    Mar-23-2001    first cut
*/

#define MFL __FILE__,__LINE__

/*
** [ccmailsend] CCMailSend: mailsend 1.20 plus the CITRO Computer patches,
** renamed and versioned on its own (v1.30 and later). Markus Debus,
** CITRO Computer, created with the help of the AI assistant Claude
** (Anthropic)
*/
#define MAILSEND_VERSION    "@(#) CCMailSend v1.31 (based on mailsend 1.20)"
#define MAILSEND_PROG       "CCMailSend"
#define MAILSEND_AUTHOR     "muquit@muquit.com"
#define MAILSEND_URL        "http://www.muquit.com/"
#define NO_SPAM_STATEMENT   "MIT. It is illegal to use this software for Spamming"

#define MAILSEND_SMTP_PORT  25
#define MAILSEND_DEF_SUB    ""

#define A_SPACE ' '
#define A_DASH  '-'

#define EMPTY_OK        0x01
#define EMPTY_NOT_OK    0x02

#define FILE_TYPE_DOS       0x00000001
#define FILE_TYPE_UNIX      0x00000002
#define FILE_TYPE_BINARY    0x00000004

#define DEFAULT_CONNECT_TIMEOUT   5 /* seconds */
#define DEFAULT_READ_TIMEOUT      10 /* seconds (was 5) */


#ifdef EXTERN
#undef EXTERN
#endif /* EXTERN */

#ifndef __MAIN__
#define EXTERN extern
#else 
#define EXTERN
#endif /* __MAIN__ */

/* _snprintf only for old MSVC (no C99 snprintf), see mutils.h */
#if defined(WINNT) && defined(_MSC_VER) && _MSC_VER < 1900
#define snprintf _snprintf
#endif

#define CFL __FILE__,__LINE__

#define CHECK_MALLOC(x) \
do \
{ \
    if (x == NULL) \
    { \
        log_stderr("%s (%d) - Memory allocation failed\n",CFL); \
        exit_error(); /* was exit(0) = success */ \
    }\
}while(0)

#define CHECK_USERNAME(mech) \
do \
{ \
    if (*g_username == '\0') \
    { \
        log_stderr("\nError: No user name specified for 'AUTH %s'\n",mech); \
        log_stderr("       use the flag '-user username'\n\n"); \
        set_exit_code(MS_EXIT_AUTH);\
        rc=(-1);\
        goto cleanup; \
    }\
}while(0)

#define CHECK_USERPASS(mech) \
do \
{ \
    if (*g_userpass == '\0') \
    { \
        log_stderr("\nError: No password specified for user %s for 'AUTH %s'\n",g_username,mech); \
        log_stderr("       user '-pass password' or env var SMTP_USER_PASS\n\n"); \
        set_exit_code(MS_EXIT_AUTH);\
        rc=(-1);\
        goto cleanup; \
    }\
}while(0)

#define RETURN_IF_NOT_ZERO(rc) \
do \
{ \
    if (rc != 0) \
    { \
        return(rc); \
    } \
}while(0)

#define CHECK_WRITE_STATUS(n) \
do \
{ \
    if (n <= 0) \
    { \
        goto ExitProcessing; \
    } \
}while(0)


#define ERR_STR strerror(errno)

#define CONTENT_DISPOSITION_INLINE     0x01
#define CONTENT_DISPOSITION_ATTACHMENT 0x02

/* only suport base64 at this time */
/* as of Jul-01-2013 */
#define ENCODE_7BIT             0x01 /* default for text/plain */
#define ENCODE_8BIT             0x02
#define ENCODE_BASE64           0x03
#define ENCODE_QUOTED_PRINTABLE 0x04
#define ENCODE_NONE             0x05

/* renamed from DEFAULT_CHARSET: windows.h (wingdi.h) defines
   DEFAULT_CHARSET as 1, depending on the include order g_charset could have
   been set from the integer 1 (idea from the fork llcepick/mailsend) */
#define MS_DEFAULT_CHARSET "utf-8"

/* OpenSSL_version() instead of SSLeay_version(), deprecated since
   OpenSSL 1.1.0 (idea from the fork cotequeiroz/mailsend) */
#ifdef HAVE_OPENSSL
#if OPENSSL_VERSION_NUMBER < 0x10100000L
#define MS_OPENSSL_VERSION_TEXT SSLeay_version(SSLEAY_VERSION)
#else
#define MS_OPENSSL_VERSION_TEXT OpenSSL_version(OPENSSL_VERSION)
#endif
#endif /* HAVE_OPENSSL */

EXTERN int  g_verbose;
EXTERN int  g_connect_timeout;
EXTERN int  g_read_timeout;
EXTERN int  g_wait_for_cr;
EXTERN int  g_do_ssl;
EXTERN int  g_do_starttls;
EXTERN int  g_quiet;
EXTERN int  g_do_auth;
EXTERN int  g_esmtp;
EXTERN int  g_auth_plain;
EXTERN int  g_auth_cram_md5;
EXTERN int  g_auth_login;
EXTERN char g_charset[33];
EXTERN char g_username[256];   /* was 64: longer values were cut silently */
EXTERN char g_userpass[256];
EXTERN char g_from_name[256];
EXTERN char g_content_transfer_encoding[32];
EXTERN FILE *g_log_fp;
EXTERN char g_log_file[MUTILS_PATH_MAX];
EXTERN int  g_show_attachment_in_log;
EXTERN int  g_use_protocol;
EXTERN char g_content_type[64];
EXTERN char g_attach_sep[4];
EXTERN char g_attach_name[64];
EXTERN char g_content_disposition[32];
EXTERN char g_content_id[64];
/* -alt-text: plain text alternative (file or "auto") and its charset */
EXTERN char g_alt_text[MUTILS_PATH_MAX];
EXTERN char g_alt_text_charset[33];
EXTERN char g_mime_type[64];
EXTERN int g_force;

/*
** Exit codes. Before, every error ended with 1.
** The first error that is detected determines the code.
*/
#define MS_EXIT_OK          0   /* mail accepted by the server */
#define MS_EXIT_USAGE       1   /* options, local files, other errors */
#define MS_EXIT_CONNECT     2   /* could not connect: refused or other network
                                   error (reason logged, DNS and
                                   timeout have their own codes 7 and 8) */
#define MS_EXIT_TLS         3   /* TLS handshake/certificate/STARTTLS */
#define MS_EXIT_AUTH        4   /* authentication failed or not possible */
#define MS_EXIT_REJECTED    5   /* rejected by the server */
#define MS_EXIT_CONNLOST    6   /* connection lost / no reply (timeout) */
#define MS_EXIT_DNS         7   /* host name could not be resolved */
#define MS_EXIT_CONNTIMEOUT 8   /* connect timeout (-ct), no answer */
/*
** [smime] S/MIME signing (-smime-sign, smime.c) by Markus Debus, CITRO
** Computer, created with the help of the AI assistant Claude (Anthropic)
*/
#define MS_EXIT_SMIME_CERT  9   /* certificate/key file missing or unreadable */
#define MS_EXIT_SMIME_PASS  10  /* wrong or missing password for the key */
#define MS_EXIT_SMIME_KEY   11  /* key does not match the certificate */
#define MS_EXIT_SMIME_DATE  12  /* certificate expired or not yet valid */
#define MS_EXIT_SMIME_FROM  13  /* From address not in the certificate */
#define MS_EXIT_SMIME_SIGN  14  /* signing failed */
/* [smime-encrypt] Markus Debus, created with the help of Claude (Anthropic) */
#define MS_EXIT_SMIME_ENCRYPT 15 /* recipient without certificate, encryption failed */
EXTERN int g_exit_code;
EXTERN char g_exit_reason[256];   /* reason of g_exit_code for the log */
EXTERN int  g_tls_verify;                    /* 1: verify server certificate (default) */
EXTERN char g_cafile[MUTILS_PATH_MAX];       /* optional CA bundle (PEM) for verification */

/* [smime] S/MIME signing options */
EXTERN int  g_smime_sign;                    /* -smime-sign */
EXTERN int  g_smime_opaque;                  /* -smime-opaque */
EXTERN int  g_smime_no_from_check;           /* -smime-no-from-check */
EXTERN char g_smime_cert[MUTILS_PATH_MAX];   /* -smime-cert (PFX/P12 or PEM) */
EXTERN char g_smime_key[MUTILS_PATH_MAX];    /* -smime-key (PEM) */
EXTERN char g_smime_chain[MUTILS_PATH_MAX];  /* -smime-chain (PEM) */
EXTERN char g_smime_pass_file[MUTILS_PATH_MAX]; /* -smime-pass-file */
EXTERN char g_smime_pass[256];               /* -smime-pass */
/* [smime-store], [smime-encrypt] */
EXTERN char g_smime_thumbprint[128];         /* -smime-thumbprint (Windows store) */
EXTERN int  g_smime_encrypt;                 /* -smime-encrypt */
EXTERN int  g_smime_no_recip_check;          /* -smime-no-recip-check */
/* signing or encryption: the MIME entity is collected and 7bit encoded */
#define MS_SMIME_ACTIVE (g_smime_sign || g_smime_encrypt)


typedef struct _Address
{

    /*
    ** label holds strings like "To" "Cc" "Bcc". 
    ** The address is the email address.
    */

    char
        *label,     /* To: Cc: Bcc: */
        *address;   /* the email address */
}Address;

typedef struct _Attachment
{
    char
        *file_path,
        *file_name,
        *attachment_name,
	    *content_id;

    char
        *oneline_msg;

    char
        *mime_type;

    char
        *content_disposition;

    char
        *content_transfer_encoding,
        *charset;

    int
        attach_separator;

    FILE
        *fp_read;

    char
        mime_tmpfile[MUTILS_PATH_MAX];

    int
        alt_used;   /* already sent inside multipart/alternative */
}Attachment;

/* the mail sturct */
typedef struct _TheMail
{
    SOCKET
        fd;

    Address
        *address;

    char
        *from,
        *subject,
        *x_mailer,
        *smtp_server,
        *helo_domain,
        *msg_file;
} TheMail;


/* struct for $HOME/.mailsendrc */
typedef struct _Mailsendrc
{
    char
        *domain,
        *from,
        *smtp_server;
}Mailsendrc;

/* function prototypes */
char        *xStrdup(const char *string);
char        *html_to_text(const char *html,const char *charset);
char        *read_text_file(const char *path,size_t max_size);
char        *ms_strdup0(const char *s);
int         alt_text_check(void); /* new: HTML part for -alt-text found? */
/* [smime] S/MIME signing (smime.c) */
int         smime_prepare(const char *from);
int         smime_write_signed(const char *data,size_t len);
void        smime_cleanup(void);
int         smime_add_encrypt_cert(const char *path);
void        smime_fix_encodings(void);
char        *qp_encode(const char *in,size_t len,size_t *out_len);
int         qp_encode_file(const char *path,FILE *out);
int         addAddressToList(char *a,char *label);
TheMail     *initTheMail(void);
Address     *newAddress(void);
Sll         *getAddressList(void);
void        printAddressList(void);
void        print_server_caps(void);
void        print_one_lines(void);
char        *check_server_cap(char *what);
int         read_smtp_line(void);
int         read_smtp_multi_lines(void);
int         show_smtp_info(char *smtp_server,int port,char *domain);
int         send_the_mail(char *from,char *to,char *cc,char *bcc,char *sub,
                     char *smtp_server,int smtp_port,char *helo_domain,
                     char *attach_file,char *txt_msg_file,char *the_msg,
                     int is_mime,char *rrr,char *rt,int add_dateh,char* return_path_addr);
TheMail     *newTheMail(void);
/*
** let the compiler check the format strings (gcc/clang): user text
** (subject, addresses, headers) must never be passed as the format
*/
#if defined(__GNUC__) || defined(__clang__)
#define MS_PRINTF(f,a) __attribute__((format(printf,f,a)))
#else
#define MS_PRINTF(f,a)
#endif
void        errorMsg(char *format,...) MS_PRINTF(1,2);
void        showVerbose(char *format,...) MS_PRINTF(1,2);
void        print_info(char *format,...) MS_PRINTF(1,2);
void        write_log(char *format,...) MS_PRINTF(1,2);
void        open_log(const char *log_file);
void        close_log(void);
void        exit_ok(void);
void        exit_error(void);
void        log_info(const char *fmt, ...);
void        log_debug(const char *fmt, ...);
void        log_error(const char *fmt, ...);
void        log_fatal(const char *fmt, ...);
int         addAddressesFromFileToList(char *address_list_file);
int         validateMusts(char *from,char *to,char *smtp_server,
                          char *helo_domain);
char        *askFor(char *buf,int buflen,char *label,int loop);
int         isInConsole(int fd);
int         add_one_line_to_list(char *line);
int         add_msg_body_files_to_list(char *file_path);
int         add_embed_image_to_attachment_list(const char *image_file);
int         add_customer_header_to_list(char *line);
int         add_attachment_to_list(char *file_path_mime);
int         add_oneline_to_attachment_list(char *one_line_msg);
int         add_msg_body_to_attachment_list(const char *msg_body_file);
int         add_server_cap_to_list(char *capability);
Sll         *get_one_line_list(void);
Sll         *get_custom_header_list(void);
Sll         *get_attachment_list(void);
Sll         *get_oneline_attachment_list(void);
Sll         *get_msg_body_attachment_list(void);
Sll         *get_embed_image_attachment_list(void);
Sll         *get_server_caps_list(void);
Sll         *get_msg_body_files_list(void);
void        print_attachment_list(void);
void        print_oneline_attachment_list(void);
char        *fix_to(char *to);
int         isInteractive(void);
int         get_filepath_mimetype(char *str,char *filename,int fn_size,
                                  char *mype_type,int mt_size);
int         rfc822_date(time_t when,char *datebuf,int bufsiz);

void        openssl_init_init_SSLLibrary(void);
int         do_tls(int sfd);
int         initialize_openssl(char *cipher);
/* ..new functions */
int         tls_handshake(SOCKET sfd,const char *host);
void        clear_server_caps(void);
int         header_needs_encoding(const char *s);
int         is_valid_utf8(const char *s);
char        *rfc2047_encode(const char *in,int fold);
char        *rfc2231_encode(const char *in);
char        *quote_string(const char *in);
char        *encode_display_name(const char *name);
void        set_exit_code(int code);
void        set_exit_code_reason(int code,const char *reason);
void        log_stderr(const char *format,...) MS_PRINTF(1,2);
void        log_finish(int code);
void        mailsend_msock_msg(int level,const char *msg);
int         make_message_id(char *buf,size_t bufsize,const char *from,
                            const char *helo_domain);
#ifdef WINNT
int         console_input_to_utf8(char *buf,size_t bufsize);
#endif /* WINNT */
char        *encode_cram_md5(char *challenge,char *user,char *pass);
int         guess_file_type(char *path,unsigned int *flag);
void        generate_encrypted_password(const char *plaintext);
void        print_copyright(void);
int         get_encoding_type(const char *type);
int         get_content_disposition(const char *disposition);
Attachment  *allocate_attachment(void);
int         write_to_socket(char *str);
int         print_content_type_header(const char *boundary);
int         send_attachment(Attachment *a, const char *boundary);
int         process_attachments(const char *boundary);
int         process_oneline_messages(const char *boundary);
int         process_embeded_images(const char *boundary);
int         encode2base64andwrite2socket(const char *str);
int         include_msg_body(void);
int         include_image(void);
void        show_examples(void);
char        *get_mime_type(char *path);
void        show_mime_types(void);
#ifdef HAVE_OPENSSL
void        print_cert_info(SSL *ssl);
#endif /* HAVE_OPENSSL */

#endif /* ! MAIL_SEND_H */
