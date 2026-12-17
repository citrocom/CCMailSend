/*
**  SMTP routines for mailsend - a simple mail sender via SMTP
**
**  Limitations and Comments:
**    SMTP RF[C] RFC-821
**    Also look at: TCP/IP Illustraged Vol 1 by Richard Stevens
**
**    Written mainly for NT, Unix has this kind of tools in hundreds.
**
**  Development History:
**      who                  when           why
**      muquit@muquit.com    Mar-26-2001    first cut
*/

#include "mailsend.h"

static char buf[BUFSIZ];
static int  bufsz = sizeof(buf) - 1;
static int  break_out=0;

static char smtp_line[BUFSIZ];
static char smtp_errbuf[BUFSIZ];
static int  smtp_code;
static int  smtp_sep;
static int  s_esmtp=0;
static char *s_helo_domain=NULL; /* for the Message-ID fallback */

#ifdef WINNT
static BOOL 
    WINAPI CntrlHandler(DWORD CtrlEvent);
#else
#define closesocket close
#endif /* WINNT */

void smtpDisconnect(void)
{
    msock_close();
}
/* connect to SMTP server and returns the socket fd */
static SOCKET smtpConnect(char *smtp_server,int port)
{
    SOCKET
        sfd;

    if (g_use_protocol == MSOCK_USE_IPV4)
    {
        showVerbose("Forcing to use IPv4 address of SMTP server\n");
    }
    else if (g_use_protocol == MSOCK_USE_IPV6)
    {
        showVerbose("Forcing to use IPv6 address of SMTP server\n");
    }
    else
    {
        showVerbose("Will detect IPv4 or IPv6 automatically\n");
    }
    
    sfd=clientSocket(g_use_protocol, smtp_server,port, g_connect_timeout);
    if (sfd == INVALID_SOCKET)
    {
        /*
        ** exit code 2 has three main reasons: say which one
        */
        const char
            *reason;
        char
            rbuf[200];
        int
            code = MS_EXIT_CONNECT;
        switch (msock_connect_failure())
        {
            case MSOCK_CONNECT_DNS:
                reason = "host name could not be resolved (DNS)";
                code = MS_EXIT_DNS;     /* exit code 7 */
                break;
            case MSOCK_CONNECT_REFUSED:
                reason = "connection refused (port closed or no service "
                         "on this port)";
                break;
            case MSOCK_CONNECT_TIMEOUT:
                (void) snprintf(rbuf,sizeof(rbuf),
                    "connection timed out after %d seconds (no answer: server "
                    "down, wrong address or blocked by a firewall)",
                    g_connect_timeout);
                reason = rbuf;
                code = MS_EXIT_CONNTIMEOUT; /* exit code 8 */
                break;
            default:
                /* e.g. network or host unreachable, IPv6 not available */
                if (*msock_connect_failure_detail() != '\0')
                {
                    (void) snprintf(rbuf,sizeof(rbuf),"network error: %s",
                                    msock_connect_failure_detail());
                    reason = rbuf;
                }
                else
                    reason = "network error (e.g. network or host unreachable)";
                break;
        }
        errorMsg("Could not connect to SMTP server \"%s\" at port %d: %s",
                smtp_server,port,reason);
        set_exit_code_reason(code,reason); /* exit code, reason, 2/7/8 */
        return (INVALID_SOCKET);
    }

    /* read/write timeouts, also effective for TLS (-ssl, STARTTLS) */
    msock_set_timeouts(sfd,g_read_timeout);

    /* set the socket to msock lib's static place, not thread safe*/
    msock_set_socket(sfd);

    return (sfd);
}

int read_smtp_multi_lines(void)
{
    int
        rc,
        lcnt = 0;
    if (smtp_sep == A_DASH)
    {
        for (;;)
        {
            rc=read_smtp_line();
            if (rc < 0)
                break;
            lcnt++;
            if (lcnt >= 100)
            {
                errorMsg("Too many lines from server\n");
                rc=(-1);
                goto ExitProcessing;
            }
            if (smtp_sep != A_DASH)
                break;
        }
    }
    smtp_sep = A_SPACE;
    return(0);
ExitProcessing:
    return(1);
}

/*
 * sfd   socket 
 *
 * return 0 on success, -1 on failure
 *
 * populates globals: smtp_code,smtp_line and smtp_errbuf on error
 *
 */
int read_smtp_line(void)
{
    int
        rc=(-1),
        n;

    char
        tbuf[BUFSIZ],
        lbuf[BUFSIZ];

    memset(smtp_line,0,sizeof(smtp_line));
    memset(smtp_errbuf,0,sizeof(smtp_errbuf));
    smtp_code=(-1);

    memset(lbuf,0,sizeof(lbuf));
    /* read a line */
    n=msock_gets(lbuf,sizeof(lbuf)-1, g_read_timeout);
    if (n < 0)
    {
        /* closed by the server, timeout or socket error */
        set_exit_code(MS_EXIT_CONNLOST);
    }
    if (n < 3 )
    {
        /*errorMsg("Error reading SMTP line, read %d bytes",n);*/
        return(-1);
    }
    showVerbose("[S] %s\n",lbuf);
    /*
    ** RFC 5321: reply code (3 digits), then "-" (more lines follow) or
    ** " " or the end of the line, then an optional text. A reply like
    ** "250" without text is valid (was treated as an error before).
    */
    if (isdigit((unsigned char) lbuf[0]) &&
        isdigit((unsigned char) lbuf[1]) &&
        isdigit((unsigned char) lbuf[2]) &&
        (n == 3 || lbuf[3] == ' ' || lbuf[3] == A_DASH))
    {
        memset(tbuf,0,sizeof(tbuf));
        memcpy(tbuf,lbuf,3);
        smtp_code=atoi(tbuf);

        smtp_sep=(n > 3) ? lbuf[3] : A_SPACE;

        (void) snprintf(smtp_line,sizeof(smtp_line)-1,"%s",
                        (n > 4) ? lbuf + 4 : "");
        rc=0;
    }
    else
    {
        (void) snprintf(smtp_errbuf,sizeof(smtp_errbuf)-1,"%s",lbuf);
    }
    

    return(rc);
}

/*
** Read a complete (possibly multi-line) SMTP reply. smtp_code and
** smtp_line hold the values of the last line.
** returns 0 on success, -1 on failure
*/
static int read_smtp_reply(void)
{
    int
        rc,
        lcnt = 0;

    rc = read_smtp_line();
    while (rc == 0 && smtp_sep == A_DASH)
    {
        if (++lcnt >= 100)
        {
            errorMsg("Too many lines in SMTP reply");
            return(-1);
        }
        rc = read_smtp_line();
    }
    smtp_sep = A_SPACE;
    return(rc);
}

/*
** Send STARTTLS and do the TLS handshake. On success all server
** capabilities learned so far are discarded, the caller must send EHLO
** again (RFC 3207).
** returns 0 on success, -1 on failure
*/
static int smtp_start_tls(SOCKET sfd,const char *host)
{
    int
        rc=(-1);
    memset(buf,0,sizeof(buf));
    (void) snprintf(buf,sizeof(buf)-1,"%s\r\n","STARTTLS");
    showVerbose("[C] %s",buf);
    msock_puts(buf);
    rc=read_smtp_reply();
    if (rc != 0 || smtp_code != 220)
    {
        errorMsg("STARTTLS rejected by server: '%d %s'",smtp_code,smtp_line);
        set_exit_code(MS_EXIT_TLS);
        return(-1);
    }
    rc=tls_handshake(sfd,host);
    if (rc == 0)
    {
        clear_server_caps(); /* RFC 3207 */
    }
    return(rc);
}

/* SMTP: HELO */
static int say_helo(char *helo_domain)
{
    int
        cnt=0,
        rc;

    (void) snprintf(buf,sizeof(buf)-1,"%s %s\r\n",
                    s_esmtp ? "EHLO" : "HELO",helo_domain);
    showVerbose("[C] %s",buf);

    /* send */
    msock_puts(buf);
    rc=read_smtp_line();
    if (smtp_code != 250)
    {
        /* the caller reports the error (it may fall back to HELO first) */
        showVerbose("%s failed: '%d %s'\n", s_esmtp ? "EHLO" : "HELO",
                    smtp_code, smtp_line);
        return(-1);
    }
    /* read all the capabilities if separator is - */
    if (smtp_sep == A_DASH)
    {
        for (;;)
        {
            rc=read_smtp_line();
            if (rc == 0)
                add_server_cap_to_list(smtp_line);
            cnt++;
            if (cnt >= 1000)
                break;
            if (rc < 0 || smtp_sep != A_DASH)
                break;
        }
    }
    smtp_sep = A_SPACE;

    return(rc);
}


/* SMTP: MAIL FROM */
static int smtp_MAIL_FROM(char *from)
{
    memset(buf,0,sizeof(buf));
    (void) snprintf(buf,sizeof(buf)-1,"MAIL FROM:<%s>\r\n",from); /* RFC 5321: no space after ':' */
    showVerbose("[C] %s",buf);

    msock_puts(buf);
    if (read_smtp_reply() != 0 || smtp_code != 250)
    {
        errorMsg("MAIL FROM failed: '%d %s'",smtp_code,smtp_line);
        set_exit_code(MS_EXIT_REJECTED);
        return(-1);
    }
    return(0);
}

/* SMTP: quit */
static int smtp_QUIT(void)
{
    showVerbose("[C] QUIT\r\n");
    msock_puts("QUIT\r\n");
    (void) read_smtp_reply();
    /*
    ** google does not seem to write anything back in response to QUIT
    ** command. I'll ignore it anyway
    */
    return(0);
}

/* SMTP: RSET */
/* aborts current mail transaction and cause both ends to reset */
static int smtp_RSET()
{
    msock_puts("RSET\r\n");
    return(read_smtp_reply());
}



/* SMTP: RCPT TO */
static int smtp_RCPT_TO(void)
{
    Sll
        *l,
        *al;

    Address
        *a;

    char
        *x;

    int
        rc;

    al=getAddressList();
    
    for (l=al; l; l=l->next)
    {
        a=(Address *) l->data;
        if (! a)
            return(-1);
        if (! a->address)
            return(-1);

        memset(buf,0,sizeof(buf));
        x=getenv("NOTIFY_RCPT");
        if (x != NULL)
        {
            /* MS Exchange has it */
            showVerbose("NOTIFY_RCPT=%s\n",x);
            (void) snprintf(buf,sizeof(buf)-1,"RCPT TO:<%s> %s\r\n", /* <> also with NOTIFY_RCPT */
                            a->address,x);
        }
        else
        {
            (void) snprintf(buf,sizeof(buf)-1,"RCPT TO:<%s>\r\n",a->address); /* RFC 5321: no space after ':' */
        }

        showVerbose("[C] %s",buf);
        
        msock_puts(buf);
        rc=read_smtp_reply();
        if (rc != 0)
        {
            /* was ignored before: mail was "sent" without this recipient */
            errorMsg("RCPT TO:<%s> failed: no valid reply from server",
                    a->address);
            set_exit_code(MS_EXIT_REJECTED);
            return(-1);
        }
        /* 251 = user not local, will forward (RFC 5321) */
        if (smtp_code != 250 && smtp_code != 251)
        {
            errorMsg("RCPT TO:<%s> failed '%d:%s'\n",
                    a->address,smtp_code,smtp_line);
            set_exit_code(MS_EXIT_REJECTED);
            smtp_RSET();
            return(-1);
        }
    }
    return (0);

}

/* SMTP: DATA */
static int smtp_DATA(void)
{
    int
        rc;

    msock_puts("DATA\r\n");
    showVerbose("[C] DATA\r\n");

    rc=read_smtp_reply();
    if (rc != 0 || smtp_code != 354)
    {
        errorMsg("DATA failed: '%d %s'\n",smtp_code,smtp_line);
        set_exit_code(MS_EXIT_REJECTED);
        return(-1);
    }
    /* until end of mail: dot-stuffing and CRLF line endings */
    msock_set_data_mode(1);
    return(0);
}

/* SMTP: EOM */
/* return 0 on success, -1 on failure */
int smtpEom(int sfd)
{
    int
        rc;

    /* the terminating dot must NOT be stuffed */
    msock_set_data_mode(0);
    msock_puts("\r\n.\r\n");

    showVerbose("\r\n[C] .\r\n");

    /*
    ** Bug# 1 
    ** we want to see smtp code 250 now
    ** if mail is too big, it can mail with 552 message too large
    */
    rc = read_smtp_reply();
    if (rc != 0 || smtp_code != 250)
    {
        errorMsg("Mail not accepted by server: '%d %s'",smtp_code,smtp_line);
        set_exit_code(MS_EXIT_REJECTED);
        rc = (-1);
    }

    return(rc);
}

void doCleanup(void)
{
    smtpDisconnect();
}

#ifdef WINNT
/*
** Handle Ctrl+C 
*/
static BOOL WINAPI CntrlHandler(DWORD CtrlEvent)
{
    break_out=0;

    switch (CtrlEvent)
    {
        case CTRL_C_EVENT:
        {
            break_out=1;
            log_stderr("\nNot sending mail. Exiting.......\n");
            exit_error();
            break;
        }
    }

    return (TRUE);
}
#endif /* WINNT */

int write_to_socket(char *str)
{
    int
        n;
    if (str == NULL)
    {
        return (-1);
    }
    n = msock_puts(str);
    /*showVerbose("%d bytes: %s\n",n, str);*/
    return(n);
}

/*
** return 0 on success
*/
int encode2base64andwrite2socket(const char *str)
{
    FILE
        *tfp1 = NULL,
        *tfp2 = NULL;
    char
        mbuf[1000],
        oneline_tempfile1[MUTILS_PATH_MAX],
        oneline_tempfile2[MUTILS_PATH_MAX];

    memset(oneline_tempfile1, 0, sizeof(oneline_tempfile1));
    /* write the text to a tmp file */
    tfp1 = mutils_get_tempfileFP(oneline_tempfile1,
            sizeof(oneline_tempfile1)-1);
    if (tfp1 == NULL)
    {
        errorMsg("%s (%d) - Could not open temp file1 for writing (%s)",
                MFL,
                ERR_STR);
        return (-1);
    }
    (void) fprintf(tfp1,"%s",str);
    (void) fclose(tfp1);

    /* open another tmp file to write the base64 of the first tmp file to */
    memset(oneline_tempfile2, 0, sizeof(oneline_tempfile2));
    tfp2 = mutils_get_tempfileFP(oneline_tempfile2,
        sizeof(oneline_tempfile2)-1);
    showVerbose("Oneline temp file2: * %s\n",oneline_tempfile2);
    if (tfp2 == NULL)
    {
        errorMsg("%s (%d) - Could not open temp file2 for writing (%s)",
            MFL,
            ERR_STR);
        return (-1);
    }

    tfp1 = fopen(oneline_tempfile1,"rb");
    if (tfp1 == NULL)
    {
        errorMsg("%s (%d) - Could not open temp file for reading (%s)",
            MFL,
            ERR_STR);
        return(-1);
    }

    mutilsBase64Encode(tfp1,tfp2);
    (void) fclose(tfp1);
    (void) fclose(tfp2);

    /* open the file with base64 and write the content to socket */
    tfp2 = fopen(oneline_tempfile2,"r");
    if (tfp2 == NULL)
    {
        errorMsg("%s (%d) - Could not open temp file for reading (%s)",
            MFL,
            ERR_STR);
        return(-1);
    }
    while(fgets(mbuf, sizeof(mbuf)-1, tfp2))
    {
        write_to_socket(mbuf);
        if (g_show_attachment_in_log)
        {
            showVerbose("[C] %s",mbuf);
        }
    }
    (void) fclose(tfp2);
    unlink(oneline_tempfile1);
    unlink(oneline_tempfile2);
 
    return(0);
}

/*
** send one line messages, each one is an inline attachment
** return 0 if mail is sent, -1 otherwise
*/
static int send_oneline_part(Attachment *a,const char *boundary);

int process_oneline_messages(const char *boundary)
{
    Attachment
        *a = NULL;
    Sll
        *l,
        *oneline_attachment_list;

    oneline_attachment_list = get_oneline_attachment_list();
    if (oneline_attachment_list == NULL)
    {
        return(0);
    }
    print_oneline_attachment_list();

    for (l = oneline_attachment_list; l; l = l->next)
    {
        a = (Attachment *) l->data;
        (void) send_oneline_part(a,boundary);
    }
    return(0);
}

/*
** one -M part (the former loop body of process_oneline_messages)
*/
static int send_oneline_part(Attachment *a,const char *boundary)
{
    /*
    ** [smime] when signing, only 7bit safe encodings: text in
    ** quoted-printable, everything else in base64 (see smime.c)
    */
    const char
        *cte = a->content_transfer_encoding;
    if (MS_SMIME_ACTIVE &&
        strncmp(cte,"base64",6) != 0 &&
        mutilsStrncasecmp((char *) cte,"quoted-printable",16) != 0)
    {
        if (a->mime_type && mutilsStrncasecmp(a->mime_type,"text/",5) == 0)
            cte = "quoted-printable";
        else
            cte = "base64";
    }
    {
        (void) snprintf(buf, bufsz, "\r\n--%s\r\n",boundary);
        write_to_socket(buf);

        if (a->charset && strcmp(a->charset,"none") != 0)
        {
            (void) snprintf(buf, bufsz, "Content-Type: %s; charset=%s\r\n",
                a->mime_type,
                a->charset);
        }
        else
        {
            (void) snprintf(buf, bufsz, "Content-Type: %s\r\n",a->mime_type);
        }
        write_to_socket(buf);

        (void) strcpy(buf,"Content-Disposition: inline\r\n");
        write_to_socket(buf);

        /* add encoding type if needed */
        if (strncmp(cte,"none",4) != 0)
        {
            (void) snprintf(buf, bufsz, "Content-Transfer-Encoding: %s\r\n\r\n",
                    cte);
            write_to_socket(buf);
        }

        
        if (strncmp(cte,"base64",6) == 0)
        {
            /* encode the message to base 64 and write to socket */
            encode2base64andwrite2socket(a->oneline_msg);
        }
        else if (MS_SMIME_ACTIVE &&
                 mutilsStrncasecmp((char *) cte,"quoted-printable",16) == 0)
        {
            /* [smime] */
            char
                *qp = qp_encode(a->oneline_msg,strlen(a->oneline_msg),NULL);
            if (qp == NULL)
                return(-1);
            write_to_socket(qp);
            free(qp);
        }
        else
        {
            /*
            ** no encoding type, so last \r\n was no added, we must
            ** add it or some mailer will thing the mail is invalid
            */
            if (strncmp(cte,"none",4) == 0)
            {
                write_to_socket("\r\n");
            }
            write_to_socket(a->oneline_msg);
            if (g_show_attachment_in_log)
            {
                showVerbose("[C] %s\n",a->oneline_msg);

            }
        }
        write_to_socket("\r\n");
    }
    return(0);
}

/*
** include the content of the file as body of the message
** No encoding will be done.
*/
int include_msg_body(void)
{
    Sll
        *l,
        *msg_body_attachment_head;

    FILE
        *fp = NULL;

    Attachment
        *a;

    char
        *mime_type;

    msg_body_attachment_head = get_msg_body_attachment_list();
    if (msg_body_attachment_head == NULL)
    {
        return(-1);
    }

    l = msg_body_attachment_head;
    a = (Attachment *) l->data;

    /*
    ** -mime-type may have been given after -msg-body, so take the final
    ** value now. Default is text/plain (was "(null)" before).
    */
    /* default text/plain instead of "(null)" */
    mime_type = a->mime_type;
    if (mime_type == NULL)
        mime_type = (*g_mime_type != '\0') ? g_mime_type : "text/plain";

    (void) snprintf(buf,bufsz,"MIME-Version: 1.0\r\n");
    write_to_socket(buf);

    if (MS_SMIME_ACTIVE)
    {
        /*
        ** [smime] signing: the file is encoded (text: quoted-printable,
        ** other types: base64), raw 8bit text would break the signature
        */
        int
            is_text = mutilsStrncasecmp(mime_type,"text/",5) == 0;
        FILE
            *bfp;
        if (is_text && a->charset && strcmp(a->charset,"none") != 0)
            (void) snprintf(buf,bufsz,"Content-Type: %s; charset=%s\r\n",
                            mime_type,a->charset);
        else
            (void) snprintf(buf,bufsz,"Content-Type: %s\r\n",mime_type);
        write_to_socket(buf);
        (void) snprintf(buf,bufsz,"Content-Transfer-Encoding: %s\r\n\r\n",
                        is_text ? "quoted-printable" : "base64");
        write_to_socket(buf);
        if (is_text)
        {
            char
                *text = read_text_file(a->file_path,64 * 1024 * 1024),
                *qp;
            if (text == NULL)
            {
                errorMsg("Could not read message body file: %s",a->file_path);
                return(-1);
            }
            qp = qp_encode(text,strlen(text),NULL);
            free(text);
            if (qp == NULL)
                return(-1);
            write_to_socket(qp);
            free(qp);
        }
        else
        {
            FILE
                *tfp;
            char
                tmpf[MUTILS_PATH_MAX];
            memset(tmpf,0,sizeof(tmpf));
            bfp = fopen(a->file_path,"rb");
            if (bfp == NULL)
            {
                errorMsg("Could not open message body file: %s",a->file_path);
                return(-1);
            }
            tfp = mutils_get_tempfileFP(tmpf,sizeof(tmpf)-1);
            if (tfp == NULL)
            {
                (void) fclose(bfp);
                errorMsg("Could not create temp file (%s)",ERR_STR);
                return(-1);
            }
            mutilsBase64Encode(bfp,tfp);
            (void) fclose(bfp);
            (void) fclose(tfp);
            tfp = fopen(tmpf,"r");
            if (tfp == NULL)
            {
                unlink(tmpf);
                return(-1);
            }
            while (fgets(buf,bufsz,tfp))
                write_to_socket(buf);
            (void) fclose(tfp);
            unlink(tmpf);
        }
        write_to_socket("\r\n");
        return(0);
    }

    if (a->charset && strcmp(a->charset,"none") != 0)
    {
        (void) snprintf(buf,bufsz,"Content-Type: %s; charset=%s\r\n\r\n",
                mime_type,
                a->charset);
    }
    else
    {
        (void) snprintf(buf,bufsz,"Content-Type: %s\r\n\r\n",mime_type);
    }
    write_to_socket(buf);

    fp=fopen(a->file_path,"r");
    if (fp == (FILE *) NULL)
    {
        errorMsg("Could not open message body file: %s",a->file_path);
        return (-1);
    } 

    while (fgets(buf,bufsz,fp))
    {
        write_to_socket(buf);
        if (g_show_attachment_in_log)
        {
            showVerbose("[C] %s",buf); 
        }
    }
    (void) fclose(fp);

    (void) snprintf(buf,bufsz,"\r\n\r\n");
    msock_puts(buf);
    showVerbose("%s",buf);
    return(0);
}

int include_image(void)
{
    return(0);
}

static void cleanup_attachment(Attachment *a)
{
    if (a == NULL)
        return;
    if (a->fp_read)
    {
        (void) fclose(a->fp_read);
    }
    if (*a->mime_tmpfile != '\0')
    {
        unlink(a->mime_tmpfile);
    }
}


/*
** return the attachment with fp_read member open.
** If encoding type requires some kind of encoding,
** mime_tmpfile will contain the file which holds the
** encoded content. The caller must close the file pointer
** and unlik the tmp_filename
** return NULL on error
*/
static Attachment *get_encoded_attachment(Attachment *a)
{
    FILE
        *fp_read = NULL,
        *tfp_write = NULL;
    int
        tempfile_opened = 0;

    if (strncmp(a->content_transfer_encoding, "base64", 6) == 0)
    {
        tfp_write = mutils_get_tempfileFP(a->mime_tmpfile,sizeof(a->mime_tmpfile)-1);
        if (tfp_write == NULL)
        {
            errorMsg("%s (%d) - Could not create temp file for MIME (%s)",
                    MFL,
                    ERR_STR);
            return(NULL);
        }
        tempfile_opened = 1;
        showVerbose("%s (%d) - MIME temp file: %s created successfully, FILE pointer=%p\n",
                MFL,
                a->mime_tmpfile,
                (void *) tfp_write);

        /* open the file to attach */
        fp_read = fopen(a->file_path,"rb");
        if (fp_read == (FILE *) NULL)
        {
            errorMsg("%s (%d) - Could not open file for %s reading (%s)",
                    MFL,
                    a->file_path,
                    ERR_STR);
            goto ExitProcessing;
        }

        showVerbose("%s (%d) - Writing Content to FILE pointer: %p\n",
                MFL,
                (void *) tfp_write);
        /* write base64 content to tmp file */
        mutilsBase64Encode(fp_read,tfp_write);
        (void) fclose(fp_read);
        fp_read = NULL;

        (void) fclose(tfp_write);
        tfp_write = NULL;
        a->fp_read = fopen(a->mime_tmpfile, "r");
        if (a->fp_read == (FILE *) NULL)
        {
            errorMsg("%s (%d) - Could not open file for %s reading (%s)",
                    MFL,
                    a->file_path,
                    ERR_STR);
            goto ExitProcessing;
        }
        if (tempfile_opened)
        {
            unlink(a->mime_tmpfile);
        }
        return(a);
    }
    /* [smime] quoted-printable (only used when signing, see smime.c) */
    if (MS_SMIME_ACTIVE &&
        mutilsStrncasecmp(a->content_transfer_encoding,"quoted-printable",16) == 0)
    {
        tfp_write = mutils_get_tempfileFP(a->mime_tmpfile,sizeof(a->mime_tmpfile)-1);
        if (tfp_write == NULL)
        {
            errorMsg("%s (%d) - Could not create temp file for MIME (%s)",
                    MFL,
                    ERR_STR);
            return(NULL);
        }
        if (qp_encode_file(a->file_path,tfp_write) != 0)
        {
            (void) fclose(tfp_write);
            unlink(a->mime_tmpfile);
            return(NULL);
        }
        (void) fclose(tfp_write);
        a->fp_read = fopen(a->mime_tmpfile, "r");
        if (a->fp_read == (FILE *) NULL)
        {
            unlink(a->mime_tmpfile);
            return(NULL);
        }
        return(a);
    }

    /* no tmp file */
    memset(a->mime_tmpfile, 0, sizeof(a->mime_tmpfile));
    
    /* open the attachment. caller must close it */
    a->fp_read = fopen(a->file_path, "r");
    if (a->fp_read == (FILE *) NULL)
    {
        errorMsg("%s (%d) - Could not open file for %s reading (%s)",
                MFL,
                a->file_path,
                ERR_STR);
        return (NULL);
    }
    return(a);

ExitProcessing:
    if (tempfile_opened)
    {
        unlink(a->mime_tmpfile);
    }
    return(NULL);
}

/*
** Build a MIME parameter for a (file) name, e.g. '; filename="a b.pdf"'.
** Non-ASCII names (umlauts) are written twice:
**   param="=?UTF-8?B?...?="       RFC 2047 style, understood by Outlook etc.
**   param*=UTF-8''%C3%A4...       RFC 2231, the standard (if with_2231)
** Returns a malloc'ed string, NULL on error. Caller must free().
*/
static char *name_param(const char *param,const char *value,int with_2231)
{
    char
        *v1 = NULL,
        *v2 = NULL,
        *q = NULL,
        *out = NULL;
    size_t
        sz;

    if (param == NULL || value == NULL)
        return(NULL);

    if (header_needs_encoding(value))
    {
        v1 = rfc2047_encode(value,0);
        if (v1 == NULL)
            return(NULL);
        q = quote_string(v1);
        if (with_2231)
            v2 = rfc2231_encode(value);
    }
    else
    {
        q = quote_string(value);
    }
    if (q == NULL)
        goto cleanup;

    sz = strlen(param) * 2 + strlen(q) + (v2 ? strlen(v2) : 0) + 16;
    out = (char *) malloc(sz);
    if (out == NULL)
        goto cleanup;
    if (v2)
        (void) snprintf(out,sz,"; %s=%s; %s*=%s",param,q,param,v2);
    else
        (void) snprintf(out,sz,"; %s=%s",param,q);

cleanup:
    if (v1) free(v1);
    if (v2) free(v2);
    if (q)  free(q);
    return(out);
}

/*
** write MIME headers, encode attachment if needed
** and write to socket
** returns 0 on success -1 on failure
*/
int send_attachment(Attachment *a, const char *boundary)
{
    Attachment
        *encoded_attachment;

    encoded_attachment = get_encoded_attachment(a);
    if (encoded_attachment == NULL)
    {
        errorMsg("%s (%d) - Could not encode attachment %s",
                MFL,
                a->file_path);
        return(-1);
    }

    (void) snprintf(buf, bufsz,"\r\n--%s\r\n",boundary);
    write_to_socket(buf);

    /*
    ** charset only makes sense for text types (was also written for PDFs,
    ** images etc.); the name parameter is now written in both cases.
    */
    {
        char
            *np = a->attachment_name ?
                  name_param("name",a->attachment_name,0) : NULL;
        if (a->charset && strncmp(a->charset,"none", 4) != 0 &&
            a->mime_type && mutilsStrncasecmp(a->mime_type,"text/",5) == 0)
        {
            (void) snprintf(buf, bufsz, "Content-Type: %s; charset=%s%s\r\n",
                    a->mime_type,
                    a->charset,
                    np ? np : "");
        }
        else
        {
            (void) snprintf(buf, bufsz, "Content-Type: %s%s\r\n",
                    a->mime_type,
                    np ? np : "");
        }
        if (np)
            free(np);
    }
    write_to_socket(buf);
    
    if (a->content_id == NULL)
    {
        if (strncmp(a->content_disposition, "inline", 6) == 0)
        {
            (void) snprintf(buf, bufsz, "Content-Disposition: %s\r\n",a->content_disposition);
        }
        else
        {
            const char
                *fname = a->attachment_name ? a->attachment_name : a->file_name;
            if (fname)
            {
                char
                    *fp = name_param("filename",fname,1);
                (void) snprintf(buf, bufsz, "Content-Disposition: %s%s\r\n",
                    a->content_disposition,
                    fp ? fp : "");
                if (fp)
                    free(fp);
            }
            else
            {
                (void) snprintf(buf, bufsz, "Content-Disposition: %s\r\n",a->content_disposition);
            }
        }
        write_to_socket(buf);
    }

    if (a->content_id)
    {
        (void) snprintf(buf, bufsz, "Content-ID: <%s>\r\n",a->content_id);
        write_to_socket(buf);
        (void) snprintf(buf, bufsz, "X-Attachment-Id: %s\r\n",a->content_id);
        write_to_socket(buf);
    }

    if (strncmp(a->content_transfer_encoding,"none",4) != 0)
    {
        (void) snprintf(buf, bufsz, "Content-Transfer-Encoding: %s\r\n\r\n",
                a->content_transfer_encoding);
        write_to_socket(buf);
    }
    else
    {
        write_to_socket("\r\n");
    }

    /* our FILE pointer is already open and read to read from */
    while (fgets(buf, bufsz, a->fp_read))
    {
        write_to_socket(buf);
    }
    /* close file, remove tmp file if needed */
    cleanup_attachment(a);
    return(0);
}

int process_attachments(const char *boundary)
{
    Attachment
        *a;

    Sll
        *attachment_list,
        *al;

    int
        rc;

    attachment_list = get_attachment_list();
    if (attachment_list == NULL)
    {
        return(0);
    }

    for (al=attachment_list; al; al=al->next)
    {
        a=(Attachment *) al->data;
        if (a == NULL)
            continue;

        rc = send_attachment(a, boundary);
        if (rc == -1)
        {
            errorMsg("%s (%d) - failed to send attachment %s\n",
                    MFL,
                    a->file_path);
            return(-1);
        }
    }
    
    (void) snprintf(buf,sizeof(buf)-1,"\r\n--%s--\r\n",boundary);
    msock_puts(buf);
    showVerbose("%s",buf);

    return(0);
}

/*
** Print multipart/mixed or multipart/related header
** if mixed and embedded images are specified, make
** to use multipart/alternative for the embedded images.
*/
int print_content_type_header(const char *boundary)
{
    Sll
        *oneline_attachment_list,
        *attachment_list,
        *embed_image_list;

    (void) snprintf(buf, bufsz,"MIME-Version: 1.0\r\n");
    write_to_socket(buf);

    if (*g_content_type!='\0')
    {
      (void) snprintf(buf,sizeof(buf)-1,"Content-Type: %s; boundary=\"%s\"\r\n",
              g_content_type,
              boundary);
      write_to_socket(buf);
      return(0);
    }

    oneline_attachment_list = get_oneline_attachment_list();
    attachment_list = get_attachment_list();
    embed_image_list = get_embed_image_attachment_list();
    if (oneline_attachment_list || attachment_list)
    {
        (void) snprintf(buf,sizeof(buf)-1,
                "Content-Type: multipart/mixed; boundary=\"%s\"\r\n", boundary);
        write_to_socket(buf);
        return(0);
    }
    if (embed_image_list)
    {
        (void) snprintf(buf,sizeof(buf)-1,
                "Content-Type: multipart/related; boundary=\"%s\"\r\n", boundary);
        write_to_socket(buf);
        return(0);
    }
    write_to_socket("\r\n");
    return(0);
}

/*
** Embedded images (-embed-image): an HTML part with <img src="cid:..">
** followed by the images, inside a multipart/related container:
**
**   without other parts: the mail itself is multipart/related
**                        (see print_content_type_header)
**   with -attach / -M:   multipart/mixed
**                          +- multipart/related
**                          |    +- text/html
**                          |    +- image ...
**                          +- other parts
**
** Before, two Content-Type headers were written for one part, the
** related container was closed before the images and the boundaries
** were not quoted, which produced broken mails.
*/
int process_embeded_images(const char *boundary)
{
    char
        related[17],
        cid[17],
        tbuf[24];

    const char
        *b;

    Attachment
        *a;

    Sll
        *il,
        *oneline_attachment_list,
        *attachment_list,
        *embed_image_list;

    int
        rc,
        nested,
        ic = 1;

    oneline_attachment_list = get_oneline_attachment_list();
    attachment_list = get_attachment_list();

    embed_image_list = get_embed_image_attachment_list();
    if (embed_image_list == NULL)
    {
        return(0);
    }

    nested = (attachment_list || oneline_attachment_list) ? 1 : 0;
    if (nested)
    {
        memset(related, 0, sizeof(related));
        mutilsGenerateMIMEBoundary(related,sizeof(related));
        b = related;
        (void) snprintf(buf, bufsz,
                "\r\n--%s\r\nContent-Type: multipart/related; boundary=\"%s\"\r\n",
                boundary, related);
        write_to_socket(buf);
    }
    else
    {
        b = boundary;
    }

    (void) snprintf(buf, bufsz,
            "\r\n--%s\r\nContent-Type: text/html; charset=us-ascii\r\n\r\n",b);
    write_to_socket(buf);

    /* write the img tags with cid */
    for (il = embed_image_list; il; il = il->next)
    {
        a = (Attachment *) il->data;
        mutilsGenerateMIMEBoundary(cid,sizeof(cid));
        (void) snprintf(tbuf,sizeof(tbuf)-1,"ii%d_%s",ic,cid);
        a->content_id = xStrdup(tbuf);
        (void) snprintf(buf, bufsz, "<img src=\"cid:%s\" alt=\"inline image %d\"><br>\r\n",
                tbuf,
                ic);
        write_to_socket(buf);
        ic++;
    }

    for (il = embed_image_list; il; il = il->next)
    {
        a = (Attachment *) il->data;
        if (a == NULL)
            continue;
        rc = send_attachment(a,b);
        RETURN_IF_NOT_ZERO(rc);
    }

    /* close the related container; the outer one is closed by the caller */
    if (nested)
    {
        (void) snprintf(buf, bufsz, "\r\n--%s--\r\n",related);
        write_to_socket(buf);
    }
    return(0);
}

static void print_end_boundary(const char *boundary)
{
    if (get_attachment_list() == NULL)
    {
        (void) snprintf(buf,sizeof(buf)-1,"\r\n--%s--\r\n",boundary);
        msock_puts(buf);
        showVerbose("%s",buf);
        return;
    }
    /* process_attachments(boundary) already printed the end bounday */
}

/*
** -alt-text, HTML mail with a plain text alternative
**
** Structure (parts that do not exist are left out):
**
**   multipart/mixed                    only if there are other parts
**     +- multipart/alternative
**     |    +- text/plain               -alt-text file or "auto"
**     |    +- multipart/related        only with inline parts with
**     |         +- text/html           Content-ID or -embed-image
**     |         +- image (Content-ID) ...
**     +- other -attach / -M parts (PDF etc.)
**
** The HTML part is (in this order) the -msg-body file, the first -attach
** with MIME type text/html, disposition inline and no Content-ID, the first
** -M with MIME type text/html, or the HTML generated for -embed-image.
*/

#define ALT_MAX_FILE (16 * 1024 * 1024)

typedef struct
{
    Attachment
        *html_attach,       /* -attach text/html inline */
        *html_oneline,      /* -M with text/html */
        *html_body;         /* -msg-body */
    int
        html_embed;         /* HTML generated for -embed-image */
} AltParts;

static int is_html(const char *mime_type)
{
    return(mime_type && mutilsStrncasecmp((char *) mime_type,"text/html",9) == 0);
}

/* find the HTML part; returns 0 if found, -1 otherwise */
static int alt_find_html(AltParts *ap)
{
    Sll
        *l;
    Attachment
        *a;

    memset(ap,0,sizeof(AltParts));
    l = get_msg_body_attachment_list();
    if (l && l->data)
    {
        a = (Attachment *) l->data;
        if (is_html(a->mime_type) ||
            (a->mime_type == NULL && is_html(g_mime_type)))
        {
            ap->html_body = a;
            return(0);
        }
        errorMsg("-alt-text: the -msg-body file must be HTML (-mime-type text/html)");
        return(-1);
    }
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && is_html(a->mime_type) && a->content_id == NULL &&
            a->content_disposition &&
            mutilsStrncasecmp(a->content_disposition,"inline",6) == 0)
        {
            ap->html_attach = a;
            return(0);
        }
    }
    for (l = get_oneline_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && is_html(a->mime_type))
        {
            ap->html_oneline = a;
            return(0);
        }
    }
    if (get_embed_image_attachment_list())
    {
        ap->html_embed = 1;
        return(0);
    }
    errorMsg("-alt-text: no HTML part found. Use -msg-body with -mime-type "
             "text/html, or -disposition inline -mime-type text/html -attach "
             "file.html, or -M with -mime-type text/html");
    return(-1);
}

/* called by main() after the options are parsed */
int alt_text_check(void)
{
    AltParts
        ap;
    if (*g_alt_text == '\0')
        return(0);
    return(alt_find_html(&ap));
}

/* charset of a part, NULL if none */
static const char *part_charset(Attachment *a)
{
    if (a && a->charset && *a->charset &&
        mutilsStrncasecmp(a->charset,"none",4) != 0)
        return(a->charset);
    return(NULL);
}

/* the plain text and its charset (malloc'ed text) */
static char *alt_get_text(AltParts *ap,const char **charset)
{
    char
        *html = NULL,
        *text;
    const char
        *cs = NULL;

    if (strcmp(g_alt_text,"auto") != 0)
    {
        *charset = *g_alt_text_charset ? g_alt_text_charset : MS_DEFAULT_CHARSET;
        return(read_text_file(g_alt_text,ALT_MAX_FILE));
    }

    /* auto: from the HTML, in the charset of the HTML part */
    if (ap->html_body)
    {
        html = read_text_file(ap->html_body->file_path,ALT_MAX_FILE);
        cs = part_charset(ap->html_body);
    }
    else if (ap->html_attach)
    {
        html = read_text_file(ap->html_attach->file_path,ALT_MAX_FILE);
        cs = part_charset(ap->html_attach);
    }
    else if (ap->html_oneline)
    {
        html = ms_strdup0(ap->html_oneline->oneline_msg);
        cs = part_charset(ap->html_oneline);
    }
    else
    {
        html = ms_strdup0("");
    }
    if (html == NULL)
        return(NULL);
    if (cs == NULL)
        cs = *g_alt_text_charset ? g_alt_text_charset : MS_DEFAULT_CHARSET;
    text = html_to_text(html,cs);
    free(html);
    if (text == NULL)
    {
        errorMsg("Out of memory converting HTML to text");
        return(NULL);
    }
    if (ap->html_embed && (*text == '\0' || *text == '\n'))
    {
        free(text);
        text = ms_strdup0("(This mail contains images.)\n");
    }
    *charset = cs;
    return(text);
}

/* write a text part, base64 encoded (8 bit safe) */
static int alt_write_text_part(const char *boundary,const char *mime_type,
                               const char *charset,const char *text)
{
    (void) snprintf(buf,bufsz,"\r\n--%s\r\n",boundary);
    write_to_socket(buf);
    if (charset)
        (void) snprintf(buf,bufsz,"Content-Type: %s; charset=%s\r\n",
                        mime_type,charset);
    else
        (void) snprintf(buf,bufsz,"Content-Type: %s\r\n",mime_type);
    write_to_socket(buf);
    write_to_socket("Content-Disposition: inline\r\n");
    if (MS_SMIME_ACTIVE)
    {
        /* [smime] text parts in quoted-printable when signing */
        char
            *qp = qp_encode(text,strlen(text),NULL);
        if (qp == NULL)
            return(-1);
        write_to_socket("Content-Transfer-Encoding: quoted-printable\r\n\r\n");
        write_to_socket(qp);
        free(qp);
        return(0);
    }
    write_to_socket("Content-Transfer-Encoding: base64\r\n\r\n");
    return(encode2base64andwrite2socket(text));
}

/* the HTML generated for -embed-image, assigns the Content-IDs */
static int alt_write_embed_html(const char *boundary)
{
    Sll
        *il;
    Attachment
        *a;
    char
        cid[17],
        tbuf[24];
    int
        ic = 1;

    (void) snprintf(buf,bufsz,
            "\r\n--%s\r\nContent-Type: text/html; charset=us-ascii\r\n\r\n",boundary);
    write_to_socket(buf);
    for (il = get_embed_image_attachment_list(); il; il = il->next)
    {
        a = (Attachment *) il->data;
        if (a == NULL)
            continue;
        mutilsGenerateMIMEBoundary(cid,sizeof(cid));
        (void) snprintf(tbuf,sizeof(tbuf)-1,"ii%d_%s",ic,cid);
        a->content_id = xStrdup(tbuf);
        (void) snprintf(buf,bufsz,"<img src=\"cid:%s\" alt=\"inline image %d\"><br>\r\n",
                        tbuf,ic);
        write_to_socket(buf);
        ic++;
    }
    return(0);
}

/* the HTML part itself */
static int alt_write_html(AltParts *ap,const char *boundary)
{
    int
        rc = 0;
    if (ap->html_attach)
    {
        /* no file name for the mail text, some mail programs would show it
           as an additional attachment */
        if (ap->html_attach->attachment_name)
        {
            free(ap->html_attach->attachment_name);
            ap->html_attach->attachment_name = NULL;
        }
        rc = send_attachment(ap->html_attach,boundary);
        ap->html_attach->alt_used = 1;
    }
    else if (ap->html_oneline)
    {
        rc = send_oneline_part(ap->html_oneline,boundary);
        ap->html_oneline->alt_used = 1;
    }
    else if (ap->html_body)
    {
        char
            *html = read_text_file(ap->html_body->file_path,ALT_MAX_FILE);
        if (html == NULL)
            return(-1);
        rc = alt_write_text_part(boundary,"text/html",
                                 part_charset(ap->html_body),html);
        free(html);
    }
    else if (ap->html_embed)
    {
        rc = alt_write_embed_html(boundary);
    }
    return(rc);
}

/* inline parts that belong to the HTML: -attach with Content-ID, -embed-image */
static int alt_has_related(void)
{
    Sll
        *l;
    Attachment
        *a;
    if (get_embed_image_attachment_list())
        return(1);
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && a->content_id && !a->alt_used)
            return(1);
    }
    return(0);
}

static int alt_write_related_parts(const char *boundary)
{
    Sll
        *l;
    Attachment
        *a;
    int
        rc;
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && a->content_id && !a->alt_used)
        {
            rc = send_attachment(a,boundary);
            RETURN_IF_NOT_ZERO(rc);
            a->alt_used = 1;
        }
    }
    for (l = get_embed_image_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a)
        {
            rc = send_attachment(a,boundary);
            RETURN_IF_NOT_ZERO(rc);
        }
    }
    return(0);
}

/* other parts (PDFs etc.) go into multipart/mixed */
static int alt_has_other(AltParts *ap)
{
    Sll
        *l;
    Attachment
        *a;
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && a != ap->html_attach && a->content_id == NULL)
            return(1);
    }
    for (l = get_oneline_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && a != ap->html_oneline)
            return(1);
    }
    return(0);
}

/* the parts that are not in multipart/alternative or related, then the end */
static int alt_write_other_parts(const char *boundary)
{
    Sll
        *l;
    Attachment
        *a;
    int
        rc;
    for (l = get_oneline_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && !a->alt_used)
        {
            rc = send_oneline_part(a,boundary);
            RETURN_IF_NOT_ZERO(rc);
        }
    }
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && !a->alt_used)
        {
            rc = send_attachment(a,boundary);
            if (rc != 0)
            {
                errorMsg("%s (%d) - failed to send attachment %s\n",
                         MFL,a->file_path);
                return(-1);
            }
            a->alt_used = 1;
        }
    }
    (void) snprintf(buf,bufsz,"\r\n--%s--\r\n",boundary);
    write_to_socket(buf);
    return(0);
}

static int send_mime_alternative(const char *boundary)
{
    AltParts
        ap;
    char
        alt_b[17],
        rel_b[17],
        *text;
    const char
        *text_cs = NULL,
        *b;
    int
        mixed,
        related,
        rc;

    rc = alt_find_html(&ap);
    RETURN_IF_NOT_ZERO(rc);

    text = alt_get_text(&ap,&text_cs);
    if (text == NULL)
        return(-1);

    mixed = alt_has_other(&ap);
    related = alt_has_related();
    showVerbose("-alt-text: text/plain from %s (charset %s), HTML: %s%s%s\n",
                strcmp(g_alt_text,"auto") == 0 ? "the HTML (auto)" : g_alt_text,
                text_cs ? text_cs : "none",
                ap.html_attach ? ap.html_attach->file_path :
                ap.html_body ? ap.html_body->file_path :
                ap.html_oneline ? "-M" : "-embed-image",
                related ? ", with multipart/related" : "",
                mixed ? ", inside multipart/mixed" : "");
    if (*g_content_type != '\0')
    {
        showVerbose("-content-type %s is ignored with -alt-text, the structure "
                    "is built automatically\n",g_content_type);
    }

    write_to_socket("MIME-Version: 1.0\r\n");
    memset(alt_b,0,sizeof(alt_b));
    memset(rel_b,0,sizeof(rel_b));
    mutilsGenerateMIMEBoundary(alt_b,sizeof(alt_b));
    mutilsGenerateMIMEBoundary(rel_b,sizeof(rel_b));

    if (mixed)
    {
        (void) snprintf(buf,bufsz,
                "Content-Type: multipart/mixed; boundary=\"%s\"\r\n\r\n"
                "This is a multi-part message in MIME format.\r\n",boundary);
        write_to_socket(buf);
        (void) snprintf(buf,bufsz,
                "\r\n--%s\r\nContent-Type: multipart/alternative; boundary=\"%s\"\r\n",
                boundary,alt_b);
        write_to_socket(buf);
    }
    else
    {
        (void) snprintf(buf,bufsz,
                "Content-Type: multipart/alternative; boundary=\"%s\"\r\n\r\n"
                "This is a multi-part message in MIME format.\r\n",alt_b);
        write_to_socket(buf);
    }

    /* 1. plain text */
    rc = alt_write_text_part(alt_b,"text/plain",text_cs,text);
    free(text);
    RETURN_IF_NOT_ZERO(rc);

    /* 2. HTML, with the inline images if needed */
    if (related)
    {
        (void) snprintf(buf,bufsz,
                "\r\n--%s\r\nContent-Type: multipart/related; boundary=\"%s\"\r\n",
                alt_b,rel_b);
        write_to_socket(buf);
        b = rel_b;
    }
    else
    {
        b = alt_b;
    }
    rc = alt_write_html(&ap,b);
    RETURN_IF_NOT_ZERO(rc);
    if (related)
    {
        rc = alt_write_related_parts(rel_b);
        RETURN_IF_NOT_ZERO(rc);
        (void) snprintf(buf,bufsz,"\r\n--%s--\r\n",rel_b);
        write_to_socket(buf);
    }
    (void) snprintf(buf,bufsz,"\r\n--%s--\r\n",alt_b);
    write_to_socket(buf);

    /* 3. the other parts */
    if (mixed)
        return(alt_write_other_parts(boundary));
    return(0);
}

/*
** [related] HTML with inline parts (-attach ... with -content-id),
** without -alt-text: the HTML and the inline parts go into
** multipart/related (inside multipart/mixed if there are other parts):
**
**   multipart/mixed                only if there are other parts
**     +- multipart/related
**     |    +- text/html            without file name
**     |    +- image (Content-ID) ...
**     +- other -attach / -M parts (PDF etc.)
**
** Before, the HTML and the images were parts of a flat multipart/mixed.
** Outlook does not show the images of such a mail when it is signed, and
** other mail programs (Apple Mail, webmail, mobile apps) show them as
** attachments. Used for signed and unsigned mails; an explicit
** -content-type keeps the old structure.
** (Markus Debus, CITRO Computer, created with the help of the AI
** assistant Claude (Anthropic))
*/
static int use_related(void)
{
    Sll
        *l;
    Attachment
        *a;
    int
        html = 0;
    if (*g_alt_text != '\0' ||
        get_msg_body_attachment_list() || get_embed_image_attachment_list() ||
        *g_content_type != '\0')
        return(0);
    for (l = get_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && is_html(a->mime_type) && a->content_id == NULL &&
            a->content_disposition &&
            mutilsStrncasecmp(a->content_disposition,"inline",6) == 0)
            html = 1;
    }
    for (l = get_oneline_attachment_list(); l; l = l->next)
    {
        a = (Attachment *) l->data;
        if (a && is_html(a->mime_type))
            html = 1;
    }
    return(html && alt_has_related());
}

static int send_mime_related(const char *boundary)
{
    AltParts
        ap;
    char
        rel_b[17];
    int
        mixed,
        rc;

    rc = alt_find_html(&ap);
    RETURN_IF_NOT_ZERO(rc);
    mixed = alt_has_other(&ap);
    showVerbose("HTML %s with multipart/related%s\n",
                ap.html_attach ? ap.html_attach->file_path : "-M",
                mixed ? ", inside multipart/mixed" : "");

    write_to_socket("MIME-Version: 1.0\r\n");
    memset(rel_b,0,sizeof(rel_b));
    mutilsGenerateMIMEBoundary(rel_b,sizeof(rel_b));
    if (mixed)
    {
        (void) snprintf(buf,bufsz,
                "Content-Type: multipart/mixed; boundary=\"%s\"\r\n\r\n"
                "This is a multi-part message in MIME format.\r\n",boundary);
        write_to_socket(buf);
        (void) snprintf(buf,bufsz,
                "\r\n--%s\r\nContent-Type: multipart/related; type=\"text/html\";"
                " boundary=\"%s\"\r\n",boundary,rel_b);
        write_to_socket(buf);
    }
    else
    {
        (void) snprintf(buf,bufsz,
                "Content-Type: multipart/related; type=\"text/html\";"
                " boundary=\"%s\"\r\n\r\n"
                "This is a multi-part message in MIME format.\r\n",rel_b);
        write_to_socket(buf);
    }
    rc = alt_write_html(&ap,rel_b);
    RETURN_IF_NOT_ZERO(rc);
    rc = alt_write_related_parts(rel_b);
    RETURN_IF_NOT_ZERO(rc);
    (void) snprintf(buf,bufsz,"\r\n--%s--\r\n",rel_b);
    write_to_socket(buf);
    if (mixed)
        return(alt_write_other_parts(boundary));
    return(0);
}

/* SMTP: mail */
static int smtpMail(int sfd,char *to,char *cc,char *bcc,char *from,char *rrr,char *rt,
                    char *subject,char *attach_file,char *msg_body_file,
                    char *the_msg,int is_mime,int add_dateh)
{
    char
        *os="Unix",
        boundary[17],
        related[17],
        alternative[17],
        mbuf[3200]; /* lines are read in chunks of <= 1021 bytes; room for
                       UTF-8 conversion of console input (<= 3x) + CRLF */

    int
        newline_before;

    char
        *stdin_text = NULL;     /* [smime] text from stdin when signing */
    size_t
        stdin_len = 0;

    Sll
        *oneline_attachment_list,
        *attachment_list,
        *embed_image_list;

#ifdef WINNT
    os="Windows";
#else
    os="Unix";
#endif /* WINNT */

    memset(boundary, 0, sizeof(boundary));
    memset(related, 0, sizeof(related));
    memset(alternative, 0, sizeof(alternative));

    attachment_list=get_attachment_list();
    embed_image_list = get_embed_image_attachment_list();
    oneline_attachment_list = get_oneline_attachment_list();
    if (attachment_list || embed_image_list || oneline_attachment_list)
    {
        is_mime=1;
    }

    if (subject)
    {
        /* RFC 2047: umlauts etc. must be encoded in headers */
        char
            *enc_subject = rfc2047_encode(subject,1);
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"Subject: %s\r\n",
                        enc_subject ? enc_subject : subject);
        if (enc_subject)
            free(enc_subject);

        msock_puts(buf);

        showVerbose("%s",buf);
    }

    /* headers */
    if (from)
    {
        memset(buf,0,sizeof(buf));
        if (*g_from_name != '\0')
        {
            /* Name in From: */

            char
                *enc_name = encode_display_name(g_from_name);
            memset(buf,0,sizeof(buf));
            (void) snprintf(buf,sizeof(buf)-1,"From: %s <%s>\r\n",
                            enc_name ? enc_name : g_from_name,from);
            if (enc_name)
                free(enc_name);
        }
        else
        {
            (void) snprintf(buf,sizeof(buf)-1,"From: %s\r\n",from);
        }
        msock_puts(buf);

        showVerbose("%s",buf);
    }

    if (add_dateh)
    {
        /* add Date: header */
        char
            datebuf[65];

        memset(datebuf,0,sizeof(datebuf));
        if (rfc822_date(time(NULL),datebuf,sizeof(datebuf)-1) == 0)
        {
            memset(buf,0,sizeof(buf));
            (void) snprintf(buf,sizeof(buf)-1,"Date: %s\r\n",datebuf);
            msock_puts(buf);

            showVerbose("%s",buf);
        }
    }
    
    /*
    ** Message-ID: missing before, which many spam filters penalize.
    ** Not added if the caller supplies one with -H.
    */
    {
        Sll
            *hl;
        int
            have_msgid = 0;
        char
            msgid[512];
        for (hl = get_custom_header_list(); hl; hl = hl->next)
        {
            if (hl->data &&
                mutilsStrncasecmp((char *) hl->data,"Message-ID:",11) == 0)
                have_msgid = 1;
        }
        if (!have_msgid &&
            make_message_id(msgid,sizeof(msgid),from,s_helo_domain) == 0)
        {
            (void) snprintf(buf,sizeof(buf)-1,"Message-ID: %s\r\n",msgid);
            msock_puts(buf);
            showVerbose("%s",buf);
        }
    }

    if (to)
    {
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"To: %s\r\n",to);
        msock_puts(buf);

        showVerbose("%s",buf);

    }

    if (cc)
    {
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"Cc: %s\r\n",cc);
        msock_puts(buf);
        showVerbose("%s",buf);
    }

    /*
    if (bcc)
    {
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"Bcc: %s\r\n",bcc);
        msock_puts(buf);

        showVerbose("%s",buf);
    }
    */

    if (rt != NULL)
    {
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"Reply-To: %s\r\n",rt);
        msock_puts(buf);
        showVerbose("%s",buf);

    }
    if (rrr != NULL)
    {
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"Disposition-Notification-To: %s\r\n",rrr);
        msock_puts(buf);
        showVerbose("%s",buf);
    }

    /* add custom headers if any. No verification is done */
    {
        Sll 
            *l,
            *custom_header_list;
        custom_header_list = get_custom_header_list();
        if (custom_header_list)
        {
            for (l = custom_header_list; l; l = l->next)
            {
                if (l->data)
                {
                    /* RFC 2047: encode the value if it has umlauts etc. */
                    char
                        *h = (char *) l->data,
                        *colon = strchr(h,':'),
                        *v,
                        *enc = NULL;
                    if (colon != NULL)
                    {
                        v = colon + 1;
                        while (*v == ' ' || *v == '\t')
                            v++;
                        if (header_needs_encoding(v))
                            enc = rfc2047_encode(v,1);
                    }
                    if (enc != NULL)
                    {
                        (void) snprintf(buf,sizeof(buf)-1,"%.*s: %s\r\n",
                                        (int) (colon - h),h,enc);
                        free(enc);
                    }
                    else
                    {
                        (void) snprintf(buf,sizeof(buf)-1,"%s\r\n",h);
                    }
                    msock_puts(buf);
                    showVerbose("%s",buf);
                }
            }
        }
    }


    memset(buf,0,sizeof(buf));
    (void) snprintf(buf,sizeof(buf)-1,"X-Mailer: %s (%s)\r\n",MAILSEND_VERSION + 5,os); /* [ccmailsend] without "@(#) " */
    msock_puts(buf);
    showVerbose("%s",buf);

    memset(buf,0,sizeof(buf));
    (void) snprintf(buf,sizeof(buf)-1,"X-Copyright: %s\r\n",NO_SPAM_STATEMENT);
    msock_puts(buf);
    showVerbose("%s",buf);

    /*
    ** [smime] signing: from here on the MIME entity is collected in memory
    ** (msock capture) and sent signed at "done:"; the headers above stay
    ** outside of the signature
    */
    if (MS_SMIME_ACTIVE)
    {
        smime_fix_encodings();
        msock_capture_start();
    }

    if (is_mime)
    {
        int
            rc;
        srand(time(NULL));
        memset(boundary,0,sizeof(boundary));
        mutilsGenerateMIMEBoundary(boundary,sizeof(boundary));

        /* HTML with plain text alternative */
        if (*g_alt_text != '\0')
        {
            rc = send_mime_alternative(boundary);
            RETURN_IF_NOT_ZERO(rc);
            goto done;
        }

        /* [related] HTML with inline images: multipart/related */
        if (use_related())
        {
            rc = send_mime_related(boundary);
            RETURN_IF_NOT_ZERO(rc);
            goto done;
        }

        /* if msg body file is specified, include and return */
        if (msg_body_file)
        {
            /* [smime] continue at "done:" (was: return) */
            rc = include_msg_body();
            RETURN_IF_NOT_ZERO(rc);
            goto done;
        }

        rc = print_content_type_header(boundary);
        RETURN_IF_NOT_ZERO(rc);

        rc = process_oneline_messages(boundary);
        RETURN_IF_NOT_ZERO(rc);

        rc = process_embeded_images(boundary);
        RETURN_IF_NOT_ZERO(rc);

        rc = process_attachments(boundary);
        RETURN_IF_NOT_ZERO(rc);

        /*
        ** if there were other kind of MIME types but no attachments,
        ** we have to print the last boundary 
        */
        print_end_boundary(boundary);

        /* handle MIME attachments ends */
        goto done;
    } /* is_mime */

    /* mail body */
    if (attach_file == NULL && the_msg == NULL) /* read from stdin */
    {

        /* if stdin is a terminal, print the instruction */
        if (isInConsole(_fileno(stdin)))
        {
            (void) printf("=========================================================================\n");
            (void) printf("Type . in a new line and press Enter to end the message, CTRL+C to abort\n");
            (void) printf("=========================================================================\n");
        }

#ifdef WINNT
        SetConsoleCtrlHandler(CntrlHandler,TRUE);
#endif /* WINNT */

        newline_before=1;
        if (MS_SMIME_ACTIVE)
        {
            /*
            ** [smime] signing: the text becomes a MIME text/plain part in
            ** quoted-printable, collected in stdin_text
            */
            msock_puts("MIME-Version: 1.0\r\n");
            (void) snprintf(buf,sizeof(buf)-1,
                    "Content-Type: text/plain; charset=%s\r\n"
                    "Content-Transfer-Encoding: quoted-printable\r\n\r\n",
                    *g_charset ? g_charset : "utf-8");
            msock_puts(buf);
        }
        else
        {
        msock_puts("\r\n"); /* RFC822 sec 3.1 */
        }
        showVerbose("\r\n");
        /*
        ** Read at most 1021 chars per chunk (as before), so that there is
        ** always room for the UTF-8 conversion, the appended "\r\n" and the
        ** terminating NUL (the old code overflowed mbuf by one byte for
        ** lines >= 1022 chars).
        */
        while ((break_out == 0) && fgets(mbuf,1022,stdin))
        {
            int
                len,
                had_newline;

            len=strlen(mbuf);
            had_newline=(len > 0 && mbuf[len-1] == '\n');
            if (had_newline)
            {
                mbuf[--len]='\0';
                if (len > 0 && mbuf[len-1] == '\r')
                    mbuf[--len]='\0';
            }

            /* a line consisting of a single '.' ends the input */
            if (newline_before && strcmp(mbuf,".") == 0)
            {
                break;
            }
#ifdef WINNT
            /* typed at the console: console code page -> UTF-8 */
            (void) console_input_to_utf8(mbuf,sizeof(mbuf) - 3);
#endif /* WINNT */

            /* vinicio qmail fix: always terminate with CRLF */
            (void) strcat(mbuf,"\r\n");
            if (MS_SMIME_ACTIVE)
            {
                /* [smime] collect, encoded at the end */
                size_t
                    ml = strlen(mbuf);
                char
                    *nt = (char *) realloc(stdin_text,stdin_len + ml + 1);
                if (nt == NULL)
                {
                    errorMsg("Out of memory reading the message");
                    free(stdin_text);
                    return(-1);
                }
                stdin_text = nt;
                memcpy(stdin_text + stdin_len,mbuf,ml + 1);
                stdin_len += ml;
            }
            else if (msock_puts(mbuf) < 0)
            {
                errorMsg("Could not write message body to server");
                set_exit_code(MS_EXIT_CONNLOST);
                return(-1);
            }
            showVerbose("[C] %s",mbuf);

            newline_before=had_newline;
            if (break_out == 1)
            {
                log_stderr(" Breaking out\n");
                /* [smime] an incomplete text is not signed and sent */
                return (MS_SMIME_ACTIVE ? -1 : 0);
            }
        }
        if (MS_SMIME_ACTIVE)
        {
            /* [smime] stdin text in quoted-printable */
            char
                *qp = qp_encode(stdin_text ? stdin_text : "",stdin_len,NULL);
            free(stdin_text);
            stdin_text = NULL;
            if (qp == NULL)
                return(-1);
            msock_puts(qp);
            free(qp);
        }
    }
done:
    free(stdin_text);
    if (MS_SMIME_ACTIVE)
    {
        /* [smime] sign the collected MIME entity and send it */
        size_t
            dlen = 0;
        char
            *data = msock_capture_end(&dlen);
        int
            src;
        if (data == NULL)
        {
            errorMsg("S/MIME: out of memory collecting the message");
            set_exit_code(MS_EXIT_SMIME_SIGN);
            return(-1);
        }
        src = smime_write_signed(data,dlen);
        free(data);
        return(src);
    }

    return (0);
}

/* greeting can be multi line */
static int read_greetings(void)
{
    int
        lcnt=0,
        rc=(-1);

    rc=read_smtp_line();
    if (rc < 0)
        goto cleanup;

    s_esmtp=g_esmtp; /* if forced with -ehlo */

    if (smtp_code != 220)
    {
        read_smtp_multi_lines();
        errorMsg("Expected smtp code 220, got %d\n",smtp_code);
        set_exit_code(MS_EXIT_REJECTED);
        rc=(-1);
        goto cleanup;
    }
    if (mutilsStristr(smtp_line,"ESMTP"))
    {
        s_esmtp=1;
    }
    /* greeting can be multi-line */
    if (smtp_sep == A_DASH)
    {
        for (;;)
        {
            rc=read_smtp_line();
            if (rc < 0)
                break;
            lcnt++;
            if (lcnt >= 100)
            {
                errorMsg("Too many greeting lines\n");
                rc=(-1);
                goto cleanup;
            }
            if (mutilsStristr(smtp_line,"ESMTP"))
            {
                s_esmtp=1;
            }
            if (smtp_sep != A_DASH)
                break;
        }
    }
cleanup:
    smtp_sep = A_SPACE;
    return(rc);
}

/* SMTP over TLS from the first byte (-ssl, usually port 465) */
static int turn_on_raw_ssl(SOCKET sfd,const char *host)
{
    return(tls_handshake(sfd,host));
}

/* It's stupid, I need to change all the args to a struct, one of those 
 * days! I'll do it
 */

/* returns 0 on success, -1 on failure */
int send_the_mail(char *from,char *to,char *cc,char *bcc,char *sub,
             char *smtp_server,int smtp_port,char *helo_domain,
             char *attach_file,char *txt_msg_file,char *the_msg,int is_mime,char *rrr,char *rt,
             int add_dateh,char* return_path_addr)
{
    SOCKET
        sfd;

    TheMail
        *mail;


    Sll
        *al;

    int
        rc=(-1);

    char
        *mech=NULL,
        *auth=NULL;

    /*
    unsigned char
		*b64=NULL;
    */
    char
        *b64 = NULL;

    int
        authenticated=0;
 
    /*
    (void) fprintf(stderr,"From: %s\n",from);
    (void) fprintf(stderr,"To: %s\n",to);
    (void) fprintf(stderr,"Cc: %s\n",cc);
    (void) fprintf(stderr,"Cc: %s\n",bcc);
    (void) fprintf(stderr,"Sub: %s\n",sub);
    (void) fprintf(stderr,"smtp: %s\n",smtp_server);
    (void) fprintf(stderr,"smtp port: %d\n",smtp_port);
    (void) fprintf(stderr,"domain: %s\n",helo_domain);
    (void) fprintf(stderr,"attach file: %s\n",attach_file);
    (void) fprintf(stderr,"txt_msg_file: %s\n",txt_msg_file);
    (void) fprintf(stderr,"the_msg: %s\n",the_msg);
    (void) fprintf(stderr,"is_mime: %d\n",is_mime);
    */

    al=getAddressList();

    if (al == (Sll *) NULL)
    {
        errorMsg("No To address/es specified");
        return (-1);
    }

    if (from == (char *) NULL)
    {
        errorMsg("No From address specified");
        return (-1);
    }

    if (smtp_server == (char *) NULL)
        smtp_server="127.0.0.1";

    if (smtp_port == -1)
        smtp_port=MAILSEND_SMTP_PORT;

    if (sub == (char *) NULL)
        sub=MAILSEND_DEF_SUB;

    if (helo_domain == (char *) NULL)
    {
        errorMsg("No domain specified");
        return (-1);
    }
    s_helo_domain = helo_domain; /* for the Message-ID */

    mail=newTheMail();
    if (mail == (TheMail *) NULL)
    {
        errorMsg("Error: malloc failed in createTheMail()\n");
        return (-1);
    }

    showVerbose("Connecting to %s:%d\n",smtp_server,smtp_port);
    /* open the network connection */
    sfd=smtpConnect(smtp_server,smtp_port);
    if (sfd == INVALID_SOCKET)
    {
        rc=(-1);
        goto cleanup;
    }

    if (g_do_ssl) /* smtp.gmail:465 supports it for example */
    {
        /* abort if the TLS handshake fails (was ignored) */
        rc=turn_on_raw_ssl(sfd,smtp_server);
        if (rc != 0)
        {
            errorMsg("Could not establish TLS connection (-ssl), aborting");
            set_exit_code(MS_EXIT_TLS);
            rc=(-1);
            goto cleanup;
        }
    }

    /* read greeting */
    rc=read_greetings();
    if (rc < 0)
        goto cleanup;

    /* STARTTLS is only announced in the EHLO response */
    if (g_do_starttls)
        s_esmtp=1;

    /* say HELO/EHLO */
    /* result is checked now (was ignored) */
    rc=say_helo(helo_domain);
    /*
    ** fall back to HELO only if the server answered with an error
    ** code; after a timeout/lost connection (smtp_code -1) it is pointless
    */
    if (rc != 0 && s_esmtp && !g_do_starttls && smtp_code >= 500)
    {
        /* very old servers do not know EHLO: try HELO (RFC 5321 3.2) */
        showVerbose("EHLO failed, trying HELO\n");
        s_esmtp=0;
        rc=say_helo(helo_domain);
    }
    if (rc != 0)
    {
        if (smtp_code < 0)  /* no reply: not a rejection */
            errorMsg("No reply to %s", s_esmtp ? "EHLO" : "HELO");
        else
            errorMsg("%s rejected by server: '%d %s'",
                     s_esmtp ? "EHLO" : "HELO",smtp_code,smtp_line);
        set_exit_code(MS_EXIT_REJECTED);
        rc=(-1);
        goto cleanup;
    }

    /*
    ** -starttls is mandatory: if the server does not offer STARTTLS or the
    ** TLS handshake fails, we must NOT continue unencrypted, otherwise the
    ** credentials would be sent in clear text (downgrade attack).
    */
    if (g_do_starttls)
    {
        if (check_server_cap("STARTTLS") == NULL &&
            check_server_cap("TLS") == NULL)
        {
            errorMsg("Server does not offer STARTTLS. Refusing to continue "
                     "unencrypted (-starttls was requested)");
            set_exit_code(MS_EXIT_TLS);
            rc=(-1);
            goto cleanup;
        }
        rc=smtp_start_tls(sfd,smtp_server);
        if (rc != 0)
        {
            errorMsg("STARTTLS failed. Refusing to continue unencrypted");
            set_exit_code(MS_EXIT_TLS);
            rc=(-1);
            goto cleanup;
        }
        /* send EHLO again over the encrypted connection (RFC 3207) */
        rc=say_helo(helo_domain);
        if (rc != 0)
        {
            errorMsg("EHLO after STARTTLS failed");
            set_exit_code(MS_EXIT_REJECTED);
            rc=(-1);
            goto cleanup;
        }
    }

    if (g_do_auth || g_auth_cram_md5 || g_auth_login || g_auth_plain)
    {
        auth=check_server_cap("AUTH");
        if (!auth)
        {
            /*
            ** Authentication was requested but is not possible. Sending
            ** unauthenticated anyway (as before) hides the problem.
            */
            errorMsg("Authentication requested, but the server does not "
                     "offer AUTH%s",
                     (g_do_ssl || g_do_starttls) ? "" :
                     " (many servers offer AUTH only after -starttls)");
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }
    }
    if (!auth)
        goto MailFrom;
    /*
    (void) fprintf(stderr,"auth=%s\n",auth);
    (void) fprintf(stderr," g_auth_cram_md5=%d; g_auth_login=%d; g_auth_plain=%d\n", g_auth_cram_md5, g_auth_login, g_auth_plain);
    */

    /*
    if (auth && g_do_auth)
    {
        g_auth_cram_md5=1;
        g_auth_login=1;
        g_auth_plain=1;
    }
    */
    /* Try CRAM-MD5 first */
    mech="CRAM-MD5";
    if (g_auth_cram_md5 && check_server_cap(mech))
    {
        char
            *cmd5 = NULL;

        CHECK_USERNAME(mech);
        CHECK_USERPASS(mech);

#ifndef HAVE_OPENSSL
        errorMsg("Must be compiled with OpenSSL in order to get CRAM-MD5 support\n");
        goto cleanup;
#endif /* !HAVE_OPENSSL */
        showVerbose("Using AUTH %s\n",mech);
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"AUTH %s\r\n",mech);
        showVerbose("[C] %s",buf);
        msock_puts(buf);

        (void) read_smtp_reply();
        if (smtp_code != 334)
        {
            errorMsg("AUTH CRAM-MD5 failed: '%d %s'",
                    smtp_code,
                    smtp_line);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }
        cmd5 = encode_cram_md5(smtp_line,g_username,g_userpass);
        if (cmd5 == NULL)
        {
            errorMsg("Could not encode CRAM-MD5");
            set_exit_code(MS_EXIT_AUTH);
            rc = (-1);
            goto cleanup;
        }
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"%s\r\n",cmd5);
        showVerbose("[C] <CRAM-MD5 response hidden>\r\n"); /* no credentials in logs */
        msock_puts(buf);
        free(cmd5);
        cmd5 = NULL;
        (void) read_smtp_reply();
        if (smtp_code != 235)
        {
            errorMsg("AUTH CRAM-MD5 failed: '%d %s'",
                    smtp_code,
                    smtp_line);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }

        showVerbose("%s Authentication succeeded\n",mech);
        authenticated++;
    }
    else
    {
        if (g_auth_cram_md5)
            showVerbose("Server does not support AUTH CRAM-MD5\n");
    }
    if (authenticated)
        goto MailFrom;

    mech="LOGIN";
    if (g_auth_login && check_server_cap(mech))
    {
        CHECK_USERNAME(mech);
        CHECK_USERPASS(mech);

        showVerbose("Using AUTH %s\n",mech);
        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"AUTH %s\r\n",mech);
        showVerbose("[C] %s",buf);
        msock_puts(buf);

        (void) read_smtp_reply();
        if (smtp_code != 334)
        {
            errorMsg("AUTH LOGIN failed: '%d %s'",
                    smtp_code,
                    smtp_line);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }
        /*
        b64=mutils_encode_base64(g_username,strlen(g_username),&b64len);
        b64[b64len-2]='\0';
        */
        b64=mutils_encode_base64_noformat(g_username,strlen(g_username));
        if (b64 == NULL)
        {
            errorMsg("Could not base64 encode user: %s",g_username);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }

        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"%s\r\n",b64);
        free(b64);
        b64 = NULL;
        showVerbose("[C] <credentials hidden>\r\n"); /* no credentials in logs */
        msock_puts(buf);
        (void) read_smtp_reply();
        if (smtp_code != 334)
        {
            errorMsg("AUTH LOGIN failed: '%d %s'",
                    smtp_code,
                    smtp_line);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }

        /*
        b64=mutils_encode_base64(g_userpass,strlen(g_userpass),&b64len);
        b64[b64len-2]='\0';
        */
        b64=mutils_encode_base64_noformat(g_userpass,strlen(g_userpass));
        if (b64 == NULL)
        {
            errorMsg("Could not base64 encode passworf of user: %s",g_username);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }

        memset(buf,0,sizeof(buf));
        (void) snprintf(buf,sizeof(buf)-1,"%s\r\n",b64);
        free(b64);
        b64 = NULL;
        showVerbose("[C] <credentials hidden>\r\n"); /* no credentials in logs */
        msock_puts(buf);

        (void) read_smtp_reply();
        if (smtp_code != 235)
        {
            errorMsg("AUTH LOGIN failed: '%d %s'",
                    smtp_code,
                    smtp_line);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }
        authenticated++;
    }
    else
    {
        if (g_auth_login)
            showVerbose("Server does not support AUTH LOGIN\n");
    }


    if (authenticated)
        goto MailFrom;

    mech="PLAIN";
    if (g_auth_plain && check_server_cap(mech))
    {
        int
            len,
            ulen,
            plen;

        unsigned char
            *b64=NULL;

        CHECK_USERNAME(mech);
        CHECK_USERPASS(mech);

        showVerbose("Using AUTH %s\n",mech);
        memset(buf,0,sizeof(buf));
        /*
        ** authzid\0authid\0pass
        ** authzid can be skipped if both are the same
        */

        ulen=strlen(g_username);
        memcpy(buf + 1,g_username,ulen);
        plen=strlen(g_userpass);

        memcpy(buf + ulen + 2,g_userpass,plen);
        len=ulen + plen + 2;
#if 0
        b64=mutils_encode_base64(buf,len,&b64len);
        /* mutils_encode_base64 adds CRLF */
        b64[b64len-2]='\0';
#endif
        b64=mutils_encode_base64_noformat(buf,len);
        if (b64 == NULL)
        {
            errorMsg("Could not base64 for AUTH-PLAIN for user: %s",g_username);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }

        (void) snprintf(buf,sizeof(buf)-1,"AUTH PLAIN %s\r\n",(char *) b64);
        free(b64);
        b64 = NULL;

        showVerbose("[C] AUTH PLAIN <credentials hidden>\r\n"); /* no credentials in logs */
        msock_puts(buf);

        (void) read_smtp_reply();
        if (smtp_code != 235)
        {
            errorMsg("AUTH PLAIN failed: '%d %s'",
                    smtp_code,
                    smtp_line);
            set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
            goto cleanup;
        }
        showVerbose("PLAIN Authentication succeeded\n");
        authenticated++;
    }
    else
    {
        if (g_auth_plain)
            showVerbose("Server does not support AUTH PLAIN\n");
    }

    if (authenticated)
        goto MailFrom;

    /*
    ** No mechanism worked. Before, with -q the mail was sent without
    ** authentication; now this is always an error.
    */
    if (!g_quiet)
    {
        if (!g_auth_cram_md5 && check_server_cap("CRAM-MD5"))
            log_stderr(" * Server supports AUTH CRAM-MD5.\n");
        if (!g_auth_login && check_server_cap("LOGIN"))
            log_stderr(" * Server supports AUTH LOGIN.\n");
        if (!g_auth_plain && check_server_cap("PLAIN"))
            log_stderr(" * Server supports AUTH PLAIN.\n");
    }
    errorMsg("No usable authentication mechanism. Use -auth or specify "
             "a mechanism that the server supports");
    set_exit_code(MS_EXIT_AUTH);
            rc=(-1);
    goto cleanup;

MailFrom:
    if (return_path_addr)
        rc=smtp_MAIL_FROM(return_path_addr);
    else
        rc=smtp_MAIL_FROM(from);
    if (rc != 0)
        goto cleanup;

    rc=smtp_RCPT_TO();
    if (rc != 0)
        goto cleanup;

    rc=smtp_DATA();
    if (rc != 0)
        goto cleanup;

    rc=smtpMail(sfd,to,cc,bcc,from,rrr,rt,sub,attach_file,txt_msg_file,the_msg,is_mime,add_dateh);
    if (msock_capture_active())
    {
        /* [smime] error while collecting the message: drop it */
        free(msock_capture_end(NULL));
    }
    if (rc != 0)
        goto cleanup;

    /* a broken connection was reported as success before */
    if (msock_write_failed())
    {
        errorMsg("Connection to the server failed while sending the mail");
        set_exit_code(MS_EXIT_CONNLOST);
        rc=(-1);
        goto cleanup;
    }

    rc=smtpEom(sfd);
    if (rc != 0 || msock_write_failed())
    {
        if (msock_write_failed())
            set_exit_code(MS_EXIT_CONNLOST);
        rc=(-1);
        goto cleanup;
    }
    smtp_QUIT();

cleanup:
    return (rc);
}

/*
** print info about SMTP server on stdout
** return 0 on success -1 on error
*/
int show_smtp_info(char *smtp_server,int port,char *domain)
{
    int
        fd,
        rc = (-1);

    g_verbose=1;
    print_info("Connecting to SMTP server: %s at Port: %d\n",smtp_server,port);
    print_info("Connection timeout: %d secs\n",g_connect_timeout);
    /* connect */
    fd=smtpConnect(smtp_server,port);
    if (fd == INVALID_SOCKET)
    {
        rc = (-1);
        goto ExitProcessing;
    }

    if (g_do_ssl)
    {
        rc=tls_handshake(fd,smtp_server); /* verified TLS, SNI */
        if (rc != 0)
            goto ExitProcessing;
    }

    /* read greeting */
    rc=read_greetings();
    if (rc < 0)
    {
        errorMsg("Could not read greetings\n");
        goto ExitProcessing;
    }

    /* say HELO/EHLO */
    say_helo(domain);

    /* check if server supports STARTTLS */
    if (check_server_cap("STARTTLS") ||
        check_server_cap("TLS"))
    {
        rc=smtp_start_tls(fd,smtp_server); /* host name for verification */
        if (rc == 0)
            say_helo(domain);
        else
            goto ExitProcessing;
    }
    smtp_QUIT();
    smtpDisconnect();

ExitProcessing:
    return (rc);
}

