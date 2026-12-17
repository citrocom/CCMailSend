# ChangeLog of CCMailSend

CCMailSend is mailsend 1.20 by Muhammad Muquit plus the changes of CITRO
Computer. Before v1.30 it was released as "mailsend v1.20-citroN" from the
branch `citro` of the fork citrocom/mailsend. The changes of the original
mailsend versions are in [ChangeLog.md](ChangeLog.md).

# v1.31 (Dec-17-2026)

* New option `-smime-thumbprint`: sign with a certificate from the Windows
  certificate store (personal store of the current user, then of the local
  machine). Windows makes the signature with the key in the store, so keys
  that can not be exported, smart cards, tokens and cloud keys work without
  a PFX file and password.
* New option `-smime-encrypt` with `-smime-encrypt-cert file`: S/MIME
  encryption (enveloped-data, AES-256-CBC) for the recipient certificates,
  also together with `-smime-sign` (signed, then encrypted). Every
  recipient must have a certificate (`-smime-no-recip-check` only warns);
  with signing the sender is added so that he can read his sent items.
  A recipient certificate that is not meant for encryption (key usage
  without key encipherment, e.g. a separate signature certificate) stops
  with exit code 15 as well.
* New exit code 15: a recipient has no certificate, or encryption failed.
  The other exit codes are unchanged.
* See [smime.md](smime.md).

# v1.30 (Dec-17-2026)

* New name: **CCMailSend**, the Windows program is `CCMailSend.exe` (also
  the 32 bit one). `-V`, the help text and the `X-Mailer` header show
  "CCMailSend v1.30 (based on mailsend 1.20)". The Message-ID ends with
  `.ccmailsend@host`. On Linux/macOS `make` builds `ccmailsend`.
* Windows version information in the exe (file properties in Explorer).
* License stays MIT, with a second copyright line for the CCMailSend
  changes.
* No functional changes to v1.20-citro2: options, exit codes and the
  MIME structure are the same. Scripts only need the new exe name.

# v1.20-citro2 (Dec-13-2026)

* New option `-smime-sign`: S/MIME signing of the mail mailsend builds
  (text, HTML, inline images, `-alt-text`, attachments). Clear-signed by
  default, `-smime-opaque` for opaque-signed. Certificate as PFX/P12 or PEM
  (`-smime-cert`, `-smime-key`, `-smime-chain`), password from
  `-smime-pass-file`, `-smime-pass` or `MAILSEND_SMIME_PASS`. Certificate,
  key, password, validity and From address are checked before connecting,
  new exit codes 9 to 14. See [smime.md](smime.md). Branch
  `feature/10-smime`.
* HTML mails with inline images (`-attach mail.html,text/html,i` plus
  `-content-id` images) are built as `multipart/related`, signed and
  unsigned: the logo is shown in the text in every mail program, the HTML
  part has no file name any more. See [related.md](related.md). Branch
  `feature/11-related`.
* `-content-id` applies to the next `-attach` only (before: to all
  following `-attach`, so a PDF after the logo got the same Content-ID).
  Warnings for a `-content-id` without `-attach` and for duplicate
  Content-IDs. See [content-id.md](content-id.md). Branch
  `feature/12-content-id`.
* Windows build: the small OpenSSL keeps CMS and 3DES (for S/MIME), the
  exe is about 170 KB larger (x64 4.1 MB, x86 3.2 MB).

# v1.20-citro1 (Dec-02-2026)

* mailsend v1.20 plus the patches 1 to 9: connection handling, error
  handling and exit codes, non-ASCII text, log file, Message-ID, fixes from
  forks, `-alt-text`, format string checks, smaller Windows build. See the
  files in `doc/` and the README.
* Signed Windows builds (x64, x86), MinGW-w64 with msvcrt, run on Windows 7
  SP1 and later.

---
Markus Debus, CITRO Computer, created with the help of the AI assistant
Claude (Anthropic).
