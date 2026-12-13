# HTML mails with inline images (multipart/related)

An HTML mail that shows a logo or other pictures in the text references
them with `cid:` (`<img src="cid:logo">`), the picture is attached with
the same Content-ID (`-content-id logo`). mailsend now puts the HTML and
these inline parts into `multipart/related`, as RFC 2387 describes it;
other attachments (PDF etc.) stay in `multipart/mixed`:

```
multipart/mixed                 only if there are other attachments
  +- multipart/related; type="text/html"
  |    +- text/html             the mail text, without file name
  |    +- image/png             Content-ID: <logo>
  +- application/pdf            normal attachment
```

Before, all parts were side by side in one `multipart/mixed`, and the
HTML part had a file name. Exchange/Outlook shows such mails correctly
in most cases (it rebuilds them on delivery), but other mail programs
(Apple Mail, webmail, mobile apps) show the logo as an attachment and
not in the text, or the HTML as attachment `mail.html`. Outlook does not
show the inline images of a signed mail with the old structure (see
[smime.md](smime.md)).

## When it is used

Always, without a new option, if all of this is true:

* the mail text is HTML: `-attach file.html,text/html,i` (inline, without
  Content-ID) or `-M` with `-mime-type text/html`,
* at least one `-attach` has a Content-ID (`-content-id`),
* no `-alt-text` (it builds `multipart/related` inside
  `multipart/alternative` itself, see [alt-text.md](alt-text.md)),
* no `-embed-image` and no `-msg-body` (they have their own structure),
* no `-content-type`: an explicit `-content-type` keeps the old flat
  structure.

Mails without inline images are unchanged.

## Example

```
mailsend -smtp smtp.example.com -port 587 -starttls -auth -user me -pass secret \
  -f me@example.com -t you@example.org -sub "Rechnung" -cs utf-8 \
  -attach mail.html,text/html,i \
  -attach rechnung.pdf,application/pdf,a \
  -content-id logo -attach logo.png,image/png,i
```

`-content-id` applies to all following `-attach`. Give it right before the
picture and attach the picture last, otherwise the PDF gets the same
Content-ID.

## How to test

Send such a mail to a test server that saves the mail (or save it from
the mail program as `.eml`) and look at the structure, e.g. with Python:

```
python3 -c "import email,sys; m=email.message_from_binary_file(open(sys.argv[1],'rb')); [print(p.get_content_type(), p.get('Content-ID') or '') for p in m.walk()]" mail.eml
```

Expected:

```
multipart/mixed
multipart/related
text/html
image/png <logo>
application/pdf
```

Open the mail in Outlook, Thunderbird and a webmail: the logo is shown in
the text, only the PDF is listed as attachment.

The old structure for comparison: the same command with
`-content-type multipart/mixed`.

---
Contributed by Markus Debus, CITRO Computer, created with the help of the AI
assistant Claude (Anthropic).
