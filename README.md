# CCMailSend

CCMailSend is a command line program to send mail via SMTP, made for scripts
and unattended jobs on Windows. It is based on
[mailsend](https://github.com/muquit/mailsend) 1.20 by Muhammad Muquit and
adds S/MIME signing, correct HTML mails with inline images, reliable exit
codes, a useful log file and many fixes.

```
CCMailSend.exe -smtp smtp.example.com -port 587 -starttls -auth -user me@example.com -pass secret ^
  -f me@example.com -t customer@example.org -sub "Invoice 2026-123" -cs utf-8 ^
  -attach mail.html,text/html,i ^
  -content-id logo -attach logo.png,image/png,i ^
  -attach invoice.pdf,application/pdf,a ^
  -smime-sign -smime-cert C:\certs\me.pfx -smime-pass-file C:\certs\pass.txt
```

## Download

Signed Windows builds (64 bit and 32 bit) are under
[Releases](https://github.com/citrocom/CCMailSend/releases). Each ZIP contains
`CCMailSend.exe`, the licenses and a short README.

* Runs on Windows 7 SP1 and later (also Windows 10 32 bit), no Universal CRT
  update needed
* One static exe of about 4 MB (x64) or 3 MB (x86), no DLLs, no installer
* Code signed by Markus Debus (Certum Code Signing, with timestamp)

## Features

From mailsend:

* SMTP with STARTTLS or SSL/TLS, IPv4 and IPv6
* Authentication: LOGIN, PLAIN, CRAM-MD5
* Attachments, inline attachments, HTML mails, one line messages
* Several recipients, Cc, Bcc, custom headers, read receipts

Added in CCMailSend:

| Change | Documentation |
|---|---|
| S/MIME signing (`-smime-sign`): text, HTML, inline images and attachments, PFX or PEM certificates or the Windows certificate store (`-smime-thumbprint`, also smart cards and tokens), signatures stay valid through Microsoft 365 | [doc/smime.md](doc/smime.md) |
| S/MIME encryption (`-smime-encrypt`) for the recipient certificates, also signed and encrypted | [doc/smime.md](doc/smime.md) |
| HTML mails with inline images as `multipart/related`: the logo is shown in the text in every mail program | [doc/related.md](doc/related.md) |
| `-content-id` applies to the next `-attach` only, warnings for unused or duplicate Content-IDs | [doc/content-id.md](doc/content-id.md) |
| `-alt-text file\|auto`: plain text version of HTML mails | [doc/alt-text.md](doc/alt-text.md) |
| Error handling: every error is reported, specific exit codes for scripts | [doc/error-handling.md](doc/error-handling.md) |
| Connection handling: all addresses of a host are tried, timeouts also for TLS, clear error reasons | [doc/connection.md](doc/connection.md) |
| Non-ASCII text (umlauts) in subject, names, headers and file names | [doc/non-ascii.md](doc/non-ascii.md) |
| Useful log file (`-log`) for unattended use | [doc/logging.md](doc/logging.md) |
| `Message-ID` header | [doc/message-id.md](doc/message-id.md) |
| Small fixes collected from other forks | [doc/fixes-from-forks.md](doc/fixes-from-forks.md) |
| Compiler format string checks | [doc/format-checks.md](doc/format-checks.md) |
| Smaller Windows build (reduced OpenSSL) | [doc/small-windows-build.md](doc/small-windows-build.md) |

Changes per version: [doc/ChangeLog-CCMailSend.md](doc/ChangeLog-CCMailSend.md).

## Examples

Simple text mail via a server with STARTTLS:

```
CCMailSend.exe -smtp smtp.example.com -port 587 -starttls -auth -user me@example.com -pass secret ^
  -f me@example.com -t you@example.org -sub "Test" -M "Hello from CCMailSend"
```

Password from the environment instead of the command line (not visible in
the process list):

```
set SMTP_USER_PASS=secret
CCMailSend.exe -smtp smtp.example.com -port 587 -starttls -auth -user me@example.com ^
  -f me@example.com -t you@example.org -sub "Test" -M "Hello"
```

HTML mail with a logo in the text and a PDF attachment: give `-content-id`
right before the `-attach` of the picture, reference it in the HTML with
`<img src="cid:logo">`. Add `-alt-text auto` for a plain text version.

S/MIME signing: see the example at the top and [doc/smime.md](doc/smime.md)
(options, password order, exit codes 9 to 15, test certificate, notes on
transport rules that break signatures). With a certificate from the Windows
certificate store:

```
CCMailSend.exe ... -smime-sign -smime-thumbprint 8f3a41...9c
```

Signed and encrypted for the recipient:

```
CCMailSend.exe ... -t customer@example.org -smime-sign -smime-cert me.pfx -smime-pass-file pass.txt ^
  -smime-encrypt -smime-encrypt-cert customer.cer
```

Write a log file for scheduled tasks:

```
CCMailSend.exe ... -log C:\logs\mail.log
```

`CCMailSend.exe -help` lists all options, `CCMailSend.exe -example` shows
more examples. The other files in [doc/](doc/) are the documentation of
mailsend; their examples use the command name `mailsend`, which is
`CCMailSend.exe` here.

## Exit codes

`0` means the mail was accepted by the server. Every other value names the
reason (connection, TLS, authentication, rejected recipient, file not found,
S/MIME certificate etc.), see [doc/error-handling.md](doc/error-handling.md).

## Building

Windows exe, cross compiled on Linux or macOS with MinGW-w64 (OpenSSL is
downloaded and built static):

```
OPENSSL_SMALL=1 scripts/mk_mingw.sh ~/mingw-work        # CCMailSend.exe, 64 bit
OPENSSL_SMALL=1 scripts/mk_mingw.sh -32 ~/mingw-work    # CCMailSend32.exe, 32 bit
```

Linux and macOS: `./configure --with-openssl=/usr && make` builds
`ccmailsend`. Details: [doc/compiling.md](doc/compiling.md).

## Branches

* `main`: CCMailSend (this README); `citro` is its former name, the
  releases v1.20-citroN were built from it
* `feature/1-connection` … `feature/12-content-id`: each change as a
  separate patch against mailsend 1.20, with its documentation
* `patches-v1.20`: mailsend 1.20 plus all patches
* `master`: the original mailsend, unchanged

## License

MIT, see [LICENSE.txt](LICENSE.txt). The Windows builds contain OpenSSL
(Apache License 2.0).

Copyright (C) 2001-2026 Muhammad Muquit (mailsend)<br>
Copyright (C) 2026 Markus Debus, CITRO Computer (CCMailSend changes)

The CCMailSend changes were made by Markus Debus, CITRO Computer, with the
help of the AI assistant Claude (Anthropic). Thanks to Muhammad Muquit for
mailsend.
