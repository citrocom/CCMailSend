# S/MIME signing and encryption (-smime-sign, -smime-encrypt)

CCMailSend can sign the mail it builds with S/MIME. The receiver's mail
program (Outlook, Thunderbird, Apple Mail ...) shows that the mail really
comes from the owner of the certificate and was not changed on the way.

Everything CCMailSend puts into the mail is signed: the text (`-M`,
`-msg-body`, stdin), HTML parts, inline images (`-embed-image`,
`-attach ...,i` with `-content-id`), the plain text version of `-alt-text`
and normal attachments. The headers (From, To, Subject, Date ...) are not
part of an S/MIME signature, as usual.

Signing uses OpenSSL (CMS, SHA-256), or Windows for a certificate from the
Windows certificate store (`-smime-thumbprint`). The signature contains the
signing time, the signer certificate and the intermediate certificates.

The mail can also be encrypted for the recipients (`-smime-encrypt`, see
[Encryption](#encryption-smime-encrypt)), signed and encrypted or only
encrypted.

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
| `-smime-thumbprint hex` | Windows: certificate and key from the Windows certificate store instead of `-smime-cert` (see below) |
| `-smime-encrypt` | encrypt the mail (see [Encryption](#encryption-smime-encrypt)) |
| `-smime-encrypt-cert file` | certificate(s) of the recipients for `-smime-encrypt`; give the option once per file |
| `-smime-no-recip-check` | only warn if a recipient has no certificate or his certificate is not meant for encryption |

The signing options are an error without `-smime-sign`, the encryption
options without `-smime-encrypt`.

### Certificate from the Windows certificate store (-smime-thumbprint)

On Windows the certificate can stay in the certificate store instead of a
PFX file:

```
CCMailSend.exe ... -smime-sign -smime-thumbprint "8f 3a 41 ... 9c"
```

* The **thumbprint** (SHA-1) is shown in the certificate dialog
  (`certmgr.msc`, double click the certificate, "Details", "Thumbprint"), or
  in PowerShell: `Get-ChildItem Cert:\CurrentUser\My | Format-List Subject,Thumbprint`.
  Spaces, colons and the invisible character that the dialog copies in
  front are ignored.
* CCMailSend looks in the personal store ("My") of the **current user**,
  then of the **local machine**. A scheduled task must run as the user
  whose store has the certificate (or the certificate is in the machine
  store and the account may use its key).
* The **signature is made by Windows** with the key in the store. The key
  is never exported, so keys that can not be exported work, as well as
  smart cards, USB tokens and cloud keys with a Windows driver (CSP/KSP).
  A token may ask for its PIN; for unattended jobs its software must be
  logged in or cache the PIN.
* No password option is used (`-smime-pass...` and `-smime-cert` together
  with `-smime-thumbprint` are an error). Keys imported with an old
  provider (PROV_RSA_FULL) are opened with the "Microsoft Enhanced RSA and
  AES Cryptographic Provider" for SHA-256.
* The chain is built by Windows (intermediate certificates in the store);
  `-smime-chain` can add more.
* The checks below (validity, From address, key usage) are the same.
  Additional exit codes: 9 = no certificate with this thumbprint, 11 = the
  private key of the certificate can not be used, 1 = the thumbprint is
  not 40 hex digits.

`-smime-thumbprint` is only available in the Windows build.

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
| 15 | encryption: a recipient has no certificate, or encryption failed |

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

## Encryption (-smime-encrypt)

`-smime-encrypt` encrypts the mail for the recipients, so that only they
can read it. Every recipient needs a certificate (public key, no password):

```
CCMailSend.exe ... -t customer@example.org -cc office@example.org ^
  -smime-sign -smime-cert C:\certs\info.pfx -smime-pass-file C:\certs\pass.txt ^
  -smime-encrypt -smime-encrypt-cert customer.cer -smime-encrypt-cert office.pem
```

* **Certificates of the recipients:** `-smime-encrypt-cert file`, once per
  file. A PEM file may contain several certificates, a DER file (`.cer`)
  one. You get them from a signed mail of the recipient (Outlook: open the
  mail, signature icon, details, view certificate, "Copy to File";
  Thunderbird: the certificate manager, "People"), or the recipient sends
  them.
* **Every recipient (To, Cc, Bcc) must have a certificate** with his
  address. Otherwise CCMailSend stops before connecting with exit code 15,
  because he could not read the mail. `-smime-no-recip-check` sends anyway
  and only warns (e.g. for a distribution list address).
* **The sender** can read the mail in his sent items only if the mail is
  encrypted for him too: with `-smime-sign` the signer certificate is
  added automatically (if its key usage allows encryption); without
  signing, add your own certificate with `-smime-encrypt-cert`.
* **Signed and encrypted:** the mail is signed first (clear-signed or
  opaque, as set) and the signed mail is encrypted, as Outlook and
  Thunderbird do it. Only encrypted (without `-smime-sign`) is possible as
  well.
* **Algorithm:** AES-256-CBC, the key for every certificate with RSA (or
  ECDH for EC certificates). Outlook, Thunderbird and Apple Mail read this.
* **Format:** `application/pkcs7-mime; smime-type=enveloped-data`,
  attachment `smime.p7m`. The headers (From, To, Subject ...) are not
  encrypted, as usual with S/MIME.
* **Checks:** a recipient certificate that can not be read gives exit code
  9, an expired one exit code 12.
* **Signature certificates:** some providers issue separate certificates
  for signing and for encryption (e.g. qualified signature cards, the
  "Volksverschlüsselung"). A signed mail of the recipient often contains
  only his signature certificate. Its key usage has no "key encipherment"
  ("Schlüsselverschlüsselung"), and the recipient can usually not decrypt
  a mail encrypted for it. CCMailSend stops with exit code 15 and names
  the certificate; ask the recipient for his encryption certificate.
  `-smime-no-recip-check` sends anyway with a warning.
* An encrypted mail can not be changed on the way, so transport rules that
  add a disclaimer can not break it (but they can not add the disclaimer
  either), and virus scanners on the way can not check the content.

Decrypt a test mail with OpenSSL:

```
openssl cms -decrypt -in mail.eml -inkey recipient.key -recip recipient.pem -out content.eml
openssl cms -verify -in content.eml -CAfile test-ca.pem -purpose smimesign   # if signed
```

## Structure of a signed HTML mail

An HTML mail with inline images (`-attach mail.html,text/html,i` plus
`-content-id` images) is built as `multipart/related`, see
[related.md](related.md). Signed, it looks like this:

```
multipart/signed
  +- multipart/mixed                only if there are other attachments
  |    +- multipart/related
  |    |    +- text/html
  |    |    +- image/png  Content-ID: <logo>
  |    +- application/pdf
  +- application/pkcs7-signature    smime.p7s
```

This matters for S/MIME: Outlook does not show the inline images of a
signed mail with the old flat `multipart/mixed` structure. With
`-alt-text` the structure of [alt-text.md](alt-text.md) is used.

## Examples

Windows, HTML mail with an inline logo and a PDF, via a local SMTP proxy:

```
set MAILSEND_SMIME_PASS=secret
CCMailSend.exe -smtp 127.0.0.1 -port 1587 -auth-login -user u -pass p ^
  -f info@example.com -t customer@example.org -sub "Rechnung 2026-123" ^
  -attach mail.html,text/html,i ^
  -attach rechnung.pdf,application/pdf,a ^
  -content-id logo -attach logo.png,image/png,i ^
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
* The signature alone does not encrypt the mail, use `-smime-encrypt` for
  that.
* The whole mail is kept in memory while signing (attachments base64
  encoded, about 1.4 times their size).
* mailsend must be built with OpenSSL including CMS (the default).
  `scripts/mk_mingw.sh` with `OPENSSL_SMALL=1` keeps CMS and 3DES for this.
  Without CMS, `-smime-sign` ends with an error.

---
Contributed by Markus Debus, CITRO Computer, created with the help of the AI
assistant Claude (Anthropic).
