#pragma once
#ifndef _H_SYSLIB_
#define _H_SYSLIB_ 1
#include "corelib.h"
#include <sys/socket.h>

u64 monotimems ();
u64 monotimeus ();
u64 timestampms ();
u64 timestampus ();
u64 ddlafter (u64 ms);

enum srqop
{
  SRQ_ASLEEP,
  SRQ_AACCEPT,
  SRQ_AREAD,
  SRQ_AWRITE,
};

bstnod$ (srqnod, 0, {
  u64 deadline;
  enum srqop op;
});

coroutine$ (void, asleep, {
  u64 ms;

  struct srqnod srq;
});
int asleep (void *);

coroutine$ (isz, aread, {
  int fd;
  void *buffer;
  usz size;
  u64 timeout;

  struct srqnod srq;
});
int aread (void *);

coroutine$ (isz, awrite, {
  int fd;
  void const *buffer;
  usz size;
  u64 timeout;

  usz offset;
  struct srqnod srq;
});
int awrite (void *);

coroutine$ (int, aaccept, {
  int sockfd;
  struct sockaddr *addr;
  socklen_t *addrlen;
  u64 timeout;

  struct srqnod srq;
});
int aaccept (void *);

int setnodelay (int fd);
int socklisten (struct sockaddr const *sockaddr, socklen_t sockaddrlen,
                int backlog);

#endif /* _H_SYSLIB_ */
