/*
**  S/MIME signing with a certificate from the Windows certificate store
**  (-smime-thumbprint). Kept apart from smime.c because the Windows crypto
**  headers and the OpenSSL headers define the same names.
**
**  [smime-store] Markus Debus, CITRO Computer, created with the help of
**  the AI assistant Claude (Anthropic)
*/
#ifndef SMIME_WIN_H
#define SMIME_WIN_H

#include <stddef.h>

#define SMW_OK          0
#define SMW_BAD_THUMB   1   /* thumbprint is not 40 hex digits */
#define SMW_NOT_FOUND   2   /* no certificate with this thumbprint */
#define SMW_NO_KEY      3   /* no usable private key for the certificate */
#define SMW_SIGN_FAILED 4   /* signing failed */

/*
** Find the certificate by its SHA-1 thumbprint in the personal store of
** the current user, then of the local machine, and open its private key
** (a smart card or token may ask for the PIN). On success *der and *der_len
** are the certificate (owned by smime_win.c) and *store_name says where it was
** found. Returns SMW_OK or an SMW_ error, err describes it.
*/
int  smw_open(const char *thumbprint,const unsigned char **der,size_t *der_len,
              const char **store_name,char *err,size_t errsz);

/*
** Intermediate certificates of the signer (chain built by Windows, without
** the root). Returns the number, each one with smw_chain_cert().
*/
int  smw_chain_count(void);
int  smw_chain_cert(int i,const unsigned char **der,size_t *der_len);

/*
** Sign data (SHA-256, signingTime, SMIMECapabilities, signer certificate,
** chain and extra certificates). detached: 1 for multipart/signed, 0 for
** opaque (the data is in the signature). *sig is malloc'ed (DER of the
** PKCS#7/CMS ContentInfo).
*/
int  smw_sign(const unsigned char *data,size_t len,int detached,
              const unsigned char **extra,const size_t *extra_len,int nextra,
              unsigned char **sig,size_t *sig_len,char *err,size_t errsz);

void smw_close(void);

#endif /* SMIME_WIN_H */
