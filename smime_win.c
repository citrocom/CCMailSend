/*
**  S/MIME signing with a certificate from the Windows certificate store
**  (-smime-thumbprint), see smime_win.h and doc/smime.md.
**
**  The certificate is found by its SHA-1 thumbprint in the personal store
**  ("My") of the current user, then of the local machine. The signature is
**  made by Windows (CryptMsg API) with the private key in the store, so the
**  key never leaves Windows: non exportable keys, smart cards, tokens and
**  cloud keys with a CSP/KSP driver work as well.
**
**  Development History:
**      who                  when           why
**      m.debus@citro-computer.de  Dec-17-2026
**                           [smime-store] first version by Markus Debus,
**                           CITRO Computer, created with the help of the
**                           AI assistant Claude (Anthropic)
*/

#ifdef WINNT

#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "smime_win.h"

#define SMW_ENC   (X509_ASN_ENCODING | PKCS_7_ASN_ENCODING)
#define SMW_MAX_CHAIN 8

static HCERTSTORE
    s_store = NULL;
static PCCERT_CONTEXT
    s_ctx = NULL;
static PCCERT_CHAIN_CONTEXT
    s_chainctx = NULL;
static PCCERT_CONTEXT
    s_chain[SMW_MAX_CHAIN];
static int
    s_nchain = 0;
static HCRYPTPROV_OR_NCRYPT_KEY_HANDLE
    s_key = 0;
static DWORD
    s_keyspec = 0;
/* own CSP handle (PROV_RSA_AES for SHA-256), released in smw_close() */
static HCRYPTPROV
    s_aes_prov = 0;

/*
** A key imported into an old CSP (e.g. "Microsoft Enhanced Cryptographic
** Provider v1.0", PROV_RSA_FULL) can not make SHA-256 signatures
** (NTE_BAD_ALGID). The same key container can be opened with the
** "Microsoft Enhanced RSA and AES Cryptographic Provider" (PROV_RSA_AES),
** which can. CNG keys (KSP) do not need this.
*/
static void use_aes_provider(void)
{
    DWORD
        type = 0,
        len = sizeof(type),
        sz = 0;
    CRYPT_KEY_PROV_INFO
        *kpi;
    HCRYPTPROV
        prov = 0;

    if (s_keyspec == CERT_NCRYPT_KEY_SPEC)
        return;
    if (CryptGetProvParam((HCRYPTPROV) s_key,PP_PROVTYPE,(BYTE *) &type,&len,0) &&
        type == PROV_RSA_AES)
        return;
    if (!CertGetCertificateContextProperty(s_ctx,CERT_KEY_PROV_INFO_PROP_ID,
                                           NULL,&sz) || sz == 0)
        return;
    kpi = (CRYPT_KEY_PROV_INFO *) malloc(sz);
    if (kpi == NULL)
        return;
    if (CertGetCertificateContextProperty(s_ctx,CERT_KEY_PROV_INFO_PROP_ID,
                                          kpi,&sz) &&
        (kpi->dwProvType == PROV_RSA_FULL || kpi->dwProvType == PROV_RSA_SCHANNEL ||
         kpi->dwProvType == PROV_RSA_SIG) &&
        CryptAcquireContextW(&prov,kpi->pwszContainerName,NULL,PROV_RSA_AES,
                             (kpi->dwFlags & CRYPT_MACHINE_KEYSET) |
                             (kpi->dwFlags & CRYPT_SILENT)))
    {
        s_aes_prov = prov;
        s_key = (HCRYPTPROV_OR_NCRYPT_KEY_HANDLE) prov;
        s_keyspec = kpi->dwKeySpec;
    }
    free(kpi);
}

/* error text: what + Windows error message */
static void set_err(char *err,size_t errsz,const char *what,DWORD e)
{
    char
        msg[256];
    size_t
        n;
    msg[0] = '\0';
    if (e != 0)
    {
        (void) FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM |
                              FORMAT_MESSAGE_IGNORE_INSERTS,NULL,e,0,
                              msg,sizeof(msg),NULL);
        n = strlen(msg);
        while (n > 0 && (msg[n-1] == '\r' || msg[n-1] == '\n' || msg[n-1] == '.'))
            msg[--n] = '\0';
    }
    if (e != 0)
        (void) snprintf(err,errsz,"%s (0x%08lx%s%s)",what,(unsigned long) e,
                        *msg ? ": " : "",msg);
    else
        (void) snprintf(err,errsz,"%s",what);
}

/*
** thumbprint as copied from the certificate dialog: hex digits, maybe with
** spaces, colons or an invisible direction mark (U+200E) in front
*/
static int parse_thumb(const char *s,BYTE out[20])
{
    int
        n = 0,
        hi = -1;
    for (; *s; s++)
    {
        int
            c = (unsigned char) *s,
            v;
        if (c >= '0' && c <= '9')
            v = c - '0';
        else if (c >= 'a' && c <= 'f')
            v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v = c - 'A' + 10;
        else
            continue;
        if (n >= 20)
            return(-1);
        if (hi < 0)
            hi = v;
        else
        {
            out[n++] = (BYTE) ((hi << 4) | v);
            hi = -1;
        }
    }
    return((n == 20 && hi < 0) ? 0 : -1);
}

static PCCERT_CONTEXT find_in(DWORD location,BYTE hash[20],HCERTSTORE *store)
{
    CRYPT_HASH_BLOB
        blob;
    PCCERT_CONTEXT
        ctx;
    HCERTSTORE
        st;

    st = CertOpenStore(CERT_STORE_PROV_SYSTEM_W,0,0,
                       location | CERT_STORE_OPEN_EXISTING_FLAG |
                       CERT_STORE_READONLY_FLAG,L"MY");
    if (st == NULL)
        return(NULL);
    blob.cbData = 20;
    blob.pbData = hash;
    ctx = CertFindCertificateInStore(st,SMW_ENC,0,CERT_FIND_SHA1_HASH,&blob,NULL);
    if (ctx == NULL)
    {
        (void) CertCloseStore(st,0);
        return(NULL);
    }
    *store = st;
    return(ctx);
}

int smw_open(const char *thumbprint,const unsigned char **der,size_t *der_len,
             const char **store_name,char *err,size_t errsz)
{
    BYTE
        hash[20];
    BOOL
        must_free = FALSE;
    CERT_CHAIN_PARA
        para;

    smw_close();
    if (parse_thumb(thumbprint,hash) != 0)
    {
        set_err(err,errsz,"the thumbprint must be 40 hex digits (SHA-1)",0);
        return(SMW_BAD_THUMB);
    }
    s_ctx = find_in(CERT_SYSTEM_STORE_CURRENT_USER,hash,&s_store);
    *store_name = "current user, personal";
    if (s_ctx == NULL)
    {
        s_ctx = find_in(CERT_SYSTEM_STORE_LOCAL_MACHINE,hash,&s_store);
        *store_name = "local machine, personal";
    }
    if (s_ctx == NULL)
    {
        set_err(err,errsz,"no certificate with this thumbprint in the "
                "personal certificate store (current user or local machine)",0);
        return(SMW_NOT_FOUND);
    }

    /*
    ** CACHE: the handle stays with the certificate context and is freed
    ** with it. Without SILENT, Windows may ask for a PIN.
    */
    if (!CryptAcquireCertificatePrivateKey(s_ctx,
            CRYPT_ACQUIRE_CACHE_FLAG | CRYPT_ACQUIRE_COMPARE_KEY_FLAG |
            CRYPT_ACQUIRE_ALLOW_NCRYPT_KEY_FLAG,
            NULL,&s_key,&s_keyspec,&must_free))
    {
        set_err(err,errsz,"the private key of the certificate can not be used",
                GetLastError());
        return(SMW_NO_KEY);
    }

    use_aes_provider();

    /* intermediate certificates, as far as Windows can build the chain */
    memset(&para,0,sizeof(para));
    para.cbSize = sizeof(para);
    s_nchain = 0;
    if (CertGetCertificateChain(NULL,s_ctx,NULL,s_ctx->hCertStore,&para,0,NULL,
                                &s_chainctx) &&
        s_chainctx->cChain > 0)
    {
        PCERT_SIMPLE_CHAIN
            sc = s_chainctx->rgpChain[0];
        DWORD
            i;
        for (i = 1; i < sc->cElement && s_nchain < SMW_MAX_CHAIN; i++)
        {
            PCERT_CHAIN_ELEMENT
                el = sc->rgpElement[i];
            if (el->TrustStatus.dwInfoStatus & CERT_TRUST_IS_SELF_SIGNED)
                break;      /* the root is not sent */
            s_chain[s_nchain++] = el->pCertContext;
        }
    }

    *der = s_ctx->pbCertEncoded;
    *der_len = s_ctx->cbCertEncoded;
    return(SMW_OK);
}

int smw_chain_count(void)
{
    return(s_nchain);
}

int smw_chain_cert(int i,const unsigned char **der,size_t *der_len)
{
    if (i < 0 || i >= s_nchain)
        return(-1);
    *der = s_chain[i]->pbCertEncoded;
    *der_len = s_chain[i]->cbCertEncoded;
    return(0);
}

int smw_sign(const unsigned char *data,size_t len,int detached,
             const unsigned char **extra,const size_t *extra_len,int nextra,
             unsigned char **sig,size_t *sig_len,char *err,size_t errsz)
{
    CMSG_SIGNER_ENCODE_INFO
        signer;
    CMSG_SIGNED_ENCODE_INFO
        info;
    CERT_BLOB
        certs[1 + SMW_MAX_CHAIN + 8];
    CRYPT_ATTRIBUTE
        attrs[2];
    CRYPT_ATTR_BLOB
        t_blob,
        c_blob;
    CRYPT_SMIME_CAPABILITY
        cap[4];
    CRYPT_SMIME_CAPABILITIES
        caps;
    FILETIME
        now;
    BYTE
        *t_enc = NULL,
        *c_enc = NULL,
        *out = NULL;
    DWORD
        t_len = 0,
        c_len = 0,
        out_len = 0;
    HCRYPTMSG
        msg = NULL;
    int
        ncerts = 0,
        i,
        rc = SMW_SIGN_FAILED;

    *sig = NULL;
    *sig_len = 0;
    if (s_ctx == NULL || s_key == 0)
    {
        set_err(err,errsz,"certificate not opened",0);
        return(SMW_SIGN_FAILED);
    }

    /* signed attributes: signingTime and SMIMECapabilities */
    GetSystemTimeAsFileTime(&now);
    if (!CryptEncodeObjectEx(X509_ASN_ENCODING,PKCS_UTC_TIME,&now,
                             CRYPT_ENCODE_ALLOC_FLAG,NULL,&t_enc,&t_len))
    {
        set_err(err,errsz,"could not encode the signing time",GetLastError());
        goto cleanup;
    }
    memset(cap,0,sizeof(cap));
    cap[0].pszObjId = szOID_NIST_AES256_CBC;
    cap[1].pszObjId = szOID_NIST_AES192_CBC;
    cap[2].pszObjId = szOID_NIST_AES128_CBC;
    cap[3].pszObjId = szOID_RSA_DES_EDE3_CBC;
    caps.cCapability = 4;
    caps.rgCapability = cap;
    if (!CryptEncodeObjectEx(X509_ASN_ENCODING,PKCS_SMIME_CAPABILITIES,&caps,
                             CRYPT_ENCODE_ALLOC_FLAG,NULL,&c_enc,&c_len))
    {
        set_err(err,errsz,"could not encode the S/MIME capabilities",
                GetLastError());
        goto cleanup;
    }
    t_blob.cbData = t_len;
    t_blob.pbData = t_enc;
    c_blob.cbData = c_len;
    c_blob.pbData = c_enc;
    attrs[0].pszObjId = szOID_RSA_signingTime;
    attrs[0].cValue = 1;
    attrs[0].rgValue = &t_blob;
    attrs[1].pszObjId = szOID_RSA_SMIMECapabilities;
    attrs[1].cValue = 1;
    attrs[1].rgValue = &c_blob;

    memset(&signer,0,sizeof(signer));
    signer.cbSize = sizeof(signer);
    signer.pCertInfo = s_ctx->pCertInfo;
    if (s_keyspec == CERT_NCRYPT_KEY_SPEC)
        signer.hNCryptKey = (NCRYPT_KEY_HANDLE) s_key;
    else
        signer.hCryptProv = (HCRYPTPROV) s_key;
    signer.dwKeySpec = s_keyspec;
    signer.HashAlgorithm.pszObjId = szOID_NIST_sha256;
    signer.cAuthAttr = 2;
    signer.rgAuthAttr = attrs;

    /* certificates: signer, chain, extra (-smime-chain) */
    certs[ncerts].cbData = s_ctx->cbCertEncoded;
    certs[ncerts++].pbData = s_ctx->pbCertEncoded;
    for (i = 0; i < s_nchain; i++)
    {
        certs[ncerts].cbData = s_chain[i]->cbCertEncoded;
        certs[ncerts++].pbData = s_chain[i]->pbCertEncoded;
    }
    for (i = 0; i < nextra && ncerts < (int) (sizeof(certs)/sizeof(certs[0])); i++)
    {
        int
            j,
            dup = 0;
        for (j = 0; j < ncerts && !dup; j++)
        {
            if (certs[j].cbData == (DWORD) extra_len[i] &&
                memcmp(certs[j].pbData,extra[i],extra_len[i]) == 0)
                dup = 1;
        }
        if (!dup)
        {
            certs[ncerts].cbData = (DWORD) extra_len[i];
            certs[ncerts++].pbData = (BYTE *) extra[i];
        }
    }

    memset(&info,0,sizeof(info));
    info.cbSize = sizeof(info);
    info.cSigners = 1;
    info.rgSigners = &signer;
    info.cCertEncoded = (DWORD) ncerts;
    info.rgCertEncoded = certs;

    msg = CryptMsgOpenToEncode(SMW_ENC,detached ? CMSG_DETACHED_FLAG : 0,
                               CMSG_SIGNED,&info,NULL,NULL);
    if (msg == NULL)
    {
        set_err(err,errsz,"could not start the signature",GetLastError());
        goto cleanup;
    }
    if (!CryptMsgUpdate(msg,data,(DWORD) len,TRUE))
    {
        set_err(err,errsz,"signing failed",GetLastError());
        goto cleanup;
    }
    if (!CryptMsgGetParam(msg,CMSG_CONTENT_PARAM,0,NULL,&out_len) ||
        (out = (BYTE *) malloc(out_len)) == NULL ||
        !CryptMsgGetParam(msg,CMSG_CONTENT_PARAM,0,out,&out_len))
    {
        set_err(err,errsz,"could not get the signature",GetLastError());
        free(out);
        out = NULL;
        goto cleanup;
    }
    *sig = out;
    *sig_len = out_len;
    rc = SMW_OK;

cleanup:
    if (msg)
        (void) CryptMsgClose(msg);
    if (t_enc)
        LocalFree(t_enc);
    if (c_enc)
        LocalFree(c_enc);
    return(rc);
}

void smw_close(void)
{
    if (s_chainctx)
        CertFreeCertificateChain(s_chainctx);
    if (s_ctx)
        (void) CertFreeCertificateContext(s_ctx);
    if (s_store)
        (void) CertCloseStore(s_store,0);
    s_chainctx = NULL;
    s_ctx = NULL;
    s_store = NULL;
    if (s_aes_prov)
        (void) CryptReleaseContext(s_aes_prov,0);
    s_aes_prov = 0;
    s_nchain = 0;
    s_key = 0;
    s_keyspec = 0;
}

#endif /* WINNT */
