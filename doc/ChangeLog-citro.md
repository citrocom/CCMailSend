# ChangeLog of the CITRO Computer build

Builds of the branch `citro` of the fork citrocom/mailsend: the official
mailsend plus the patches in the branches `feature/...` (offered to the
author). The changes of the official versions are in
[ChangeLog.md](ChangeLog.md).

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
