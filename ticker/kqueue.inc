#pragma once
#ifndef _INC_KQUEUE_TICKER_
#define _INC_KQUEUE_TICKER_ 1

#include "srq.h"
#include "timer.h"
#include <fcntl.h>
#include <sys/event.h>

#define KQUEUE_ENTRIES 4096

struct ticker
{
  struct srqnod *timer;
  descr runq, nextq;
  usz pending;
  int kqfd;
  int nchanges;
  struct kevent events[KQUEUE_ENTRIES];
};

#define KQ_SET_CASE(filter, coroutine, fdmbr, ev, flags)                      \
  EV_SET (ev, kf->fdmbr, EVFILT_##filter, flags, 0, 0, &kf->srq)

#define KQ_COMP_CASE(filter, coroutine, fdmbr, k, err, cancel)                \
  do                                                                          \
    {                                                                         \
      if (cancel)                                                             \
        KQ_SET_CASE (filter, coroutine, fdmbr, cancel,                        \
                     EV_DELETE | EV_RECEIPT);                                 \
      SRQ_COMP_CASE (filter, coroutine, fdmbr, k, err);                       \
    }                                                                         \
  while (0)

static inline i64
io_timeout (struct ticker *tk)
{
  if (tk->runq.entry || tk->nextq.entry)
    return 0;
  return timer_expiry (&tk->timer);
}

static inline bool
io_avail (struct ticker *tk)
{
  return tk->nchanges < KQUEUE_ENTRIES;
}

static inline void
io_prep (struct ticker *tk, struct srqnod *srq)
{
  struct kevent *ev = &tk->events[tk->nchanges++];
  SRQ_SWITCH (srq, KQ_SET_CASE, ev, EV_ADD | EV_ENABLE | EV_DISPATCH);
}

static inline xapr *
kq_comp (struct srqnod *srq, int err, struct kevent *cancel)
{
  struct corosuperblk *k;
  SRQ_SWITCH (srq, KQ_COMP_CASE, k, err, cancel);
  return &k->lentry;
}

static inline descr
kq_cancel (struct ticker *tk, int count)
{
  int n;
  do
    n = kevent (tk->kqfd, tk->events, count, tk->events, count, null);
  while (n < 0 && errno == EINTR);
  if (n < 0)
    return (descr){ .prop = HERE "kevent < 0", .ident = errno };
  for (int i = 0; i < n; ++i)
    {
      struct kevent *ev = &tk->events[i];
      if (ev->data && ev->data != ENOENT && ev->data != EBADF)
        return (descr){ .prop = HERE "kevent.data != 0", .ident = ev->data };
    }
  tk->pending -= count;
  return (descr){ 0 };
}

static inline descr
timer_flush (struct ticker *tk)
{
  if (!tk->timer)
    return (descr){ 0 };
  int i = 0;
  u64 now = monotimeus ();
  for (struct srqnod *srq;
       (srq = timer_next (&tk->timer)) && srq->deadline <= now;)
    {
      timer_remove (&tk->timer, srq);
      if (srq->op == SRQ_ASLEEP)
        {
          auto kf = container_of (srq, struct asleep, srq);
          xlist$ (push) (&kf->super$.lentry, &tk->runq.entry, &tk->runq.prop);
        }
      else
        {
          xapr *lentry = kq_comp (srq, -ECANCELED, &tk->events[i++]);
          xlist$ (push) (lentry, &tk->runq.entry, &tk->runq.prop);
          if (i >= KQUEUE_ENTRIES)
            {
              descr result = kq_cancel (tk, i);
              if (result.ident)
                return result;
              i = 0;
            }
        }
    }
  return i ? kq_cancel (tk, i) : (descr){ 0 };
}

static inline descr
io_wait (struct ticker *tk)
{
  i64 timeout = io_timeout (tk);
  struct timespec ts;
  if (timeout >= 0)
    {
      ts.tv_sec = timeout / 1000000ull;
      ts.tv_nsec = timeout % 1000000ull * 1000ull;
    }
  int n = kevent (tk->kqfd, tk->events, tk->nchanges, tk->events,
                  KQUEUE_ENTRIES, timeout < 0 ? null : &ts);
  if (n < 0 && errno != EINTR)
    return (descr){ .prop = HERE "kevent < 0", .ident = errno };
  tk->nchanges = 0;
  if (n > 0)
    tk->pending -= n;
  xapr *prev = null, *next = tk->nextq.entry;
  for (int i = 0; i < n; ++i)
    {
      struct kevent *ev = &tk->events[i];
      struct srqnod *srq = ev->udata;
      int err = ev->flags & EV_ERROR ? -(int)ev->data : -EAGAIN;
      timer_remove (&tk->timer, srq);
      xapr *lentry = kq_comp (srq, err, null);
      prev = xlist$ (ins) (lentry, prev, next, &tk->nextq.entry,
                           &tk->nextq.prop);
    }
  return (descr){ 0 };
}

static inline descr
io_init (struct ticker *tk)
{
#ifdef KQUEUE_CLOEXEC
  autofd int kqfd = kqueuex (KQUEUE_CLOEXEC);
  if (kqfd < 0)
    return (descr){ .prop = HERE "kqueuex < 0", .ident = errno };
#else
  autofd int kqfd = kqueue ();
  if (kqfd < 0)
    return (descr){ .prop = HERE "kqueue < 0", .ident = errno };
  if (fcntl (kqfd, F_SETFD, FD_CLOEXEC) < 0)
    return (descr){ .prop = HERE "fcntl < 0", .ident = errno };
#endif
  tk->kqfd = move (kqfd);
  return (descr){ 0 };
}

static inline void
io_deinit (struct ticker *tk)
{
  close (tk->kqfd);
}

#endif /* _INC_KQUEUE_TICKER_ */
