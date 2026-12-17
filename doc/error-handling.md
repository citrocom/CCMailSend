# Error handling and exit codes

Before, several errors were not detected or were reported as success, and
every error ended with exit code 1. This patch makes mailsend report every
error and return a specific exit code, so that scripts can react to the
cause (e.g. retry later if the server is down, alert an administrator if the
password is wrong).

## Errors that were reported as success before

* **Rejected recipients.** A rejected `RCPT TO` was skipped and the mail was
  sent to the remaining recipients with exit code 0. Now it is an error (exit
  code 5). Reply 251 ("user not local, will forward") is accepted.
* **Rejected EHLO/HELO** is an error now. Very old servers that do not know
  EHLO get HELO as a fallback (RFC 5321, section 3.2), but only after a real
  rejection (5xx), not after a timeout.
* **Broken connection while sending** (write error, no reply) is an error
  (exit code 6) instead of "mail sent".
* **Authentication requested but not possible** (`-auth...` given, but the
  server offers no usable mechanism) is always an error (exit code 4). Before,
  with `-q` the mail was sent without authentication.
* **Mail not accepted after DATA** shows the server's reply.

## SMTP protocol

* Multi-line replies (`250-...`) are read completely for every command, not
  only for EHLO. Before, the remaining lines were read as the reply to the
  next command, which shifted all following replies.
* A reply that consists of the code only (e.g. `250`) is accepted.
* `MAIL FROM:<...>` and `RCPT TO:<...>` without a space after the colon (RFC
  5321 syntax; some servers reject the old form). With `NOTIFY_RCPT` the
  address is in angle brackets as well.

## Exit codes

| Code | Meaning |
|------|---------|
| 0 | mail accepted by the server |
| 1 | invalid options, local file problems, other errors |
| 2 | could not connect: connection refused (port closed or no service on this port), rarely another network error (e.g. network unreachable) |
| 3 | TLS error (handshake, certificate, STARTTLS not available) |
| 4 | authentication failed or not possible |
| 5 | rejected by the server (greeting, EHLO, sender, recipient, mail) |
| 6 | connection lost or no reply from the server after the connection was established (`-read-timeout`) |
| 7 | host name of the SMTP server could not be resolved (DNS) |
| 8 | connection timed out: no answer within `-ct` seconds (server down, wrong address or blocked by a firewall) |
| 9 to 15 | S/MIME signing and encryption (`-smime-sign`, `-smime-encrypt`), see [smime.md](smime.md) |

The first error that is detected determines the code. The codes are also
listed in `mailsend -help`. For codes 2, 7 and 8 the reason is part of the
error message, e.g.

```
Error: Could not find host "mail.example.com" (DNS: Name or service not known)
Error: Could not connect to SMTP server "mail.example.com" at port 25: host name could not be resolved (DNS)
```

## Other fixes in this patch

* `-msg-body`: Content-Type defaults to `text/plain` (was `(null)`), and
  `-mime-type` is also honoured when it is given after `-msg-body`.
* `-embed-image`: correct MIME structure (`multipart/related` with the HTML
  and the images, inside `multipart/mixed` when there are other attachments),
  boundaries are quoted.
* `-list_address`: the last line of the file was dropped if it had no
  trailing newline.
* User name, password and `-name` may be up to 255 characters (was 63);
  longer values are an error instead of being cut silently (which led to
  mysterious authentication failures with long passwords).
* No endless loop when a prompt (To:, Subject:, ...) reads EOF from stdin.
* Memory leaks in AUTH LOGIN/PLAIN/CRAM-MD5 fixed; CRAM-MD5 uses `HMAC()`
  instead of the `HMAC_CTX` API, which is deprecated since OpenSSL 3.0.
* `newAddress()` NULL check, `%p` for pointers in debug output.
* MinGW / Visual Studio 2015+: C99 `snprintf()` is used. The old
  `#define snprintf _snprintf` is only active for Visual Studio before 2015;
  `_snprintf()` does not NUL-terminate on truncation.
* `scripts/tls-test/smtpstub.py`: new mode `rejectrcpt` (rejects `RCPT TO`
  with 550) for the tests below.

## Examples

```
mailsend -smtp mail.example.com -port 587 -starttls -auth -user me -pass secret \
         -f me@example.com -t you@example.com -sub test -M hello
echo "exit code: $?"
```

Windows batch file:

```
CCMailSend.exe -smtp mail.example.com ...
if %ERRORLEVEL%==7 echo SMTP server name is wrong (DNS)
if %ERRORLEVEL%==8 echo SMTP server not reachable, try again later
if %ERRORLEVEL%==4 echo wrong user name or password
```

## How to test

```
S=scripts/tls-test/smtpstub.py
A="-f a@b.c -sub test -M hello -q"

# 0: delivered
python3 $S 2600 plain - - /tmp/o0.txt & sleep 1
./mailsend -smtp 127.0.0.1 -port 2600 -t d@e.f $A; echo $?          # 0

# 5: recipient rejected (before: 0)
python3 $S 2601 rejectrcpt - - /tmp/o5.txt & sleep 1
./mailsend -smtp 127.0.0.1 -port 2601 -t d@e.f $A; echo $?          # 5

# 7: DNS
./mailsend -smtp does-not-exist.invalid -t d@e.f $A; echo $?        # 7

# 2: connection refused (nothing listens on port 2602)
./mailsend -smtp 127.0.0.1 -port 2602 -t d@e.f $A; echo $?          # 2

# 3: -starttls, but the server does not offer it
python3 $S 2603 nostarttls - - /tmp/o3.txt & sleep 1
./mailsend -smtp 127.0.0.1 -port 2603 -starttls -t d@e.f $A; echo $?  # 3

# 4: -auth-cram-md5, but the server offers only PLAIN and LOGIN
python3 $S 2604 plain - - /tmp/o4.txt & sleep 1
./mailsend -smtp 127.0.0.1 -port 2604 -auth-cram-md5 -user u -pass p -t d@e.f $A; echo $?  # 4

# 1: invalid option
./mailsend -no-such-option; echo $?                                  # 1
```

---
Contributed by Markus Debus, CITRO Computer, created with the help of the AI
assistant Claude (Anthropic).
