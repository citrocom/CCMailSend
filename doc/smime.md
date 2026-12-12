# S/MIME signing (-smime-sign)

mailsend can sign the mail it builds with S/MIME. The receiver's mail
program (Outlook, Thunderbird, Apple Mail ...) shows that the mail really
comes from the owner of the certificate and was not changed on the way.

Everything mailsend puts into the mail is signed: the text (`-M`,
`-msg-body`, stdin), HTML parts, inline images (`-embed-image`,
`-attach ...,i` with `-content-id`), the plain text version of `-alt-text`
and normal attachments. The headers (From, To, Subject, Date ...) are not
part of an S/MIME signature, as usual.

Signing uses OpenSSL (CMS, SHA-256). The signature contains the signing
time, the signer certificate and the intermediate certificates.

## Options

| Option | Meaning |
|--------|---------|
| `-smime-sign` | sign the mail |
| `-smime-cert file` | signer certificate with private key: PFX/P12 (`.pfx`, `.p12`) or PEM. A PEM file may contain the certificate, the key and intermediate certificates. A certificate alone (PEM or DER) needs `-smime-key` |
| `-smime-key file` | private key (PEM), if it is not in `-smime-cert` |
| `-smime-chain file` | intermediate certificates to include (PEM, or one certificate in DER format, `.cer`). Not needed if they are in the PFX file |
| `-smime-pass-file file` | password of the key: the first line of the file |
| `-smime-pass password` | password of the key on the command line |
| `-smime-opaque` | opaque-signed instead of clear-signed (see below) |
| `-smime-no-from-check` | only warn if the From address is not in the certificate |

The other `-smime-...` options are an error without `-smime-sign`.

### Password

The password of the PFX file or of an encrypted PEM key is taken from, in
this order:

1. `-smime-pass-file file` (first line; CR/LF and a UTF-8 BOM are removed)
2. `-smime-pass password`
3. the environment variable `MAILSEND_SMIME_PASS`

`-smime-pass-file` and `-smime-pass` together are an error. Without a
password, the key must not be encrypted (a PFX file without password is
accepted).

`-smime-pass` is visible in the process list (Task Manager, `ps`) of the
computer. Prefer the password file (protect it with file permissions) or
the environment variable. In the log file (`-log`) the value of
`-smime-pass` is masked like `-pass`.

### Clear-signed or opaque

* **clear-signed** (default): `multipart/signed` with the mail as it is and
  the signature as attachment `smime.p7s`. Every mail program can show the
  mail, also without S/MIME support. This is what Outlook and Thunderbird
  send.
* **opaque** (`-smime-opaque`): `application/pkcs7-mime;
  smime-type=signed-data`, the mail is inside the signature (`smime.p7m`).
  It can not be changed without breaking the signature, but a mail program
  without S/MIME support shows only an attachment `smime.p7m`. Use it only
  if a gateway on the way changes clear-signed mails.

## Checks before connecting

Certificate and key are loaded and checked before mailsend connects to the
server, so an error never leaves a half sent mail:

| Exit code | Meaning |
|-----------|---------|
| 9 | certificate or key file missing or not readable, unknown format, no private key, PFX with an encryption that is not supported |
| 10 | wrong password, password missing for an encrypted key, password file not readable |
| 11 | the private key does not match the certificate |
| 12 | the certificate has expired or is not yet valid |
| 13 | the From address (`-f`) is not in the certificate |
| 14 | signing failed |

The codes 0 to 8 are unchanged (see [error-handling.md](error-handling.md)).

**From address:** Outlook and Thunderbird show a signature as valid only if
the From address is one of the e-mail addresses in the certificate (subject
`emailAddress` or subjectAltName `rfc822Name`, case does not matter).
Otherwise they show a warning. Therefore mailsend aborts with exit code 13;
with `-smime-no-from-check` it only writes a warning and sends the mail.

**Warnings** (the mail is sent): the certificate has a key usage without
digitalSignature/nonRepudiation, or an extended key usage without
emailProtection. Receivers may reject such a signature.

**PFX encryption:** PFX files with AES (Windows 10 1709 and later:
"AES256-SHA256") and with 3DES ("TripleDES-SHA1", older Windows versions)
are supported. Very old files with RC2-40 are not supported (exit code 9),
export the certificate again with AES256-SHA256.

## 7bit encoding

A signature must survive the transport unchanged. Mail servers may convert
8bit text or wrap long lines, so while signing every part uses a 7bit
encoding:

* text parts mailsend creates (`-M`, `-msg-body`, stdin, the `-alt-text`
  text) and inline text attachments (e.g. `-attach mail.html,text/html,i`)
  are quoted-printable,
* everything else (images, PDF ...) is base64,
* `-enc-type none`, `7bit`, `8bit` or `binary` are replaced (for
  attachments the log says so), an explicit `-enc-type base64` or
  `quoted-printable` is kept,
* text from stdin and `-msg-body` becomes a MIME part (`text/plain` or the
  `-mime-type`, quoted-printable).

All line ends are CRLF. Without `-smime-sign` nothing changes.

## Structure of a signed HTML mail

Outlook does not show inline images of a signed mail when the HTML and
the images are parts of a flat `multipart/mixed` (as mailsend builds it
for `-attach mail.html,text/html,i` plus `-content-id` images). When
signing, the HTML and the inline parts with Content-ID therefore go into
`multipart/related` (the HTML part without file name), other attachments
stay in `multipart/mixed`:

```
multipart/signed
  +- multipart/mixed                only if there are other attachments
  |    +- multipart/related
  |    |    +- text/html
  |    |    +- image/png  Content-ID: <logo>
  |    +- application/pdf
  +- application/pkcs7-signature    smime.p7s
```

With `-alt-text` the structure of [alt-text.md](alt-text.md) is used.
`-content-id` applies to all following `-attach`, so give it right before
the image and attach the image last.

## Examples

Windows, HTML mail with an inline logo and a PDF, via a local SMTP proxy:

```
set MAILSEND_SMIME_PASS=secret
mailsend.exe -smtp 127.0.0.1 -port 1587 -auth-login -user u -pass p ^
  -f info@example.com -t customer@example.org -sub "Rechnung 2026-123" ^
  -attach mail.html,text/html,i ^
  -attach logo.png,image/png,i -content-id logo ^
  -attach rechnung.pdf,application/pdf,a ^
  -smime-sign -smime-cert C:\certs\info.pfx
```

Linux, text with password file, certificate and key in PEM files:

```
mailsend -smtp mail.example.com -port 587 -starttls -auth -user u -pass p \
  -f info@example.com -t customer@example.org -sub "Status" -msg-body status.txt \
  -smime-sign -smime-cert info-cert.pem -smime-key info-key.pem \
  -smime-chain intermediate.pem -smime-pass-file ~/.smime-pass
```

Check certificate, key and password without sending: `-v -log file` shows
the signer, issuer, validity and the addresses of the certificate; with a
wrong setup mailsend stops before connecting (exit codes 9 to 13).

## How to test

### Test certificate

A real S/MIME certificate comes from a CA (e.g. Certum, Sectigo, Actalis).
For tests a self-made CA is enough (OpenSSL 3, also in Git for Windows):

```
# signer.ext
basicConstraints = CA:FALSE
keyUsage = critical, digitalSignature, keyEncipherment
extendedKeyUsage = emailProtection
subjectAltName = email:you@example.com
```

```
openssl req -x509 -newkey rsa:2048 -noenc -keyout test-ca.key -out test-ca.pem \
    -days 730 -subj "/CN=mailsend Test CA" \
    -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign"
openssl req -newkey rsa:2048 -noenc -keyout signer.key -out signer.csr \
    -subj "/CN=Test Signer/emailAddress=you@example.com"
openssl x509 -req -in signer.csr -CA test-ca.pem -CAkey test-ca.key -CAcreateserial \
    -days 365 -extfile signer.ext -out signer.pem
openssl pkcs12 -export -in signer.pem -inkey signer.key -certfile test-ca.pem \
    -out signer.pfx -passout pass:Test1234
openssl x509 -in test-ca.pem -outform DER -out test-ca.cer   # for Windows
```

Use your real From address instead of you@example.com.

### Verify with OpenSSL

Send to a test server that saves the mail (or save it from the mail
program as `.eml`), then:

```
openssl cms -verify -in mail.eml -CAfile test-ca.pem -purpose smimesign -out content.eml
# "CMS Verification successful"; content.eml is the signed MIME part
```

The test suite of this patch (stub SMTP server, test certificates,
`openssl cms -verify` and `gpgsm --verify`) covered: text only, HTML with
inline logo, HTML with PDF, umlauts in subject, name and body, `-alt-text`,
stdin, EC keys, PFX with AES and 3DES, PEM with encrypted key, separate
key and chain files, clear-signed and opaque, and all error cases above.

### Outlook and Thunderbird

The receiver must trust the CA. For the test CA:

* **Outlook / Windows:** import `test-ca.cer` into "Trusted Root
  Certification Authorities" of the receiving user (double click, "Install
  Certificate", "Current User", choose the store), or in PowerShell
  `Import-Certificate -FilePath test-ca.cer -CertStoreLocation Cert:\CurrentUser\Root`.
* **Thunderbird:** Settings, Privacy & Security, Certificates, Manage
  Certificates, Authorities, Import `test-ca.pem`, check "This certificate
  can identify email users".

Then send a signed mail and open it:

* Outlook shows a red ribbon (signature icon); click it for the details,
  "Signed by ... The digital signature is valid and trusted".
* Thunderbird shows an "S/MIME" button with a check mark in the header;
  click it, "Message is signed".

Remove the test CA after the tests. With a certificate from a public CA no
import is needed.

## Notes

* **Anything that changes the mail on the way breaks the signature:**
  disclaimers or signatures added by transport rules (e.g. Exchange
  Online / Microsoft 365 transport rules, footers of mail gateways),
  "External sender" banners inserted into the body, mailing lists that add
  a footer, virus scanners that rewrite attachments or links. Check such
  rules for the sender before using S/MIME; exclude signed mails from them
  or apply the disclaimer to unsigned mails only. Headers added by servers
  (Received, X-..., banners in the subject) do not matter.
* An SMTP proxy that passes the mail on unchanged (e.g. a local OAuth2
  proxy for Microsoft 365) does not affect the signature.
* The signature does not encrypt the mail. Encryption (`application/pkcs7-mime;
  smime-type=enveloped-data`) needs the receiver's certificate and is not
  implemented.
* The whole mail is kept in memory while signing (attachments base64
  encoded, about 1.4 times their size).
* mailsend must be built with OpenSSL including CMS (the default).
  `scripts/mk_mingw.sh` with `OPENSSL_SMALL=1` keeps CMS and 3DES for this.
  Without CMS, `-smime-sign` ends with an error.

## Possible later extension

Certificates in the Windows certificate store, selected by thumbprint
(`-smime-thumbprint`). The signature would be created by Windows
(CryptoAPI/CNG) instead of OpenSSL, so that non-exportable keys (smart
cards, USB tokens, cloud signing services) can be used without a PFX file
and password. Not implemented yet.

---
Contributed by Markus Debus, CITRO Computer, created with the help of the AI
assistant Claude (Anthropic).
