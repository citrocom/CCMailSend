# -content-id applies to the next -attach only

`-content-id` sets the Content-ID of an attachment, for example of a logo
that the HTML text shows with `<img src="cid:logo">`.

## Change

Before, `-content-id` stayed set for **all** following `-attach`. In

```
-content-id logo -attach logo.png,image/png,i -attach rechnung.pdf,application/pdf,a
```

the PDF got the Content-ID `logo` too. Two parts with the same Content-ID
are not allowed (RFC 2392); mail programs then show the wrong part as the
picture or hide the PDF.

Now `-content-id` is used by the **next** `-attach` only and is reset
afterwards. Each picture gets its own `-content-id`:

```
mailsend -smtp smtp.example.com -port 587 -starttls -auth -user me -pass secret \
  -f me@example.com -t you@example.org -sub "Rechnung" -cs utf-8 \
  -attach mail.html,text/html,i \
  -content-id logo -attach logo.png,image/png,i \
  -content-id sign -attach signature.png,image/png,i \
  -attach rechnung.pdf,application/pdf,a
```

The order of the attachments no longer matters.

A Content-ID given in the `-attach` string itself (5th field,
`file,mime,disposition,name,content-id`) works as before.

## Warnings

mailsend prints a warning (and writes it to the `-log` file), but still
sends the mail, when

* `-content-id` is not followed by any `-attach`, e.g. given after the
  picture: `-attach logo.png,image/png,i -content-id logo`. The Content-ID
  is ignored, the picture is not shown in the text.
* two attachments have the same Content-ID.

## Compatibility

Command lines that give `-content-id` right before the picture (as the
examples and the test script `test/test_emded2.sh` do) work unchanged.
A command line that relied on one `-content-id` for several attachments
must now give it before each of them; since equal Content-IDs are invalid
anyway, this should not happen in practice.

Patch by Markus Debus, CITRO Computer, created with the help of the AI
assistant Claude (Anthropic).
