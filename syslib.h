#pragma once
#ifndef _H_SYSLIB_
#define _H_SYSLIB_ 1
#include "corelib.h"
#include <poll.h>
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
  SRQ_ARECV,
  SRQ_ASEND,
  SRQ_ACONNECT,
  SRQ_APOLLIN,
  SRQ_APOLLOUT,
  SRQ_ARECVFROM,
  SRQ_ASENDTO,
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

coroutine$ (int, aaccept, {
  int sockfd;
  struct sockaddr *restrict addr;
  socklen_t *restrict addrlen;
  u64 timeout;

  struct srqnod srq;
});
int aaccept (void *);

coroutine$ (isz, arecv, {
  int sockfd;
  void *buffer;
  usz size;
  int flags;
  u64 timeout;

  usz offset;
  struct srqnod srq;
});
int arecv (void *);

coroutine$ (isz, asend, {
  int sockfd;
  void const *buffer;
  usz size;
  int flags;
  u64 timeout;

  usz offset;
  struct srqnod srq;
});
int asend (void *);

coroutine$ (int, aconnect, {
  int sockfd;
  struct sockaddr const *addr;
  socklen_t addrlen;
  u64 timeout;

  struct srqnod srq;
});
int aconnect (void *);

coroutine$ (int, apoll, {
  int fd;
  int events;
  u64 timeout;

  struct srqnod srq;
});
int apoll (void *);

coroutine$ (isz, arecvfrom, {
  int sockfd;
  void *restrict buffer;
  usz size;
  int flags;
  struct sockaddr *restrict addr;
  socklen_t *restrict addrlen;
  u64 timeout;

  usz offset;
  struct srqnod srq;
});
int arecvfrom (void *);

coroutine$ (isz, asendto, {
  int sockfd;
  void const *buffer;
  usz size;
  int flags;
  struct sockaddr const *addr;
  socklen_t addrlen;
  u64 timeout;

  usz offset;
  struct srqnod srq;
});
int asendto (void *);

int setnodelay (int sockfd);
int socklisten (struct sockaddr const *sockaddr, socklen_t sockaddrlen,
                int backlog);

#endif /* _H_SYSLIB_ */
