#include "corelib.h"
#include "server.h"
#include "syslib.h"

#define BACKLOG 4096
#define TIMEOUT (90000ull)

int
ainit (void *kf) async$ ((struct ainit *)kf)
{
  $.sockfd = socklisten ((struct sockaddr const *)&$.addr, $.addrlen, BACKLOG);
  if ($.sockfd < 0)
    {
      presult ((descr){ .prop = HERE "socklisten < 0", .ident = -$.sockfd });
      exit (-$.sockfd);
    }

restart:;
  while (($.connfd = -1))
    {
      await$ ($.connfd =, aaccept, $.sockfd);
      if ($.connfd < 0)
        skiptick ();
      else
        {
          setnodelay ($.connfd);
          detach$ (aecho, $.connfd);
        }
    }
  reset$ ({
    if ($.connfd >= 0)
      close ($.connfd);

    $$.bindedfp = ainit;
    skiptick ();
    unwind$ (restart);
  });
}

int
aecho (void *kf) async$ ((struct aecho *)kf)
{
  for (;;)
    {
      await$ ($.nr =, arecv, $.connfd, $.buffer, countof ($.buffer),
              .timeout = TIMEOUT);
      if ($.nr <= 0)
        break;
      await$ ($.nw =, asend, $.connfd, $.buffer, $.nr, .timeout = TIMEOUT);
      if ($.nw != $.nr)
        break;
      skiptick ();
    }
  reset$ ({
    if ($.connfd >= 0)
      close ($.connfd);
  });
}
