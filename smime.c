/*
**  S/MIME signing for mailsend (-smime-sign)
**
**  The MIME entity that mailsend builds (text, HTML, inline images,
**  attachments) is collected in memory (msock capture mode), signed with
**  OpenSSL CMS (SHA-256, signingTime, signer certificate and optional
**  intermediate certificates) and sent as
**
**    multipart/signed; protocol="application/pkcs7-signature"  (default)
**    application/pkcs7-mime; smime-type=signed-data            (-smime-opaque)
**
**  The headers From, To, Subject, Date etc. stay outside of the signature.
**  While signing, all parts use 7bit safe encodings (text quoted-printable,
**  everything else base64) so that the signature survives the transport.
**
**  See doc/smime.md.
**
**  Development History:
**      who                  when           why
**      m.debus@citro-computer.de  Dec-12-2026
**                           first version by Markus Debus, CITRO Computer,
**                           created with the help of the AI assistant
**                           Claude (Anthropic)
*/

#include "mailsend.h"

#if defined(HAVE_OPENSSL) && !defined(OPENSSL_NO_CMS)
#define MS_HAVE_SMIME 1
#include <openssl/cms.h>
#include <openssl/pkcs12.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <openssl/bio.h>
#endif

#define SMIME_PASS_ENV   "MAILSEND_SMIME_PASS"
#define SMIME_MAX_FILE   (1024 * 1024)

/*
** ---------------------------------------------------------------------
** quoted-printable (RFC 2045, section 6.7)
** ---------------------------------------------------------------------
*/

typedef struct
{
    char   *b;
    size_t len;
    size_t size;
    int    failed;
} QpBuf;

static void qb_add(QpBuf *q,const char *s,size_t n)
{
    if (q->failed)
        return;
    if (q->len + n + 1 > q->size)
    {
        size_t
            nsz = q->size ? q->size * 2 : 4096;
        char
            *nb;
        while (q->len + n + 1 > nsz)
            nsz *= 2;
        nb = (char *) realloc(q->b,nsz);
        if (nb == NULL)
        {
            q->failed = 1;
            return;
        }
        q->b = nb;
        q->size = nsz;
    }
    memcpy(q->b + q->len,s,n);
    q->len += n;
    q->b[q->len] = '\0';
}

/*
** Encode len bytes. Line breaks (CRLF or LF) are written as CRLF (hard
** line breaks), lines are wrapped with soft line breaks at 76 characters.
** Encoded are: '=', bytes outside 33..126, space/tab at the end of a line,
** a lone CR and "From " at the start of a line (some MTAs change it).
** Returns a malloc'ed string (caller must free it), NULL if out of memory.
*/
char *qp_encode(const char *in,size_t len,size_t *out_len)
{
    static const char
        hex[] = "0123456789ABCDEF";
    QpBuf
        q;
    size_t
        i,
        col = 0;
    const unsigned char
        *p = (const unsigned char *) in;

    memset(&q,0,sizeof(q));
    qb_add(&q,"",0);
    if (in == NULL)
        len = 0;

    for (i = 0; i < len; i++)
    {
        unsigned char
            c = p[i];
        char
            tok[4];
        size_t
            tlen;
        int
            at_eol;

        /* hard line break */
        if (c == '\n' || (c == '\r' && i + 1 < len && p[i+1] == '\n'))
        {
            if (c == '\r')
                i++;
            qb_add(&q,"\r\n",2);
            col = 0;
            continue;
        }

        at_eol = (i + 1 == len) || p[i+1] == '\n' ||
                 (p[i+1] == '\r' && i + 2 < len && p[i+2] == '\n');

        if ((c >= 33 && c <= 126 && c != '=') ||
            ((c == ' ' || c == '\t') && !at_eol))
        {
            tok[0] = (char) c;
            tlen = 1;
            /* "From " at the start of a line */
            if (col == 0 && c == 'F' && i + 4 < len &&
                memcmp(p + i,"From ",5) == 0)
            {
                tok[0] = '=';
                tok[1] = hex[c >> 4];
                tok[2] = hex[c & 15];
                tlen = 3;
            }
        }
        else
        {
            tok[0] = '=';
            tok[1] = hex[c >> 4];
            tok[2] = hex[c & 15];
            tlen = 3;
        }

        /* soft line break: max. 76 characters including the '=' */
        if (col + tlen > 75)
        {
            /* the last character of the line fits without '=' */
            if (!(at_eol && col + tlen == 76))
            {
                qb_add(&q,"=\r\n",3);
                col = 0;
            }
        }
        qb_add(&q,tok,tlen);
        col += tlen;
    }
    if (q.failed)
    {
        free(q.b);
        errorMsg("Out of memory (quoted-printable)");
        return(NULL);
    }
    if (out_len)
        *out_len = q.len;
    return(q.b);
}

/* quoted-printable of a file into out, 0 on success */
int qp_encode_file(const char *path,FILE *out)
{
    FILE
        *fp;
    char
        *data = NULL,
        *qp;
    size_t
        len = 0,
        size = 0,
        n,
        qlen = 0;
    char
        rbuf[8192];

    fp = fopen(path,"rb");
    if (fp == NULL)
    {
        errorMsg("Could not open file %s for reading (%s)",path,ERR_STR);
        return(-1);
    }
    while ((n = fread(rbuf,1,sizeof(rbuf),fp)) > 0)
    {
        if (len + n > size)
        {
            char
                *nd;
            size = (len + n) * 2;
            nd = (char *) realloc(data,size);
            if (nd == NULL)
            {
                free(data);
                (void) fclose(fp);
                errorMsg("Out of memory reading %s",path);
                return(-1);
            }
            data = nd;
        }
        memcpy(data + len,rbuf,n);
        len += n;
    }
    (void) fclose(fp);
    qp = qp_encode(data ? data : "",len,&qlen);
    free(data);
    if (qp == NULL)
        return(-1);
    if (qlen > 0 && fwrite(qp,1,qlen,out) != qlen)
    {
        free(qp);
        errorMsg("Could not write temp file (%s)",ERR_STR);
        return(-1);
    }
    free(qp);
    return(0);
}

/*
** When signing, every part must be 7bit safe. Attachments and embedded
** images get base64 (default) or, for inline text parts (text/plain,
** text/html as mail body) quoted-printable. An explicit -enc-type base64
** or quoted-printable is kept, "none", "7bit", "8bit", "binary" are
** replaced.
*/
static void fix_list(Sll *list)
{
    Sll
        *l;
    for (l = list; l; l = l->next)
    {
        Attachment
            *a = (Attachment *) l->data;
        const char
            *enc;
        int
            is_text,
            is_inline;
        if (a == NULL)
            continue;
        enc = a->content_transfer_encoding ? a->content_transfer_encoding : "";
        is_text = a->mime_type &&
                  mutilsStrncasecmp(a->mime_type,"text/",5) == 0;
        is_inline = a->content_disposition &&
                    mutilsStrncasecmp(a->content_disposition,"inline",6) == 0;

        if (mutilsStrncasecmp((char *) enc,"quoted-printable",16) == 0)
            continue;
        if (mutilsStrncasecmp((char *) enc,"base64",6) == 0)
        {
            /* the default base64 of inline text becomes quoted-printable */
            if (is_text && is_inline && *g_content_transfer_encoding == '\0')
            {
                free(a->content_transfer_encoding);
                a->content_transfer_encoding = xStrdup("quoted-printable");
            }
            continue;
        }
        showVerbose("S/MIME: encoding \"%s\" of %s replaced by %s\n",enc,
                    a->file_path ? a->file_path : "(part)",
                    is_text ? "quoted-printable" : "base64");
        free(a->content_transfer_encoding);
        a->content_transfer_encoding =
            xStrdup(is_text ? "quoted-printable" : "base64");
    }
}

void smime_fix_encodings(void)
{
    fix_list(get_attachment_list());
    fix_list(get_embed_image_attachment_list());
}

#ifdef MS_HAVE_SMIME

/*
** ---------------------------------------------------------------------
** certificate, key, checks
** ---------------------------------------------------------------------
*/

static X509
    *s_cert = NULL;
static EVP_PKEY
    *s_key = NULL;
static STACK_OF(X509)
    *s_chain = NULL;

/* last OpenSSL error as text, for the messages */
static const char *ossl_err(void)
{
    static char
        ebuf[256];
    unsigned long
        e = ERR_peek_last_error();
    if (e == 0)
        return("no details");
    ERR_error_string_n(e,ebuf,sizeof(ebuf));
    return(ebuf);
}

static int fail(int code,const char *reason)
{
    set_exit_code_reason(code,reason);
    ERR_clear_error();
    return(-1);
}

/* read a whole file, NULL on error */
static unsigned char *read_file(const char *path,size_t *len)
{
    FILE
        *fp;
    unsigned char
        *b;
    long
        sz;

    fp = fopen(path,"rb");
    if (fp == NULL)
        return(NULL);
    if (fseek(fp,0,SEEK_END) != 0 || (sz = ftell(fp)) < 0 ||
        sz > SMIME_MAX_FILE || fseek(fp,0,SEEK_SET) != 0)
    {
        (void) fclose(fp);
        return(NULL);
    }
    b = (unsigned char *) malloc((size_t) sz + 1);
    if (b == NULL)
    {
        (void) fclose(fp);
        return(NULL);
    }
    if (sz > 0 && fread(b,1,(size_t) sz,fp) != (size_t) sz)
    {
        free(b);
        (void) fclose(fp);
        return(NULL);
    }
    (void) fclose(fp);
    b[sz] = '\0';
    *len = (size_t) sz;
    return(b);
}

#ifdef WINNT
/* environment variable as UTF-8 (the password may contain umlauts) */
static char *getenv_utf8(const char *name)
{
    wchar_t
        wname[64],
        *w;
    char
        *u;
    int
        n;
    if (MultiByteToWideChar(CP_UTF8,0,name,-1,wname,64) == 0)
        return(NULL);
    w = _wgetenv(wname);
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
#else
static char *getenv_utf8(const char *name)
{
    char
        *v = getenv(name);
    return(v ? mutilsStrdup(v) : NULL);
}
#endif /* WINNT */

/*
** The password of the key, in this order:
**   1. -smime-pass-file (first line of the file)
**   2. -smime-pass
**   3. environment variable MAILSEND_SMIME_PASS
** Returns a malloc'ed string or NULL (no password). *err is set if the
** password file can not be read.
*/
static char *get_password(int *err)
{
    *err = 0;
    if (*g_smime_pass_file != '\0')
    {
        size_t
            len = 0;
        char
            *p = (char *) read_file(g_smime_pass_file,&len),
            *e;
        if (p == NULL)
        {
            errorMsg("S/MIME: could not read the password file %s",
                     g_smime_pass_file);
            *err = 1;
            return(NULL);
        }
        /* first line, without CR/LF; a UTF-8 BOM is skipped */
        e = strpbrk(p,"\r\n");
        if (e)
            *e = '\0';
        if ((unsigned char) p[0] == 0xEF && (unsigned char) p[1] == 0xBB &&
            (unsigned char) p[2] == 0xBF)
            memmove(p,p + 3,strlen(p + 3) + 1);
        showVerbose("S/MIME: password from file %s\n",g_smime_pass_file);
        return(p);
    }
    if (*g_smime_pass != '\0')
    {
        showVerbose("S/MIME: password from -smime-pass\n");
        return(mutilsStrdup(g_smime_pass));
    }
    {
        char
            *p = getenv_utf8(SMIME_PASS_ENV);
        if (p)
            showVerbose("S/MIME: password from %s\n",SMIME_PASS_ENV);
        return(p);
    }
}

static void wipe_free(char *p)
{
    if (p)
    {
        OPENSSL_cleanse(p,strlen(p));
        free(p);
    }
}

static int pass_cb(char *buf,int size,int rwflag,void *u)
{
    const char
        *pass = (const char *) u;
    int
        n;
    (void) rwflag;
    if (pass == NULL)
        return(0);  /* no password: fails for an encrypted key */
    n = (int) strlen(pass);
    if (n > size)
        n = size;
    memcpy(buf,pass,(size_t) n);
    return(n);
}

static int is_pem(const unsigned char *b,size_t len)
{
    (void) len;
    return(strstr((const char *) b,"-----BEGIN ") != NULL);
}

/* all certificates of a PEM buffer to the stack, returns the number */
static int pem_certs(const unsigned char *b,size_t len,STACK_OF(X509) *sk)
{
    BIO
        *bio = BIO_new_mem_buf(b,(int) len);
    X509
        *x;
    int
        n = 0;
    if (bio == NULL)
        return(0);
    while ((x = PEM_read_bio_X509(bio,NULL,NULL,NULL)) != NULL)
    {
        if (!sk_X509_push(sk,x))
        {
            X509_free(x);
            break;
        }
        n++;
    }
    BIO_free(bio);
    ERR_clear_error(); /* the end of the data is reported as error */
    return(n);
}

/*
** private key from a PEM buffer. Returns 0 ok, -1 error (exit code set)
** *found is 0 if the buffer has no private key.
*/
static int pem_key(const unsigned char *b,size_t len,const char *pass,
                   const char *what,int *found)
{
    BIO
        *bio;
    const char
        *t = (const char *) b;
    int
        encrypted;

    *found = strstr(t,"PRIVATE KEY-----") != NULL;
    if (!*found)
        return(0);
    encrypted = strstr(t,"ENCRYPTED") != NULL;

    bio = BIO_new_mem_buf(b,(int) len);
    if (bio == NULL)
        return(fail(MS_EXIT_SMIME_CERT,"S/MIME: out of memory"));
    s_key = PEM_read_bio_PrivateKey(bio,NULL,pass_cb,(void *) pass);
    BIO_free(bio);
    if (s_key)
        return(0);
    if (encrypted)
    {
        if (pass == NULL)
        {
            errorMsg("S/MIME: the private key in %s is encrypted, but no "
                     "password was given (-smime-pass-file, -smime-pass or "
                     "%s)",what,SMIME_PASS_ENV);
            return(fail(MS_EXIT_SMIME_PASS,"S/MIME: password missing"));
        }
        errorMsg("S/MIME: could not decrypt the private key in %s: wrong "
                 "password? (%s)",what,ossl_err());
        return(fail(MS_EXIT_SMIME_PASS,"S/MIME: wrong password"));
    }
    errorMsg("S/MIME: could not read the private key in %s (%s)",
             what,ossl_err());
    return(fail(MS_EXIT_SMIME_CERT,"S/MIME: private key not readable"));
}

/* PKCS#12 (PFX/P12). 0 ok, -1 error (exit code set) */
static int load_p12(const unsigned char *b,size_t len,const char *pass,
                    STACK_OF(X509) *certs)
{
    BIO
        *bio = BIO_new_mem_buf(b,(int) len);
    PKCS12
        *p12;
    X509
        *cert = NULL;
    STACK_OF(X509)
        *ca = NULL;
    const char
        *use_pass = pass;

    if (bio == NULL)
        return(fail(MS_EXIT_SMIME_CERT,"S/MIME: out of memory"));
    p12 = d2i_PKCS12_bio(bio,NULL);
    BIO_free(bio);
    if (p12 == NULL)
    {
        errorMsg("S/MIME: %s is neither a PEM nor a PFX/P12 file (%s)",
                 g_smime_cert,ossl_err());
        return(fail(MS_EXIT_SMIME_CERT,"S/MIME: certificate file not readable"));
    }

    /* check the password first, to give a clear message */
    if (PKCS12_mac_present(p12))
    {
        if (pass && *pass)
        {
            if (!PKCS12_verify_mac(p12,pass,-1))
            {
                PKCS12_free(p12);
                errorMsg("S/MIME: wrong password for %s",g_smime_cert);
                return(fail(MS_EXIT_SMIME_PASS,"S/MIME: wrong password"));
            }
        }
        else if (PKCS12_verify_mac(p12,NULL,0))
            use_pass = NULL;
        else if (PKCS12_verify_mac(p12,"",0))
            use_pass = "";
        else
        {
            PKCS12_free(p12);
            errorMsg("S/MIME: %s is protected by a password, but no password "
                     "was given (-smime-pass-file, -smime-pass or %s)",
                     g_smime_cert,SMIME_PASS_ENV);
            return(fail(MS_EXIT_SMIME_PASS,"S/MIME: password missing"));
        }
    }

    if (!PKCS12_parse(p12,use_pass,&s_key,&cert,&ca))
    {
        unsigned long
            e = ERR_peek_last_error();
        PKCS12_free(p12);
        if (ERR_GET_REASON(e) == ERR_R_UNSUPPORTED ||
            ERR_GET_REASON(e) == EVP_R_UNSUPPORTED_ALGORITHM ||
            ERR_GET_REASON(e) == EVP_R_UNSUPPORTED_CIPHER)
        {
            errorMsg("S/MIME: %s uses an old encryption that is not "
                     "supported (e.g. RC2-40). Export it again with "
                     "\"AES256-SHA256\" (%s)",g_smime_cert,ossl_err());
        }
        else
        {
            errorMsg("S/MIME: could not read %s (%s)",g_smime_cert,ossl_err());
        }
        return(fail(MS_EXIT_SMIME_CERT,"S/MIME: certificate file not readable"));
    }
    PKCS12_free(p12);
    if (cert)
    {
        if (!sk_X509_insert(certs,cert,0))
            X509_free(cert);
    }
    if (ca)
    {
        X509
            *x;
        while ((x = sk_X509_shift(ca)) != NULL)
        {
            if (!sk_X509_push(certs,x))
                X509_free(x);
        }
        sk_X509_free(ca);
    }
    return(0);
}

/* the address part of "Name <addr>" or addr */
static void bare_address(const char *from,char *out,size_t outsz)
{
    const char
        *lt = strchr(from,'<'),
        *gt;
    size_t
        n;
    if (lt && (gt = strchr(lt,'>')) != NULL)
    {
        n = (size_t) (gt - lt - 1);
        if (n >= outsz)
            n = outsz - 1;
        memcpy(out,lt + 1,n);
        out[n] = '\0';
    }
    else
    {
        mutilsSafeStrcpy(out,(char *) from,(int) outsz - 1);
    }
}

static void show_cert(X509 *x)
{
    char
        sbuf[512],
        ibuf[512];
    BIO
        *bio;
    char
        nb[64],
        na[64];
    int
        n;
    X509_NAME_oneline(X509_get_subject_name(x),sbuf,sizeof(sbuf));
    X509_NAME_oneline(X509_get_issuer_name(x),ibuf,sizeof(ibuf));
    memset(nb,0,sizeof(nb));
    memset(na,0,sizeof(na));
    bio = BIO_new(BIO_s_mem());
    if (bio)
    {
        (void) ASN1_TIME_print(bio,X509_get0_notBefore(x));
        n = BIO_read(bio,nb,sizeof(nb)-1);
        if (n > 0) nb[n] = '\0';
        (void) BIO_reset(bio);
        (void) ASN1_TIME_print(bio,X509_get0_notAfter(x));
        n = BIO_read(bio,na,sizeof(na)-1);
        if (n > 0) na[n] = '\0';
        BIO_free(bio);
    }
    showVerbose("S/MIME: signer   %s\n",sbuf);
    showVerbose("S/MIME: issuer   %s\n",ibuf);
    showVerbose("S/MIME: valid    %s - %s\n",nb,na);
    write_log("S/MIME: signing certificate %s, valid until %s\n",sbuf,na);
}

/*
** Load certificate, key and chain, check them. Called before connecting.
** Returns 0 on success, -1 on error (exit code set).
*/
int smime_prepare(const char *from)
{
    unsigned char
        *cb = NULL;
    size_t
        clen = 0;
    char
        *pass = NULL;
    STACK_OF(X509)
        *certs = NULL;
    int
        perr = 0,
        found = 0,
        i,
        rc = -1;

    if (*g_smime_cert == '\0')
    {
        errorMsg("S/MIME: -smime-sign needs the certificate (-smime-cert file)");
        return(fail(MS_EXIT_USAGE,"S/MIME: no certificate given"));
    }
    if (*g_smime_pass_file != '\0' && *g_smime_pass != '\0')
    {
        errorMsg("S/MIME: use either -smime-pass-file or -smime-pass, not both");
        return(fail(MS_EXIT_USAGE,"S/MIME: -smime-pass-file and -smime-pass"));
    }

    pass = get_password(&perr);
    if (perr)
        return(fail(MS_EXIT_SMIME_PASS,"S/MIME: password file not readable"));

    certs = sk_X509_new_null();
    if (certs == NULL)
        goto cleanup;

    cb = read_file(g_smime_cert,&clen);
    if (cb == NULL)
    {
        errorMsg("S/MIME: could not read the certificate file %s",g_smime_cert);
        fail(MS_EXIT_SMIME_CERT,"S/MIME: certificate file not readable");
        goto cleanup;
    }

    if (is_pem(cb,clen))
    {
        if (pem_certs(cb,clen,certs) == 0)
        {
            errorMsg("S/MIME: no certificate found in %s",g_smime_cert);
            fail(MS_EXIT_SMIME_CERT,"S/MIME: no certificate in file");
            goto cleanup;
        }
        if (*g_smime_key == '\0' &&
            pem_key(cb,clen,pass,g_smime_cert,&found) != 0)
            goto cleanup;
    }
    else
    {
        /* PFX/P12, or a single certificate in DER format */
        const unsigned char
            *p = cb;
        X509
            *x = d2i_X509(NULL,&p,(long) clen);
        if (x != NULL && p == cb + clen)
        {
            if (!sk_X509_push(certs,x))
                X509_free(x);
        }
        else
        {
            if (x)
                X509_free(x);
            ERR_clear_error();
            if (load_p12(cb,clen,pass,certs) != 0)
                goto cleanup;
        }
    }

    /* separate key file */
    if (*g_smime_key != '\0')
    {
        unsigned char
            *kb;
        size_t
            klen = 0;
        if (s_key)
        {
            EVP_PKEY_free(s_key);
            s_key = NULL;
        }
        kb = read_file(g_smime_key,&klen);
        if (kb == NULL)
        {
            errorMsg("S/MIME: could not read the key file %s",g_smime_key);
            fail(MS_EXIT_SMIME_CERT,"S/MIME: key file not readable");
            goto cleanup;
        }
        if (pem_key(kb,klen,pass,g_smime_key,&found) != 0)
        {
            OPENSSL_cleanse(kb,klen);
            free(kb);
            goto cleanup;
        }
        OPENSSL_cleanse(kb,klen);
        free(kb);
        if (!found)
        {
            errorMsg("S/MIME: no private key found in %s (PEM expected)",
                     g_smime_key);
            fail(MS_EXIT_SMIME_CERT,"S/MIME: no private key in file");
            goto cleanup;
        }
    }
    if (s_key == NULL)
    {
        errorMsg("S/MIME: no private key found in %s; give it with "
                 "-smime-key file",g_smime_cert);
        fail(MS_EXIT_SMIME_CERT,"S/MIME: no private key");
        goto cleanup;
    }

    /* intermediate certificates */
    if (*g_smime_chain != '\0')
    {
        unsigned char
            *xb;
        size_t
            xlen = 0;
        xb = read_file(g_smime_chain,&xlen);
        if (xb != NULL && !is_pem(xb,xlen))
        {
            /* a single certificate in DER format (.cer) */
            const unsigned char
                *p = xb;
            X509
                *x = d2i_X509(NULL,&p,(long) xlen);
            if (x == NULL || !sk_X509_push(certs,x))
            {
                X509_free(x);
                free(xb);
                xb = NULL;
            }
            ERR_clear_error();
        }
        else if (xb != NULL && pem_certs(xb,xlen,certs) == 0)
        {
            free(xb);
            xb = NULL;
        }
        if (xb == NULL)
        {
            errorMsg("S/MIME: could not read certificates (PEM or DER) "
                     "from %s",g_smime_chain);
            fail(MS_EXIT_SMIME_CERT,"S/MIME: chain file not readable");
            goto cleanup;
        }
        free(xb);
    }

    /* the signer is the certificate that matches the key, the rest is chain */
    for (i = 0; i < sk_X509_num(certs); i++)
    {
        X509
            *x = sk_X509_value(certs,i);
        if (X509_check_private_key(x,s_key) == 1)
        {
            s_cert = x;
            (void) sk_X509_delete(certs,i);
            break;
        }
    }
    ERR_clear_error();
    if (s_cert == NULL)
    {
        errorMsg("S/MIME: the private key does not match the certificate in %s",
                 g_smime_cert);
        fail(MS_EXIT_SMIME_KEY,"S/MIME: key does not match certificate");
        goto cleanup;
    }
    /*
    ** chain without duplicates and without the signer certificate (the
    ** same certificate in the PFX and in -smime-chain): CMS rejects them
    */
    s_chain = sk_X509_new_null();
    if (s_chain == NULL)
        goto cleanup;
    while (sk_X509_num(certs) > 0)
    {
        X509
            *x = sk_X509_shift(certs);
        int
            j,
            dup = (X509_cmp(x,s_cert) == 0);
        for (j = 0; !dup && j < sk_X509_num(s_chain); j++)
        {
            if (X509_cmp(x,sk_X509_value(s_chain,j)) == 0)
                dup = 1;
        }
        if (dup || !sk_X509_push(s_chain,x))
            X509_free(x);
    }

    show_cert(s_cert);

    /* validity */
    if (X509_cmp_current_time(X509_get0_notBefore(s_cert)) > 0)
    {
        errorMsg("S/MIME: the certificate is not yet valid");
        fail(MS_EXIT_SMIME_DATE,"S/MIME: certificate not yet valid");
        goto cleanup;
    }
    if (X509_cmp_current_time(X509_get0_notAfter(s_cert)) < 0)
    {
        errorMsg("S/MIME: the certificate has expired");
        fail(MS_EXIT_SMIME_DATE,"S/MIME: certificate expired");
        goto cleanup;
    }

    /* purpose (only a warning, the receiver decides) */
    {
        uint32_t
            flags = X509_get_extension_flags(s_cert);
        if ((flags & EXFLAG_KUSAGE) &&
            !(X509_get_key_usage(s_cert) &
              (KU_DIGITAL_SIGNATURE | KU_NON_REPUDIATION)))
        {
            log_stderr("Warning: S/MIME: the certificate is not meant for "
                       "signatures (key usage)\n");
            write_log("Warning: S/MIME: certificate key usage has no digitalSignature\n");
        }
        if ((flags & EXFLAG_XKUSAGE) &&
            !(X509_get_extended_key_usage(s_cert) & XKU_SMIME))
        {
            log_stderr("Warning: S/MIME: the certificate is not meant for "
                       "e-mail (extended key usage without emailProtection)\n");
            write_log("Warning: S/MIME: certificate without emailProtection\n");
        }
    }

    /* the From address must be in the certificate */
    {
        STACK_OF(OPENSSL_STRING)
            *emails = X509_get1_email(s_cert);
        char
            addr[512],
            list[512];
        int
            match = 0;

        memset(addr,0,sizeof(addr));
        memset(list,0,sizeof(list));
        bare_address(from ? from : "",addr,sizeof(addr));
        for (i = 0; emails && i < sk_OPENSSL_STRING_num(emails); i++)
        {
            const char
                *e = sk_OPENSSL_STRING_value(emails,i);
            if (mutilsStrncasecmp((char *) e,addr,(int) strlen(addr) + 1) == 0)
                match = 1;
            if (strlen(list) + strlen(e) + 3 < sizeof(list))
            {
                if (*list)
                    (void) strcat(list,", ");
                (void) strcat(list,e);
            }
        }
        X509_email_free(emails);
        showVerbose("S/MIME: certificate addresses: %s\n",*list ? list : "(none)");
        if (!match)
        {
            if (g_smime_no_from_check)
            {
                log_stderr("Warning: S/MIME: From address %s is not in the "
                           "certificate (%s); mail programs will show a "
                           "warning\n",addr,*list ? list : "no address");
                write_log("Warning: S/MIME: From %s not in certificate (%s)\n",
                          addr,*list ? list : "no address");
            }
            else
            {
                errorMsg("S/MIME: the From address %s is not in the certificate "
                         "(%s). Mail programs would not show the signature as "
                         "valid. Use -smime-no-from-check to send anyway",
                         addr,*list ? list : "no address");
                fail(MS_EXIT_SMIME_FROM,"S/MIME: From address not in certificate");
                goto cleanup;
            }
        }
    }

    showVerbose("S/MIME: %d intermediate certificate(s), %s\n",
                sk_X509_num(s_chain),
                g_smime_opaque ? "opaque-signed" : "clear-signed");
    rc = 0;

cleanup:
    if (cb)
    {
        OPENSSL_cleanse(cb,clen);
        free(cb);
    }
    wipe_free(pass);
    if (certs)
        sk_X509_pop_free(certs,X509_free);
    if (rc != 0)
        smime_cleanup();
    return(rc);
}

void smime_cleanup(void)
{
    if (s_cert)
        X509_free(s_cert);
    if (s_key)
        EVP_PKEY_free(s_key);
    if (s_chain)
        sk_X509_pop_free(s_chain,X509_free);
    s_cert = NULL;
    s_key = NULL;
    s_chain = NULL;
}

/*
** ---------------------------------------------------------------------
** signing
** ---------------------------------------------------------------------
*/

/* base64 in lines of 76 characters with CRLF, malloc'ed */
static char *b64_lines(const unsigned char *d,size_t len)
{
    size_t
        lines = len / 57 + 1,
        sz = lines * 78 + 1,
        i,
        o = 0;
    char
        *out = (char *) malloc(sz);
    if (out == NULL)
        return(NULL);
    for (i = 0; i < len; i += 57)
    {
        int
            n = (int) ((len - i) > 57 ? 57 : (len - i));
        o += (size_t) EVP_EncodeBlock((unsigned char *) out + o,d + i,n);
        out[o++] = '\r';
        out[o++] = '\n';
    }
    out[o] = '\0';
    return(out);
}

static int put(const char *s)
{
    msock_puts((char *) s);
    showVerbose("%s",s);
    return(0);
}

/*
** data: the MIME entity collected by msock capture (CRLF line ends),
** starting with "MIME-Version: 1.0" and the Content-Type header.
** Signs it and sends the result. Returns 0 on success.
*/
int smime_write_signed(const char *data,size_t len)
{
    const char
        *ent = data;
    char
        *entity = NULL,
        *b64 = NULL,
        boundary[17],
        hbuf[512];
    size_t
        elen,
        slen,
        hdr_end,
        pos;
    BIO
        *in = NULL;
    CMS_ContentInfo
        *cms = NULL;
    unsigned char
        *der = NULL;
    int
        dlen,
        rc = -1;
    unsigned int
        flags;

    if (s_cert == NULL || s_key == NULL)
    {
        errorMsg("S/MIME: certificate not loaded");
        return(fail(MS_EXIT_SMIME_SIGN,"S/MIME: signing failed"));
    }
    if (data == NULL || len == 0 || memchr(data,'\0',len) != NULL)
    {
        errorMsg("S/MIME: nothing to sign or message contains NUL bytes");
        return(fail(MS_EXIT_SMIME_SIGN,"S/MIME: signing failed"));
    }

    /*
    ** remove "MIME-Version:" from the header of the entity, it belongs
    ** to the mail header (written below)
    */
    entity = (char *) malloc(len + 3);
    if (entity == NULL)
        return(fail(MS_EXIT_SMIME_SIGN,"S/MIME: out of memory"));
    elen = 0;
    pos = 0;
    hdr_end = len;
    {
        const char
            *e = strstr(ent,"\r\n\r\n");
        if (e)
            hdr_end = (size_t) (e - ent) + 2;
    }
    while (pos < len)
    {
        const char
            *nl = strstr(ent + pos,"\r\n");
        size_t
            ll = nl ? (size_t) (nl - (ent + pos)) + 2 : len - pos;
        if (!(pos < hdr_end &&
              mutilsStrncasecmp((char *) ent + pos,"MIME-Version:",13) == 0))
        {
            memcpy(entity + elen,ent + pos,ll);
            elen += ll;
        }
        pos += ll;
    }
    entity[elen] = '\0';
    if (elen < 2 || mutilsStrncasecmp(entity,"Content-",8) != 0)
    {
        errorMsg("S/MIME: unexpected message structure, nothing to sign");
        fail(MS_EXIT_SMIME_SIGN,"S/MIME: signing failed");
        goto cleanup;
    }

    /*
    ** The signed content ends with exactly one CRLF: after the closing
    ** boundary of an inner multipart ("--b--\r\n") or after the last line
    ** of a single part. Exchange Online / Outlook adds this CRLF after an
    ** inner closing boundary if it is missing, which broke the signature.
    ** The CRLF before the outer boundary belongs to the boundary (RFC 1847)
    ** and is written in addition.
    */
    while (elen >= 2 && entity[elen-2] == '\r' && entity[elen-1] == '\n')
        elen -= 2;
    entity[elen++] = '\r';
    entity[elen++] = '\n';
    entity[elen] = '\0';
    slen = elen;

    in = BIO_new_mem_buf(entity,(int) slen);
    flags = CMS_BINARY | CMS_PARTIAL | (g_smime_opaque ? 0 : CMS_DETACHED);
    cms = in ? CMS_sign(NULL,NULL,s_chain,NULL,flags) : NULL;
    if (cms == NULL ||
        CMS_add1_signer(cms,s_cert,s_key,EVP_sha256(),flags) == NULL ||
        !CMS_final(cms,in,NULL,flags))
    {
        errorMsg("S/MIME: signing failed (%s)",ossl_err());
        fail(MS_EXIT_SMIME_SIGN,"S/MIME: signing failed");
        goto cleanup;
    }
    dlen = i2d_CMS_ContentInfo(cms,&der);
    if (dlen <= 0 || (b64 = b64_lines(der,(size_t) dlen)) == NULL)
    {
        errorMsg("S/MIME: could not encode the signature (%s)",ossl_err());
        fail(MS_EXIT_SMIME_SIGN,"S/MIME: signing failed");
        goto cleanup;
    }

    memset(boundary,0,sizeof(boundary));
    mutilsGenerateMIMEBoundary(boundary,sizeof(boundary));

    put("MIME-Version: 1.0\r\n");
    if (g_smime_opaque)
    {
        put("Content-Type: application/pkcs7-mime; smime-type=signed-data;\r\n"
            "\tname=\"smime.p7m\"\r\n");
        put("Content-Transfer-Encoding: base64\r\n");
        put("Content-Disposition: attachment; filename=\"smime.p7m\"\r\n\r\n");
        msock_puts(b64);
        if (g_show_attachment_in_log)
            showVerbose("%s",b64);
    }
    else
    {
        (void) snprintf(hbuf,sizeof(hbuf),
            "Content-Type: multipart/signed; protocol=\"application/pkcs7-signature\";\r\n"
            "\tmicalg=sha-256; boundary=\"----=_smime_%s\"\r\n\r\n",boundary);
        put(hbuf);
        put("This is a cryptographically signed message in MIME format.\r\n\r\n");
        (void) snprintf(hbuf,sizeof(hbuf),"------=_smime_%s\r\n",boundary);
        put(hbuf);
        msock_puts(entity);  /* exactly the signed bytes */
        if (g_show_attachment_in_log)
            showVerbose("%s",entity);
        (void) snprintf(hbuf,sizeof(hbuf),"\r\n------=_smime_%s\r\n",boundary);
        put(hbuf);
        put("Content-Type: application/pkcs7-signature; name=\"smime.p7s\"\r\n");
        put("Content-Transfer-Encoding: base64\r\n");
        put("Content-Disposition: attachment; filename=\"smime.p7s\"\r\n");
        put("Content-Description: S/MIME Cryptographic Signature\r\n\r\n");
        msock_puts(b64);
        if (g_show_attachment_in_log)
            showVerbose("%s",b64);
        (void) snprintf(hbuf,sizeof(hbuf),"\r\n------=_smime_%s--\r\n",boundary);
        put(hbuf);
    }
    write_log("S/MIME: message signed (%s, SHA-256, %lu bytes signed)\n",
              g_smime_opaque ? "opaque" : "clear-signed",
              (unsigned long) slen);
    rc = 0;

cleanup:
    if (in)
        BIO_free(in);
    if (cms)
        CMS_ContentInfo_free(cms);
    if (der)
        OPENSSL_free(der);
    free(b64);
    free(entity);
    smime_cleanup();
    return(rc);
}

#else /* !MS_HAVE_SMIME */

int smime_prepare(const char *from)
{
    (void) from;
    errorMsg("S/MIME signing is not available: CCMailSend was compiled "
             "without OpenSSL or without CMS support");
    set_exit_code_reason(MS_EXIT_USAGE,"S/MIME not available");
    return(-1);
}

int smime_write_signed(const char *data,size_t len)
{
    (void) data;
    (void) len;
    set_exit_code(MS_EXIT_SMIME_SIGN);
    return(-1);
}

void smime_cleanup(void)
{
}

#endif /* MS_HAVE_SMIME */
