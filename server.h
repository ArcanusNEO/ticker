#pragma once
#ifndef _H_SERVER_
#define _H_SERVER_ 1

#include "corelib.h"
#include <sys/socket.h>

coroutine$ (void, ainit, {
  struct sockaddr_storage addr;
  socklen_t addrlen;

  int sockfd;
  int connfd;
});
int ainit (void *);

coroutine$ (void, aecho, {
  int connfd;

  byte buffer[4096];
  isz nr;
  isz nw;
});
int aecho (void *);

#endif /* _H_SERVER_ */
