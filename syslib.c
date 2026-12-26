#include "corelib.h"
#include "syslib.h"
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#define CLK_GETTIME(cid, unit, div)                                           \
  ({                                                                          \
    struct timespec ts;                                                       \
    clock_gettime (cid, &ts) ? 0ull                                           \
                             : (u64)ts.tv_sec *unit + (u64)ts.tv_nsec / div;  \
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
  if (!ms)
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
setnodelay (int fd)
{
  return setsockopt (fd, IPPROTO_TCP, TCP_NODELAY, &(int){ 1 }, sizeof (int));
}

int
socklisten (struct sockaddr const *sockaddr, socklen_t sockaddrlen,
            int backlog)
{
  autofd int sockfd = socket (sockaddr->sa_family,
                              SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (sockfd < 0)
    return -errno;
  if (sockaddr->sa_family == AF_INET6
      && setsockopt (sockfd, IPPROTO_IPV6, IPV6_V6ONLY, &(int){ 0 },
                     sizeof (int))
             < 0)
    return -errno;
  if (setsockopt (sockfd, SOL_SOCKET, SO_REUSEADDR, &(int){ 1 }, sizeof (int))
      < 0)
    return -errno;
  if (bind (sockfd, sockaddr, sockaddrlen))
    return -errno;
  if (listen (sockfd, backlog) < 0)
    return -errno;
  return move (sockfd);
}

int
aread (void *kf) async$ ((struct aread *)kf)
{
  if ($.size == 0)
    resolve$ (0);
  do
    {
      $.result$ = read ($.fd, $.buffer, $.size);
      if ($.result$ >= 0)
        break;
      if (errno == EAGAIN || errno == EWOULDBLOCK)
        {
          $.srq.deadline = ddlafter ($.timeout);
          $.srq.op = SRQ_AREAD;
          $$.srq = &$.srq;
          suspend$ (EIO);
        }
      else
        $.result$ = -errno;
    }
  while ($.result$ == -EINTR || $.result$ == -EAGAIN
         || $.result$ == -EWOULDBLOCK);
  reset$ ();
}

int
awrite (void *kf) async$ ((struct awrite *)kf)
{
  while ($.offset < $.size)
    {
      $.result$
          = write ($.fd, (const byte *)$.buffer + $.offset, $.size - $.offset);
      if ($.result$ < 0)
        $.result$ = -errno;
      if ($.result$ == -EAGAIN || $.result$ == -EWOULDBLOCK)
        {
          $.srq.deadline = ddlafter ($.timeout);
          $.srq.op = SRQ_AWRITE;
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
          if ($.result$ < 0)
            resolve$ ();
          else if ($.result$ > 0)
            {
              $.offset += $.result$;
              continue;
            }
          resolve$ ($.offset);
        }
    }
  resolve$ ($.offset);
  reset$ ();
}

#ifdef _REENTRANT
static __thread int nullfd = -1;
#else
static int nullfd = -1;
#endif

static inline void
reopen_nullfd ()
{
  if (nullfd < 0)
    nullfd = open ("/dev/null", O_RDWR | O_CLOEXEC);
}

static void
accept_close (int sockfd)
{
  if (nullfd >= 0)
    close (move (nullfd));
  for (;;)
    {
      int dropfd = accept4 (sockfd, null, null, SOCK_CLOEXEC);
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
  for (;;)
    {
      reopen_nullfd ();
      if (nullfd < 0)
        {
          skiptick ();
          continue;
        }
      int connfd = accept4 ($.sockfd, $.addr, $.addrlen,
                            SOCK_NONBLOCK | SOCK_CLOEXEC);
      if (connfd >= 0)
        resolve$ (connfd);
      if (errno == EAGAIN || errno == EWOULDBLOCK)
        {
          $.srq.deadline = ddlafter ($.timeout);
          $.srq.op = SRQ_AACCEPT;
          $$.srq = &$.srq;
          suspend$ (EIO);
        }
      else
        $.result$ = -errno;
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
          skiptick ();
          continue;
        default:;
          resolve$ ();
        }
    }
  reset$ ();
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
