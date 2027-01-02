#include "corelib.h"
#include "syslib.h"
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#define CLK_GETTIME(cid, unit, div)                                           \
  ({                                                                          \
    struct timespec __ts;                                                     \
    clock_gettime (cid, &__ts)                                                \
        ? 0ull                                                                \
        : (u64)__ts.tv_sec *unit + (u64)__ts.tv_nsec / div;                   \
  })
u64
monotimems ()
{
  return CLK_GETTIME (CLOCK_MONOTONIC, 1000ull, 1000000ull);
}
u64
monotimeus ()
{
  return CLK_GETTIME (CLOCK_MONOTONIC, 1000000ull, 1000ull);
}
u64
timestampms ()
{
  return CLK_GETTIME (CLOCK_REALTIME, 1000ull, 1000000ull);
}
u64
timestampus ()
{
  return CLK_GETTIME (CLOCK_REALTIME, 1000000ull, 1000ull);
}

u64
ddlafter (u64 ms)
{
  if (ms == 0)
    return 0;
  if (ms > UINT64_MAX / 1000ull)
    return UINT64_MAX;
  u64 delta = ms * 1000ull + 1;
  u64 now = monotimeus ();
  if (now > UINT64_MAX - delta)
    return UINT64_MAX;
  return now + delta;
}

int
setnodelay (int sockfd)
{
  return setsockopt (sockfd, IPPROTO_TCP, TCP_NODELAY, &(int){ 1 },
                     sizeof (int));
}

static inline unused$ int
setfdflags (int fd)
{
  int flags = fcntl (fd, F_GETFL);
  if (flags < 0 || fcntl (fd, F_SETFL, flags | O_NONBLOCK) < 0)
    return -1;
  return fcntl (fd, F_SETFD, FD_CLOEXEC);
}

int
socklisten (struct sockaddr const *sockaddr, socklen_t sockaddrlen,
            int backlog)
{
#if defined SOCK_NONBLOCK && defined SOCK_CLOEXEC
  autofd int sockfd = socket (sockaddr->sa_family,
                              SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (sockfd < 0)
    return -errno;
#else
  autofd int sockfd = socket (sockaddr->sa_family, SOCK_STREAM, 0);
  if (sockfd < 0 || setfdflags (sockfd) < 0)
    return -errno;
#endif
  if (setsockopt (sockfd, SOL_SOCKET, SO_REUSEADDR, &(int){ 1 }, sizeof (int))
      < 0)
    return -errno;
#ifdef IPV6_V6ONLY
  if (sockaddr->sa_family == AF_INET6
      && setsockopt (sockfd, IPPROTO_IPV6, IPV6_V6ONLY, &(int){ 0 },
                     sizeof (int))
             < 0)
    return -errno;
#endif
  static int const reuseports[] = {
#ifdef SO_REUSEPORT_LB
    SO_REUSEPORT_LB,
#endif
#ifdef SO_REUSEPORT
    SO_REUSEPORT,
#endif
  };
  for (usz i = 0; i < countof (reuseports); ++i)
    if (setsockopt (sockfd, SOL_SOCKET, reuseports[i], &(int){ 1 },
                    sizeof (int))
        == 0)
      break;
  if (bind (sockfd, sockaddr, sockaddrlen) < 0)
    return -errno;
  if (listen (sockfd, backlog) < 0)
    return -errno;
  return move (sockfd);
}

int
asleep (void *kf) async$ ((struct asleep *)kf)
{
  if ($.ms)
    {
      $.srq.deadline = ddlafter ($.ms);
      $.srq.op = SRQ_ASLEEP;
      $$.srq = &$.srq;
    }
  else
    $$.srq = null;
  suspend$ (ETIMEDOUT);
  reset$ ();
}

static int nullfd = -1;

static inline int
reopen_nullfd ()
{
  if (nullfd >= 0)
    return nullfd;
  if ((nullfd = open ("/dev/null", O_RDWR | O_CLOEXEC)) >= 0)
    return nullfd;
  return -errno;
}

static void
accept_close (int sockfd)
{
  if (nullfd >= 0)
    close (move (nullfd));
  for (;;)
    {
      int dropfd = accept (sockfd, null, null);
      if (dropfd < 0)
        {
          if (errno == ECONNABORTED || errno == EPROTO || errno == EINTR)
            continue;
          break;
        }
      close (dropfd);
    }
  reopen_nullfd ();
}

int
aaccept (void *kf) async$ ((struct aaccept *)kf)
{
  for ($.timeout = ddlafter ($.timeout);
       $.timeout == 0 || $.timeout > monotimeus ();)
    {
      int err = reopen_nullfd ();
      if (err < 0)
        resolve$ (err);
#if defined SOCK_NONBLOCK && defined SOCK_CLOEXEC
#ifdef __NetBSD__
      int connfd = paccept ($.sockfd, $.addr, $.addrlen, null,
                            SOCK_NONBLOCK | SOCK_CLOEXEC);
#else
      int connfd = accept4 ($.sockfd, $.addr, $.addrlen,
                            SOCK_NONBLOCK | SOCK_CLOEXEC);
#endif
      if (connfd >= 0)
        resolve$ (connfd);
      err = errno;
#else
      int connfd = accept ($.sockfd, $.addr, $.addrlen);
      if (connfd >= 0 && setfdflags (connfd) == 0)
        resolve$ (connfd);
      err = errno;
      if (connfd >= 0)
        close (connfd);
#endif
      if (err == EAGAIN || err == EWOULDBLOCK)
        {
          $.srq.deadline = $.timeout;
          $.srq.op = SRQ_AACCEPT;
          $$.srq = &$.srq;
          suspend$ (EIO);
        }
      else
        $.result$ = -err;
      switch ($.result$)
        {
        case -EAGAIN:;
#if EWOULDBLOCK != EAGAIN
        case -EWOULDBLOCK:;
#endif
        case -ECONNABORTED:;
        case -EPROTO:;
        case -EINTR:;
          continue;
        case -EMFILE:;
        case -ENFILE:;
          accept_close ($.sockfd);
        default:;
          resolve$ ();
        }
    }
  resolve$ (-ECANCELED);
  reset$ ();
}

static inline bool
sockstream (int sockfd)
{
  int type;
  return getsockopt (sockfd, SOL_SOCKET, SO_TYPE, &type,
                     &(socklen_t){ sizeof (type) })
             == 0
         && type == SOCK_STREAM;
}

static inline bool
arecv_once (int sockfd, int flags, usz size, usz offset, usz received)
{
  if (offset > 0)
    return false;
  if (!(flags & MSG_WAITALL) || (flags & MSG_DONTWAIT) || received >= size)
    return true;
  return !sockstream (sockfd);
}

int
arecv (void *kf) async$ ((struct arecv *)kf)
{
  if (($.flags & MSG_WAITALL) && ($.flags & MSG_PEEK))
    resolve$ (-EOPNOTSUPP);
#ifdef MSG_ERRQUEUE
  if ($.flags & MSG_ERRQUEUE)
    resolve$ (-EOPNOTSUPP);
#endif
  $.timeout = ddlafter ($.timeout);
  while ($.size == 0 || $.offset < $.size)
    {
      if ($.timeout > 0 && $.timeout <= monotimeus ())
        {
          if ($.offset == 0)
            resolve$ (-ECANCELED);
          break;
        }
      $.result$ = recv ($.sockfd, memoff ($.buffer, $.offset),
                        $.size - $.offset, $.flags & ~MSG_WAITALL);
      if ($.result$ < 0)
        $.result$ = -errno;
      if ($.result$ == -EAGAIN || $.result$ == -EWOULDBLOCK)
        {
          if ($.flags & MSG_DONTWAIT)
            {
              if ($.offset > 0)
                resolve$ ($.offset);
              else
                resolve$ ();
            }
          $.srq.deadline = $.timeout;
          $.srq.op = SRQ_ARECV;
          $$.srq = &$.srq;
          suspend$ (EIO);
        }
      switch ($.result$)
        {
        case -EINTR:;
        case -EAGAIN:;
#if EWOULDBLOCK != EAGAIN
        case -EWOULDBLOCK:;
#endif
          continue;
        default:;
          if ($.result$ < 0 && $.offset == 0)
            resolve$ ();
          else if ($.result$ > 0)
            {
              if (arecv_once ($.sockfd, $.flags, $.size, $.offset, $.result$))
                resolve$ ();
              $.offset += $.result$;
              continue;
            }
          resolve$ ($.offset);
        }
    }
  resolve$ ($.offset);
  reset$ ();
}

int
asend (void *kf) async$ ((struct asend *)kf)
{
#ifdef MSG_ZEROCOPY
  if ($.flags & MSG_ZEROCOPY)
    resolve$ (-EOPNOTSUPP);
#endif
  $.timeout = ddlafter ($.timeout);
  while ($.size == 0 || $.offset < $.size)
    {
      if ($.timeout > 0 && $.timeout <= monotimeus ())
        {
          if ($.offset == 0)
            resolve$ (-ECANCELED);
          break;
        }
      $.result$ = send ($.sockfd, memoff ($.buffer, $.offset),
                        $.size - $.offset, $.flags);
      if ($.result$ < 0)
        $.result$ = -errno;
      if ($.result$ == -EAGAIN || $.result$ == -EWOULDBLOCK)
        {
          if ($.flags & MSG_DONTWAIT)
            {
              if ($.offset > 0)
                resolve$ ($.offset);
              else
                resolve$ ();
            }
          $.srq.deadline = $.timeout;
          $.srq.op = SRQ_ASEND;
          $$.srq = &$.srq;
          suspend$ (EIO);
        }
      switch ($.result$)
        {
        case -EINTR:;
        case -EAGAIN:;
#if EWOULDBLOCK != EAGAIN
        case -EWOULDBLOCK:;
#endif
          continue;
        default:;
          if ($.result$ < 0 && $.offset == 0)
            resolve$ ();
          else if ($.result$ > 0)
            {
              if ($.flags & (MSG_OOB | MSG_EOR))
                resolve$ ();
              $.offset += $.result$;
              continue;
            }
          resolve$ ($.offset);
        }
    }
  resolve$ ($.offset);
  reset$ ();
}

int
aconnect (void *kf) async$ ((struct aconnect *)kf)
{
  $.srq.deadline = ddlafter ($.timeout);
  if (connect ($.sockfd, $.addr, $.addrlen) == 0)
    resolve$ ();
  if (errno != EINPROGRESS && errno != EINTR)
    resolve$ (-errno);

  $.srq.op = SRQ_ACONNECT;
  $$.srq = &$.srq;
  suspend$ (EIO);
  if ($.result$ < 0 && $.result$ != -EAGAIN)
    resolve$ ();

  int err;
  if (getsockopt ($.sockfd, SOL_SOCKET, SO_ERROR, &err,
                  &(socklen_t){ sizeof (err) }))
    resolve$ (-errno);
  resolve$ (-err);
  reset$ ();
}

int
apoll (void *kf) async$ ((struct apoll *)kf)
{
  if ($.fd < 0)
    resolve$ (-EBADF);
  switch ($.events)
    {
    case POLLIN:;
#ifdef POLLRDHUP
    case POLLIN | POLLRDHUP:;
#endif
      $.srq.op = SRQ_APOLLIN;
      break;
    case POLLOUT:;
      $.srq.op = SRQ_APOLLOUT;
      break;
    default:;
      resolve$ (-EINVAL);
    }

  $.timeout = ddlafter ($.timeout);
  while ($.timeout == 0 || $.timeout > monotimeus ())
    {
      struct pollfd pfd = { .fd = $.fd, .events = $.events };
      int n = poll (&pfd, 1, 0);
      if (n < 0)
        {
          if (errno == EINTR)
            continue;
          resolve$ (-errno);
        }
      if (n > 0)
        resolve$ (pfd.revents & POLLNVAL ? -EBADF : pfd.revents);

      $.srq.deadline = $.timeout;
      $$.srq = &$.srq;
      suspend$ (EIO);
      if ($.result$ > 0)
        $.result$ &= $.events | POLLERR | POLLHUP;
      if ($.result$ && $.result$ != -EAGAIN && $.result$ != -EINTR)
        resolve$ ();
    }
  resolve$ (-ECANCELED);
  reset$ ();
}

int
arecvfrom (void *kf) async$ ((struct arecvfrom *)kf)
{
  if (($.flags & MSG_WAITALL) && ($.flags & MSG_PEEK))
    resolve$ (-EOPNOTSUPP);
#ifdef MSG_ERRQUEUE
  if ($.flags & MSG_ERRQUEUE)
    resolve$ (-EOPNOTSUPP);
#endif
  $.timeout = ddlafter ($.timeout);
  while ($.size == 0 || $.offset < $.size)
    {
      if ($.timeout > 0 && $.timeout <= monotimeus ())
        {
          if ($.offset == 0)
            resolve$ (-ECANCELED);
          break;
        }
      $.result$
          = recvfrom ($.sockfd, memoff ($.buffer, $.offset), $.size - $.offset,
                      $.flags & ~MSG_WAITALL, $.offset == 0 ? $.addr : null,
                      $.offset == 0 ? $.addrlen : null);
      if ($.result$ < 0)
        $.result$ = -errno;
      if ($.result$ == -EAGAIN || $.result$ == -EWOULDBLOCK)
        {
          if ($.flags & MSG_DONTWAIT)
            {
              if ($.offset > 0)
                resolve$ ($.offset);
              else
                resolve$ ();
            }
          $.srq.deadline = $.timeout;
          $.srq.op = SRQ_ARECVFROM;
          $$.srq = &$.srq;
          suspend$ (EIO);
          if ($.result$ >= 0)
            continue;
        }
      switch ($.result$)
        {
        case -EINTR:;
        case -EAGAIN:;
#if EWOULDBLOCK != EAGAIN
        case -EWOULDBLOCK:;
#endif
          continue;
        default:;
          if ($.result$ < 0 && $.offset == 0)
            resolve$ ();
          else if ($.result$ > 0)
            {
              if (arecv_once ($.sockfd, $.flags, $.size, $.offset, $.result$))
                resolve$ ();
              $.offset += $.result$;
              continue;
            }
          resolve$ ($.offset);
        }
    }
  resolve$ ($.offset);
  reset$ ();
}

int
asendto (void *kf) async$ ((struct asendto *)kf)
{
#ifdef MSG_ZEROCOPY
  if ($.flags & MSG_ZEROCOPY)
    resolve$ (-EOPNOTSUPP);
#endif
  $.timeout = ddlafter ($.timeout);
  while ($.size == 0 || $.offset < $.size)
    {
      if ($.timeout > 0 && $.timeout <= monotimeus ())
        {
          if ($.offset == 0)
            resolve$ (-ECANCELED);
          break;
        }
      $.result$ = sendto ($.sockfd, memoff ($.buffer, $.offset),
                          $.size - $.offset, $.flags, $.addr, $.addrlen);
      if ($.result$ < 0)
        $.result$ = -errno;
      if ($.result$ == -EAGAIN || $.result$ == -EWOULDBLOCK)
        {
          if ($.flags & MSG_DONTWAIT)
            {
              if ($.offset > 0)
                resolve$ ($.offset);
              else
                resolve$ ();
            }
          $.srq.deadline = $.timeout;
          $.srq.op = SRQ_ASENDTO;
          $$.srq = &$.srq;
          suspend$ (EIO);
          if ($.result$ >= 0)
            continue;
        }
      switch ($.result$)
        {
        case -EINTR:;
        case -EAGAIN:;
#if EWOULDBLOCK != EAGAIN
        case -EWOULDBLOCK:;
#endif
          continue;
        default:;
          if ($.result$ < 0 && $.offset == 0)
            resolve$ ();
          else if ($.result$ > 0)
            {
              if ($.offset == 0
                  && ($.result$ >= $.size || ($.flags & (MSG_OOB | MSG_EOR))
                      || !sockstream ($.sockfd)))
                resolve$ ();
              $.offset += $.result$;
              continue;
            }
          resolve$ ($.offset);
        }
    }
  resolve$ ($.offset);
  reset$ ();
}
