/* a quick port of my libmsock routine to MS NT */
/* muquit@Aug-20-2005  Mar 01  Eastern Standard Time 2001 */

#include "msock.h"
#include <stdlib.h> /* [smime] realloc() for the capture buffer */
#include <stdarg.h> /* for msock_msg() */

#ifdef HAVE_OPENSSL
static SSL      *s_ssl=NULL;
#endif /* HAVE_OPENSSL */

static SOCKET   s_sock;
static int      ssl_status=0;
static FILE     *s_logfp = NULL;

#ifdef WINNT
#undef UNICODE
#endif /* WINNT */

static int debug = 0;

/*
** all messages of this library go through msock_msg(). The
** application can install a function (msock_set_msg_func) that writes
** them to its log file as well; before, errors went either to the log
** file (without fflush) or to stderr, diagnostics only to stderr.
*/
static void (*s_msg_func)(int level,const char *msg) = NULL;

void msock_set_msg_func(void (*fn)(int level,const char *msg))
{
    s_msg_func = fn;
}

/*
** why the last clientSocket() call failed (MSOCK_CONNECT_*),
** so that the application can report the reason clearly (exit code 2).
*/
static int s_connect_failure = MSOCK_CONNECT_OK;
static char s_connect_detail[256] = "";

int msock_connect_failure(void)
{
    return(s_connect_failure);
}

/* NEW: system error text for MSOCK_CONNECT_OTHER (else empty) */
const char *msock_connect_failure_detail(void)
{
    return(s_connect_detail);
}

/* NEW: error text for a socket error code */
static void msock_error_text(int err,char *buf,size_t bufsize)
{
#ifdef WINNT
    DWORD
        n;
    n = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                       NULL,(DWORD) err,
                       MAKELANGID(LANG_NEUTRAL,SUBLANG_DEFAULT),
                       buf,(DWORD) bufsize,NULL);
    if (n == 0)
        (void) snprintf(buf,bufsize,"error %d",err);
    while (n > 0 && (buf[n-1] == '\r' || buf[n-1] == '\n' || buf[n-1] == ' ' ||
                     buf[n-1] == '.'))
        buf[--n] = '\0';
#else
    (void) snprintf(buf,bufsize,"%s",strerror(err));
#endif /* WINNT */
}

static void msock_msg(int level,const char *fmt,...)
{
    char
        mbuf[2048];
    va_list
        ap;

    va_start(ap,fmt);
    (void) vsnprintf(mbuf,sizeof(mbuf),fmt,ap);
    va_end(ap);
    if (s_msg_func != NULL)
    {
        s_msg_func(level,mbuf);
    }
    else
    {
        (void) fputs(mbuf,stderr);
        (void) fflush(stderr);
    }
}

void msock_set_logfp(FILE *logfp)
{
    if (logfp != NULL)
    {
        s_logfp = logfp;
    }
    else
    {
        s_logfp = stderr;
    }
}
void msock_set_debug(int d)
{
    debug = d;
}

void msock_set_socket(SOCKET sfd)
{
    s_sock=sfd;
}

SOCKET msock_get_socket(void)
{
    return(s_sock);
}

void msock_turn_ssl_on(void)
{
    ssl_status=1;
}
void msock_turn_ssl_off(void)
{
    ssl_status=0;
}
int msock_is_ssl_on(void)
{
    return(ssl_status);
}

#ifdef HAVE_OPENSSL
void msock_set_ssl(SSL *ssl)
{
    s_ssl=ssl;
}
SSL *msock_get_ssl(void)
{
    return(s_ssl);
}
#endif /* HAVE_OPENSSL */

struct in_addr *atoAddr(char *address)
{
    struct hostent
        *host;

    static struct in_addr
        saddr;

    saddr.s_addr=inet_addr(address);
    if (saddr.s_addr != -1)
        return (&saddr);

    host=gethostbyname(address);
    if (host != (struct hostent *) NULL)
        return ((struct in_addr *) *host->h_addr_list);

    return ((struct in_addr *) NULL);
}


#ifdef WINNT
void msock_print_winsock_error(void)
{
    int
        error_code = WSAGetLastError();

    LPSTR
        error_string = NULL;

    if (s_logfp == NULL)
    {
        s_logfp = stderr;
    }

    FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                  FORMAT_MESSAGE_FROM_SYSTEM,
                  NULL,
                  error_code,
                  0,
                  (LPSTR) &error_string,
                  0,
                  0);
    if (error_string != NULL)
    {
        /* FormatMessage() ends the text with CR LF */
        size_t
            len = strlen(error_string);
        while (len > 0 && (error_string[len-1] == '\r' || error_string[len-1] == '\n'))
            error_string[--len] = '\0';
    }
    msock_msg(MSOCK_MSG_ERROR,"Winsock error[%d]: %s\n",
            error_code,
            error_string ? error_string : "");
    LocalFree(error_string);
    return;
}


/* returns 0 on success -1 on failure */
int initWinSock(void)
{
    WORD
        version_requested;

    WSADATA
        wsa_data;

    int
        err;

    version_requested=MAKEWORD(2,2);
    err=WSAStartup(version_requested,&wsa_data);
    if (err != 0)
    {
        msock_print_error();
        return(-1);
    }

    return(0);
}

/*
** Adapted from libevent2
*/
int msock_get_errno(SOCKET sock_fd)
{
    int
        optval,
        optvallen = sizeof(optval);

    int err = WSAGetLastError();
    if (err == WSAEWOULDBLOCK && sock_fd >= 0)
    {
        if (getsockopt(sock_fd, SOL_SOCKET, SO_ERROR, (void*)&optval,
                       &optvallen))
            return err;
        if (optval)
            return optval;
    }
    return err;
}
#endif /* WINNT */

void msock_print_error(void)
{
    if (s_logfp == NULL)
    {
        s_logfp = stderr;
    }
#ifdef WINNT
    msock_print_winsock_error();
#else
    msock_msg(MSOCK_MSG_ERROR,"Socket Error: [%d]: %s\n",
            errno,
            strerror(errno));
#endif /* WINNT */
}

#ifdef HAVE_GETADDRINFO
void msock_print_ipaddr(struct addrinfo *res)
{
#ifdef WINNT
    INT
        iRetval;
    struct sockaddr_in
        *sockaddr_ipv4;
    LPSOCKADDR
        sockaddr_ip;
    char
        ipstringbuffer[46];
    DWORD
        ipbufferlength = 46;
#else
    struct sockaddr
        *sa;
    char
        buf[1024];
#endif /* WINNT */

    if (res == NULL) return;
    if (debug == 0) return;

#ifdef WINNT
    /*
    ** Ref: http://msdn.microsoft.com/en-us/library/windows/desktop/ms738520%28v=vs.85%29.aspx
    */
    sockaddr_ip = (LPSOCKADDR) res->ai_addr;
    ipbufferlength = 46;
    iRetval = WSAAddressToString(sockaddr_ip, (DWORD) res->ai_addrlen, NULL, 
            ipstringbuffer, &ipbufferlength );
    if (iRetval)
    {
        msock_msg(MSOCK_MSG_DEBUG," WSAAddressToString failed with %u\n",
                WSAGetLastError() );
    }
    else
    {
        if (debug)
        {
            msock_msg(MSOCK_MSG_DEBUG," IP address: %s\n",ipstringbuffer);
        }
    }
#else
    sa = (struct sockaddr *) res->ai_addr;
    switch (sa->sa_family)
    {
        case AF_INET:
        {
            inet_ntop(AF_INET, &(((struct sockaddr_in *)sa)->sin_addr),
                    buf,sizeof(buf) - 1);
            if (debug)
            {
                msock_msg(MSOCK_MSG_DEBUG," IPv4 address: %s\n",buf);
            }
            break;
        }
        case AF_INET6:
        {
            inet_ntop(AF_INET6, &(((struct sockaddr_in6 *)sa)->sin6_addr),
                    buf,sizeof(buf) - 1);
            if (debug)
            {
                msock_msg(MSOCK_MSG_DEBUG," IPv6 address: %s\n",buf);
            }
            break;
        }
        default:
        {
            msock_msg(MSOCK_MSG_ERROR,"Error: Uknown AF family\n");
        }
    }
#endif /* WINNT */
}
#else
void msock_print_ipaddr(void *res)
{
    ;
}
#endif /* HAVE_GETADDRINFO */


/*
** Set receive and send timeouts on a connected socket. They also apply to
** TLS (SSL_read/SSL_write work on the same socket), which before had no
** timeout at all with -ssl and could hang forever.
*/
void msock_set_timeouts(SOCKET sock_fd,int timeout)
{
#ifdef WINNT
    DWORD
        ms = (DWORD) timeout * 1000;
#else
    struct timeval
        tv;
#endif /* WINNT */

    if (sock_fd == INVALID_SOCKET || timeout <= 0)
        return;
#ifdef WINNT
    setsockopt(sock_fd,SOL_SOCKET,SO_RCVTIMEO,(const char *) &ms,sizeof(ms));
    setsockopt(sock_fd,SOL_SOCKET,SO_SNDTIMEO,(const char *) &ms,sizeof(ms));
#else
    tv.tv_sec = timeout;
    tv.tv_usec = 0;
    setsockopt(sock_fd,SOL_SOCKET,SO_RCVTIMEO,(char *) &tv,sizeof(tv));
    setsockopt(sock_fd,SOL_SOCKET,SO_SNDTIMEO,(char *) &tv,sizeof(tv));
#endif /* WINNT */
}

/* NEW: store an error code so that msock_print_error() shows it */
static void msock_set_errno(int err)
{
#ifdef WINNT
    WSASetLastError(err);
#else
    errno = err;
#endif /* WINNT */
}

/*
** Wait for a non-blocking connect() to finish.
** A writable socket does NOT mean the connection succeeded: the result
** must be read with SO_ERROR. On Windows a failed connect is signalled in
** the exception set, so that is checked as well (before, a refused
** connection was reported as timeout on Windows).
** returns 0 if connected, -1 on error (error code set), -2 on timeout
*/
static int wait_for_connect(SOCKET sock_fd,int connect_timeout)
{
    fd_set
        wfds,
        efds;
    struct timeval
        tv;
    int
        rc,
        err = 0;
#ifdef WINNT
    int
        len = sizeof(err);
#else
    socklen_t
        len = sizeof(err);
#endif /* WINNT */

    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    FD_SET(sock_fd,&wfds);
    FD_SET(sock_fd,&efds);
    tv.tv_sec = connect_timeout;
    tv.tv_usec = 0;

    rc = select((int) sock_fd + 1,NULL,&wfds,&efds,&tv);
    if (rc == 0)
        return(-2);
    if (rc < 0)
        return(-1);

    if (getsockopt(sock_fd,SOL_SOCKET,SO_ERROR,(void *) &err,&len) != 0)
        return(-1);
    if (err != 0)
    {
        msock_set_errno(err);
        return(-1);
    }
    return(0);
}

/*
** Connect to address:port with a timeout (per address).
** all messages via msock_msg() (also into the log file)
** the reason of a failure is classified (msock_connect_failure()):
**        DNS, refused, timeout, other; over all addresses refused wins over
**        timeout wins over other (before: the last address' error); the
**        outcome of every address is logged with its reason
** All addresses returned by getaddrinfo() are tried in order, so e.g. a
** broken IPv6 route falls back to IPv4 (before, only the first address
** was tried).
**
** returns a blocking SOCKET on success INVALID_SOCKET on failure
*/
SOCKET clientSocket(int use, char *address,int port, int connect_timeout)
{
    SOCKET
        sock_fd = INVALID_SOCKET;

    int
        eno,
        rc = -1,
        timed_out = 0,
        saved_err = 0,
        any_refused = 0,        /* outcome over all addresses */
        refused_err = 0,
        any_timeout = 0,
        other_err = 0;
    char
        etext[256];
#ifdef HAVE_GETADDRINFO
    int
        gai_rc;
#endif /* HAVE_GETADDRINFO */

#ifdef HAVE_GETADDRINFO
    char
        service[64];

    struct addrinfo
        hints,
        *cur,
        *res;
#else
    struct sockaddr_in
        sa;
    struct in_addr
        *addr;
#endif /* HAVE_GETADDRINFO */


#ifdef WINNT
    rc=initWinSock();
    if (rc != 0)
        return(INVALID_SOCKET);
    rc = -1;
#endif /* WINNT */

#ifdef HAVE_GETADDRINFO
    if (debug)
    {
        msock_msg(MSOCK_MSG_DEBUG,"> libmsock: using getaddrinfo\n");
    }
    memset(&hints, 0, sizeof(struct addrinfo));
    hints.ai_family = PF_UNSPEC;
    if (use == MSOCK_USE_IPV4)
    {
        hints.ai_family = PF_INET;
    }
    if (use == MSOCK_USE_IPV6)
    {
        hints.ai_family = PF_INET6;
    }
    (void) snprintf(service, sizeof(service) -1, "%d", port);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    s_connect_failure = MSOCK_CONNECT_OK;
    s_connect_detail[0] = '\0';
    gai_rc = getaddrinfo(address, service, &hints, &res);
    if (gai_rc != 0)
    {
        /* with the reason of the resolver */
        size_t
            elen;
        s_connect_failure = MSOCK_CONNECT_DNS;
        (void) snprintf(etext,sizeof(etext),"%s",gai_strerror(gai_rc));
        /* Windows texts end with ". " or CR LF */
        elen = strlen(etext);
        while (elen > 0 && (etext[elen-1] == ' ' || etext[elen-1] == '\r' ||
                            etext[elen-1] == '\n' || etext[elen-1] == '.'))
            etext[--elen] = '\0';
        msock_msg(MSOCK_MSG_ERROR,
                  "Error: Could not find host \"%s\" (DNS: %s)\n",
                  address, etext);
        return(INVALID_SOCKET);
    }

    for (cur=res; cur != NULL; cur = cur->ai_next)
    {
        if (debug)
        {
            msock_msg(MSOCK_MSG_DEBUG,"> %s\n",
                    cur->ai_family == AF_INET6 ? "AF_INET6" : "AF_INET IPv4");
            msock_print_ipaddr(cur);
        }
        sock_fd = socket(cur->ai_family,cur->ai_socktype,cur->ai_protocol);
        if (sock_fd == INVALID_SOCKET)
        {
            /* remember the error, e.g. IPv6 not available */
#ifdef WINNT
            other_err = WSAGetLastError();
#else
            other_err = errno;
#endif /* WINNT */
            if (debug)
            {
                msock_error_text(other_err,etext,sizeof(etext));
                msock_msg(MSOCK_MSG_DEBUG,"> could not create socket (%s), "
                          "trying next address\n",etext);
            }
            continue;
        }

        msock_make_socket_nonblocking(sock_fd);
        rc = connect(sock_fd, cur->ai_addr, (int) cur->ai_addrlen);
        if (rc != 0)
        {
            eno = msock_get_errno(sock_fd);
            if (eno == EINPROGRESS || eno == EWOULDBLOCK)
                rc = wait_for_connect(sock_fd,connect_timeout);
            else
            {
                /*
                ** keep the error: on Windows the getsockopt() inside
                ** msock_get_errno() resets WSAGetLastError() to 0
                */
                msock_set_errno(eno);
                rc = -1;
            }
        }
        if (rc == 0)
            break;                      /* connected */

        /*
        ** outcome per address with the reason; over all addresses
        ** "refused" wins over "timeout" wins over other errors
        */
        if (rc == -2)
        {
            any_timeout = 1;
            if (debug)
                msock_msg(MSOCK_MSG_DEBUG,"> connection timed out after %d "
                          "seconds, trying next address\n",connect_timeout);
        }
        else
        {
#ifdef WINNT
            saved_err = WSAGetLastError();
#else
            saved_err = errno;
#endif /* WINNT */
            if (saved_err == ECONNREFUSED)
            {
                any_refused = 1;
                refused_err = saved_err;
            }
            else
            {
                other_err = saved_err;
            }
            if (debug)
            {
                msock_error_text(saved_err,etext,sizeof(etext));
                msock_msg(MSOCK_MSG_DEBUG,"> %s, trying next address\n",
                          saved_err == ECONNREFUSED ?
                          "connection refused" : etext);
            }
        }
        msock_close_socket(sock_fd);
        sock_fd = INVALID_SOCKET;
    }
    freeaddrinfo(res);

#else
    s_connect_failure = MSOCK_CONNECT_OK;
    s_connect_detail[0] = '\0';
    addr=atoAddr(address);
    if (addr == NULL)
    {
        s_connect_failure = MSOCK_CONNECT_DNS;
        msock_msg(MSOCK_MSG_ERROR,"Error: Invalid address: %s\n",address);
        return(INVALID_SOCKET);
    }
    memset((char *) &sa,0,sizeof(sa));
    sa.sin_family=AF_INET;
    sa.sin_port=htons(port);
    sa.sin_addr.s_addr=addr->s_addr;

    sock_fd=socket(AF_INET,SOCK_STREAM,0);
    if (sock_fd == INVALID_SOCKET)
    {
        msock_msg(MSOCK_MSG_ERROR," Could not create socket\n");
        return(INVALID_SOCKET);
    }
    msock_make_socket_nonblocking(sock_fd);
    rc=connect(sock_fd,(struct sockaddr *) &sa,sizeof(sa));
    if (rc != 0)
    {
        eno = msock_get_errno(sock_fd);
        if (eno == EINPROGRESS || eno == EWOULDBLOCK)
            rc = wait_for_connect(sock_fd,connect_timeout);
        else
        {
            msock_set_errno(eno);
            rc = -1;
        }
    }
    if (rc != 0)
    {
        timed_out = (rc == -2);
#ifdef WINNT
        saved_err = WSAGetLastError();
#else
        saved_err = errno;
#endif /* WINNT */
        /* same classification as in the getaddrinfo branch */
        if (timed_out)
            any_timeout = 1;
        else if (saved_err == ECONNREFUSED)
        {
            any_refused = 1;
            refused_err = saved_err;
        }
        else
            other_err = saved_err;
        msock_close_socket(sock_fd);
        sock_fd = INVALID_SOCKET;
    }
#endif /* HAVE_GETADDRINFO */

    if (sock_fd == INVALID_SOCKET)
    {
        /*
        ** one clear reason over all addresses (before, the error of
        ** the last address was reported): refused > timeout > other
        */
        if (any_refused)
        {
            s_connect_failure = MSOCK_CONNECT_REFUSED;
            msock_error_text(refused_err,etext,sizeof(etext));
            msock_msg(MSOCK_MSG_ERROR,
                "Error: Connection to %s:%d refused (%s)\n",
                address, port, etext);
        }
        else if (any_timeout)
        {
            s_connect_failure = MSOCK_CONNECT_TIMEOUT;
            msock_msg(MSOCK_MSG_ERROR,
                "Error: Connection to %s:%d timed out after %d seconds\n",
                address, port, connect_timeout);
        }
        else
        {
            s_connect_failure = MSOCK_CONNECT_OTHER;
            msock_error_text(other_err,etext,sizeof(etext));
            (void) snprintf(s_connect_detail,sizeof(s_connect_detail),
                            "%s",etext);
            msock_msg(MSOCK_MSG_ERROR,
                "Error: Connection to %s:%d failed (%s)\n",
                address, port, etext);
        }
        return(INVALID_SOCKET);
    }

    /* make the socket blocking again*/
    msock_make_socket_blocking(sock_fd);
    return(sock_fd);
}


/*
** this function writes a character string out to a socket.
** it returns -1 if the connection is closed while it is trying to
** write
*/
static int sockWrite(SOCKET sock,char *str,size_t count)
{
    size_t
        bytesSent=0;

    int
        thisWrite;

    while (bytesSent < count)
    {
       thisWrite=send(sock,str,count-bytesSent,0);
       /*
       (void) fprintf(stderr,"str=%s\n",str);
       (void) fprintf(stderr,"count=%d\n",count);
       */

       if (thisWrite <= 0)
          return (thisWrite);

        bytesSent += thisWrite;
        str += thisWrite;
    }
    return (count);
}

#ifdef HAVE_OPENSSL
int sockWriteSSL(SSL *ssl,char *str,size_t count)
{
    size_t
        bytesSent=0;

    int
        thisWrite;

    while (bytesSent < count)
    {
       thisWrite=SSL_write(ssl,str,count-bytesSent);
       if (thisWrite <= 0)
          return (thisWrite);

        bytesSent += thisWrite;
        str += thisWrite;
    }
    return (count);
}
int sockPutsSSL(SSL *ssl,char *str)
{
    return (sockWriteSSL(ssl,str,strlen(str)));
}
#endif /* HAVE_OPENSSL */

int sockPuts(SOCKET sock,char *str)
{
    return (sockWrite(sock,str,strlen(str)));
}

/* NEW: 1 if the last socket error was a (read/write) timeout */
static int msock_last_error_is_timeout(void)
{
#ifdef WINNT
    return(WSAGetLastError() == WSAETIMEDOUT);
#else
    return(errno == EAGAIN || errno == EWOULDBLOCK);
#endif /* WINNT */
}

/* NEW: report a read error. n: return value of recv()/SSL_read(): 0 = closed by peer, < 0 = error */
static void msock_report_read_error(int n)
{
    if (n == 0)
    {
        /* errno is not set in this case, do not print a stale error */
        msock_msg(MSOCK_MSG_ERROR,"Error: Connection closed by the server\n");
    }
    else if (msock_last_error_is_timeout())
    {
        msock_msg(MSOCK_MSG_ERROR,"Error: No reply from the server within the "
                       "read timeout (see -read-timeout)\n");
    }
    else
    {
        msock_print_error();
        msock_msg(MSOCK_MSG_ERROR,"Error: Connection is closed unexpectedly\n");
    }
}

int sockGets(SOCKET sockfd,char *str,size_t count, int read_timeout)
{
    int
        bytesRead;

    size_t
        totalCount=0;

    char
        buf[1],
        *currentPosition;

    char
        lastRead=0;

#if defined(SO_RCVTIMEO)
    struct timeval
        tv;
#ifdef WINNT
    DWORD
        dwTime = read_timeout * 1000;
#endif /* WINNT */
#endif /* SO_RCVTIMEO*/

#if defined(SO_RCVTIMEO)
    tv.tv_sec = read_timeout;
    tv.tv_usec = 0;
    /* no debug message here: it was written for every line read */
#ifndef WINNT
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, (char *)&tv, sizeof(struct timeval));
#else
    /* no debug message here: it was written for every line read */
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&dwTime, sizeof(dwTime));
#endif 

#endif /* SO_RCVTIMEO*/

    currentPosition=str;

    while (lastRead != 10)
    {
        bytesRead=recv(sockfd,buf,1,0);
        if (bytesRead <= 0)
        {
            /*
            ** timeout, or the other side may have closed unexpectedly
            */
            msock_report_read_error(bytesRead);
            return (-1);
        }
        lastRead=buf[0];

        if ((totalCount < count) && (lastRead != 10)
            && (lastRead != 13))
        {
            *currentPosition=lastRead;
            currentPosition++;
            totalCount++;
        }
    }
    if (count > 0)
        *currentPosition=0;

    return (totalCount);
}
#ifdef HAVE_OPENSSL
int sockGetsSSL(SSL *ssl,char *str,size_t count)
{
    int
        bytesRead;

    size_t
        totalCount=0;

    char
        buf[1],
        *currentPosition;

    char
        lastRead=0;

    currentPosition=str;
    while (lastRead != 10)
    {
        bytesRead=SSL_read(ssl,buf,1);
        if (bytesRead <= 0)
        {
            /*
            ** timeout, or the other side may have closed unexpectedly
            */
            msock_report_read_error(bytesRead);
            return (-1);
        }
        lastRead=buf[0];

        if ((totalCount < count) && (lastRead != 10)
            && (lastRead != 13))
        {
            *currentPosition=lastRead;
            currentPosition++;
            totalCount++;
        }
    }
    if (count > 0)
        *currentPosition=0;

    return (totalCount);
}
#endif /* HAVE_OPENSSL */

/* must be called after msock_set_socket() */
/* must be called after msock_set_ssl() if SSL is on */
int msock_gets(char *str,size_t count, int read_timeout)
{
    if (! msock_is_ssl_on())
    {
        return(sockGets(msock_get_socket(),str,count, read_timeout));
    }
    else
    {
#ifdef HAVE_OPENSSL
        return(sockGetsSSL(msock_get_ssl(),str,count));
#endif /* HAVE_OPENSSL */
    }
    return(-1);
}

/*
** SMTP DATA mode. While enabled (between DATA/354 and the final
** "\r\n.\r\n") everything written with msock_puts() is filtered:
**
**  - dot-stuffing (RFC 5321, section 4.5.2): every line that starts
**    with '.' gets an additional '.' prepended. Without this a line
**    consisting of a single '.' would end the mail prematurely and the
**    rest of the content would be interpreted as SMTP commands.
**  - line ending normalization: a bare LF is sent as CRLF. Many servers
**    (e.g. Postfix >= 3.9) reject mails with bare LF line endings.
*/
static int s_data_mode = 0;
static int s_at_line_start = 1;
static int s_last_was_cr = 0;

void msock_set_data_mode(int on)
{
    s_data_mode = on;
    s_at_line_start = 1;
    s_last_was_cr = 0;
}

/*
** Remembers if any write failed. Most callers do not check the return
** value of msock_puts(), so the SMTP code checks this flag before it
** reports success (a broken connection was reported as success before).
*/
static int s_write_failed = 0;

int msock_write_failed(void)
{
    return(s_write_failed);
}

/* write count bytes, return count on success, <= 0 on failure */
static int msock_write_raw(char *str, size_t count)
{
    int
        n;
    if (count == 0)
        return(0);
    if (! msock_is_ssl_on())
    {
        n = sockWrite(msock_get_socket(),str,count);
    }
    else
    {
#ifdef HAVE_OPENSSL
        n = sockWriteSSL(msock_get_ssl(),str,count);
#else
        n = -1;
#endif /* HAVE_OPENSSL */
    }
    if (n <= 0)
        s_write_failed = 1;
    return(n);
}

/*
** [smime] Capture mode for S/MIME signing (Markus Debus, CITRO Computer,
** created with the help of the AI assistant Claude (Anthropic)).
** While active, msock_puts() appends to a memory buffer instead of
** writing to the socket. Bare LF is stored as CRLF (as in DATA mode), so
** the buffer holds exactly the canonical form that is signed. There is
** no dot-stuffing here: that is done when the signed result is sent.
*/
static int    s_capture = 0;
static int    s_cap_failed = 0;
static int    s_cap_last_cr = 0;
static char   *s_cap_buf = NULL;
static size_t s_cap_len = 0;
static size_t s_cap_size = 0;

static int cap_append(const char *p,size_t n)
{
    if (s_cap_failed)
        return(-1);
    if (s_cap_len + n + 1 > s_cap_size)
    {
        size_t
            nsz = s_cap_size ? s_cap_size : 65536;
        char
            *nb;
        while (s_cap_len + n + 1 > nsz)
            nsz *= 2;
        nb = (char *) realloc(s_cap_buf,nsz);
        if (nb == NULL)
        {
            s_cap_failed = 1;
            return(-1);
        }
        s_cap_buf = nb;
        s_cap_size = nsz;
    }
    memcpy(s_cap_buf + s_cap_len,p,n);
    s_cap_len += n;
    s_cap_buf[s_cap_len] = '\0';
    return(0);
}

int msock_capture_start(void)
{
    free(s_cap_buf);
    s_cap_buf = NULL;
    s_cap_len = s_cap_size = 0;
    s_cap_failed = 0;
    s_cap_last_cr = 0;
    s_capture = 1;
    return(0);
}

int msock_capture_active(void)
{
    return(s_capture);
}

/*
** Stop capturing. Returns the malloc'ed buffer (NUL terminated, caller
** must free it) and its length, NULL if out of memory or nothing was
** captured.
*/
char *msock_capture_end(size_t *len)
{
    char
        *b = s_cap_buf;
    int
        failed = s_cap_failed;
    s_capture = 0;
    s_cap_buf = NULL;
    if (len)
        *len = failed ? 0 : s_cap_len;
    s_cap_len = s_cap_size = 0;
    s_cap_failed = 0;
    if (failed)
    {
        free(b);
        return(NULL);
    }
    return(b);
}

static int cap_puts(const char *str)
{
    const char
        *seg = str,
        *p;
    for (p = str; *p != '\0'; p++)
    {
        if (*p == '\n' && ! s_cap_last_cr)
        {
            if (p > seg && cap_append(seg,(size_t) (p - seg)) != 0)
                return(-1);
            if (cap_append("\r",1) != 0)
                return(-1);
            seg = p;
        }
        s_cap_last_cr = (*p == '\r');
    }
    if (p > seg && cap_append(seg,(size_t) (p - seg)) != 0)
        return(-1);
    return((int) (p - str));
}

/* must be called after msock_set_socket() */
/* must be called after msock_set_ssl() if SSL is on */
int msock_puts(char *str)
{
    size_t
        len;
    char
        *seg,
        *p;

    if (str == NULL)
        return(-1);

    if (s_capture)
        return(cap_puts(str)); /* [smime] */

    len = strlen(str);
    if (! s_data_mode)
    {
        return(msock_write_raw(str,len));
    }

    seg = str;
    for (p = str; *p != '\0'; p++)
    {
        if (*p == '\n' && ! s_last_was_cr)
        {
            /* bare LF: write everything before it, then CR (LF follows) */
            if (p > seg && msock_write_raw(seg, (size_t) (p - seg)) <= 0)
                return(-1);
            if (msock_write_raw("\r", 1) <= 0)
                return(-1);
            seg = p;
        }
        else if (s_at_line_start && *p == '.')
        {
            /* write everything up to and including this dot, then one more */
            if (msock_write_raw(seg, (size_t) (p - seg + 1)) <= 0)
                return(-1);
            if (msock_write_raw(".", 1) <= 0)
                return(-1);
            seg = p + 1;
        }
        s_last_was_cr = (*p == '\r');
        s_at_line_start = (*p == '\n');
    }
    if (p > seg)
    {
        if (msock_write_raw(seg, (size_t) (p - seg)) <= 0)
            return(-1);
    }
    return((int) len);
}
void msock_close_socket(SOCKET fd)
{
#ifdef WINNT
    closesocket(fd);
#else
    close(fd);
#endif /* MSOCK_WIN32 */

}

void msock_close(void)
{
    msock_close_socket(msock_get_socket());
}

/*
** Make a socket non-blocking
*/
void msock_make_socket_nonblocking(SOCKET sock_fd)
{
#ifndef WINNT
    int
        flags;
#else
    unsigned long
        mode = 1L;
#endif /* WINNT */
    if (sock_fd == INVALID_SOCKET)
    {
        return;
    }

#ifdef WINNT
    ioctlsocket(sock_fd, FIONBIO, &mode);
#else
    /* Stevens: Page 411 */
    flags = fcntl(sock_fd, F_GETFL);
    fcntl(sock_fd, F_SETFL, (flags | O_NONBLOCK));
#endif /* WINNT */
}

/*
** Make a socket blocking
*/
void msock_make_socket_blocking(SOCKET sock_fd)
{
#ifndef WINNT
    int
        flags;
#else
    unsigned long
        mode = 0L;
#endif /* WINNT */
    if (sock_fd == INVALID_SOCKET)
    {
        return;
    }

#ifdef WINNT
    ioctlsocket(sock_fd, FIONBIO, &mode);
#else
    /* Stevens: Page 411 */
    flags = fcntl(sock_fd, F_GETFL);
    fcntl(sock_fd, F_SETFL, (flags & ~O_NONBLOCK));
#endif /* WINNT */
}
