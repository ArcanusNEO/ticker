#pragma once
#ifndef _H_SRQ_TICKER_
#define _H_SRQ_TICKER_ 1

#include "syslib.h"

#define SRQ_CASE(op, filter, iosrq, coroutine, fdmbr, X, ...)                 \
  case op:;                                                                   \
    {                                                                         \
      auto kf = container_of (iosrq, struct coroutine, srq);                  \
      X (filter, coroutine, fdmbr __VA_OPT__ (, ) __VA_ARGS__);               \
    }                                                                         \
    break;

#define _SRQ_SWITCH_(u, iosrq, ...)                                           \
  do                                                                          \
    {                                                                         \
      auto u = iosrq;                                                         \
      switch (u->op)                                                          \
        {                                                                     \
          SRQ_CASE (SRQ_AACCEPT, READ, u, aaccept, sockfd, __VA_ARGS__)       \
          SRQ_CASE (SRQ_ARECV, READ, u, arecv, sockfd, __VA_ARGS__)           \
          SRQ_CASE (SRQ_ASEND, WRITE, u, asend, sockfd, __VA_ARGS__)          \
          SRQ_CASE (SRQ_ACONNECT, WRITE, u, aconnect, sockfd, __VA_ARGS__)    \
          SRQ_CASE (SRQ_APOLLIN, READ, u, apoll, fd, __VA_ARGS__)             \
          SRQ_CASE (SRQ_APOLLOUT, WRITE, u, apoll, fd, __VA_ARGS__)           \
          SRQ_CASE (SRQ_ARECVFROM, READ, u, arecvfrom, sockfd, __VA_ARGS__)   \
          SRQ_CASE (SRQ_ASENDTO, WRITE, u, asendto, sockfd, __VA_ARGS__)      \
        default:;                                                             \
          unreachable$ ();                                                    \
        }                                                                     \
    }                                                                         \
  while (0)
#define SRQ_SWITCH(iosrq, ...) _SRQ_SWITCH_ (uniq$ (u), iosrq, __VA_ARGS__)

#define SRQ_COMP_CASE(filter, coroutine, fdmbr, container, result)            \
  do                                                                          \
    {                                                                         \
      (container) = (void *)kf;                                               \
      kf->result$ = result;                                                   \
    }                                                                         \
  while (0)

#endif /* _H_SRQ_TICKER_ */
