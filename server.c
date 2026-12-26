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
      presult (
          (struct descriptor){ .prop = "socklisten < 0", .ident = -$.sockfd });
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
    unwind$ (restart);
  });
}

int
aecho (void *kf) async$ ((struct aecho *)kf)
{
  for (;;)
    {
      await$ ($.nr =, aread, $.connfd, $.buffer, countof ($.buffer), TIMEOUT);
      if ($.nr <= 0)
        break;
      await$ ($.nw =, awrite, $.connfd, $.buffer, $.nr, TIMEOUT);
      if ($.nw != $.nr)
        break;
      skiptick ();
    }
  reset$ ({
    if ($.connfd >= 0)
      close ($.connfd);
  });
}
