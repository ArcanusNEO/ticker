#pragma once
#ifndef _INC_IO_URING_TICKER_
#define _INC_IO_URING_TICKER_ 1

#include "srq.h"
#include "timer.h"
#include <liburing.h>
#include <poll.h>

#define RING_ENTRIES 4096

struct ticker
{
  struct srqnod *timer;
  descr runq, nextq;
  usz pending;
  struct io_uring ring;
};

#define URING_PREP_CASE(filter, coroutine, fdmbr, sqe)                        \
  uring_prep_##coroutine (sqe, kf)

static inline void
uring_prep_aaccept (struct io_uring_sqe *sqe, struct aaccept *kf)
{
  io_uring_prep_accept (sqe, kf->sockfd, kf->addr, kf->addrlen,
                        SOCK_NONBLOCK | SOCK_CLOEXEC);
}
static inline void
uring_prep_arecv (struct io_uring_sqe *sqe, struct arecv *kf)
{
  usz len = kf->size - kf->offset;
  io_uring_prep_recv (sqe, kf->sockfd, memoff (kf->buffer, kf->offset),
                      min (len, INT32_MAX), kf->flags);
}
static inline void
uring_prep_asend (struct io_uring_sqe *sqe, struct asend *kf)
{
  usz len = kf->size - kf->offset;
  io_uring_prep_send (sqe, kf->sockfd, memoff (kf->buffer, kf->offset),
                      min (len, INT32_MAX), kf->flags);
}
static inline void
uring_prep_aconnect (struct io_uring_sqe *sqe, struct aconnect *kf)
{
  io_uring_prep_poll_add (sqe, kf->sockfd, POLLOUT);
}
static inline void
uring_prep_apoll (struct io_uring_sqe *sqe, struct apoll *kf)
{
  io_uring_prep_poll_add (sqe, kf->fd, kf->events);
}
static inline void
uring_prep_arecvfrom (struct io_uring_sqe *sqe, struct arecvfrom *kf)
{
  io_uring_prep_poll_add (sqe, kf->sockfd, POLLIN);
}
static inline void
uring_prep_asendto (struct io_uring_sqe *sqe, struct asendto *kf)
{
  io_uring_prep_poll_add (sqe, kf->sockfd, POLLOUT);
}

static inline descr
timer_flush (struct ticker *tk)
{
  if (!tk->timer)
    return (descr){ 0 };
  u64 now = monotimeus ();
  for (struct srqnod *srq;
       (srq = timer_next (&tk->timer)) && srq->deadline <= now;)
    {
      if (srq->op == SRQ_ASLEEP)
        {
          auto kf = container_of (srq, struct asleep, srq);
          xlist$ (push) (&kf->super$.lentry, &tk->runq.entry, &tk->runq.prop);
        }
      else
        {
          struct io_uring_sqe *sqe = io_uring_get_sqe (&tk->ring);
          if (!sqe)
            break;
          io_uring_prep_cancel (sqe, srq, 0);
          io_uring_sqe_set_data (sqe, null);
        }
      timer_remove (&tk->timer, srq);
    }
  return (descr){ 0 };
}

static inline bool
io_avail (struct ticker *tk)
{
  return io_uring_sq_space_left (&tk->ring) > 0;
}

static inline void
io_prep (struct ticker *tk, struct srqnod *srq)
{
  struct io_uring_sqe *sqe = io_uring_get_sqe (&tk->ring);
  if (!sqe)
    unreachable$ ();
  SRQ_SWITCH (srq, URING_PREP_CASE, sqe);
  io_uring_sqe_set_data (sqe, srq);
}

static inline bool
uring_busy (int ret)
{
  return ret == -EAGAIN || ret == -EBUSY;
}

static inline bool
uring_retry (int ret)
{
  return ret == -EINTR || uring_busy (ret);
}

static inline bool
uring_fatal (int ret)
{
  return ret < 0 && ret != -ETIME && !uring_retry (ret);
}

static inline descr
uring_reap (struct ticker *tk)
{
  struct io_uring *ring = &tk->ring;
  xapr *prev = null, *next = tk->nextq.entry;
  for (struct io_uring_cqe *cqe;;)
    {
      unsigned head, count = 0, completed = 0;
      io_uring_for_each_cqe (ring, head, cqe)
        {
          ++count;
          struct srqnod *srq = io_uring_cqe_get_data (cqe);
          if (srq)
            {
              ++completed;
              timer_remove (&tk->timer, srq);
              struct corosuperblk *k;
              SRQ_SWITCH (srq, SRQ_COMP_CASE, k, cqe->res);
              prev = xlist$ (ins) (&k->lentry, prev, next, &tk->nextq.entry,
                                   &tk->nextq.prop);
            }
        }
      if (count)
        tk->pending -= completed;
      io_uring_cq_advance (ring, count);
      if (!io_uring_cq_has_overflow (ring))
        return (descr){ 0 };
      int ret = io_uring_get_events (ring);
      if (ret < 0)
        {
          if (uring_retry (ret))
            return (descr){ 0 };
          return (descr){ .prop = HERE "io_uring_get_events < 0",
                          .ident = -ret };
        }
    }
  unreachable$ ();
}

static inline descr
uring_wait (struct ticker *tk, i64 timeout)
{
  if (timeout > 0)
    {
      struct __kernel_timespec ts = {
        .tv_sec = timeout / 1000000ull,
        .tv_nsec = timeout % 1000000ull * 1000ull,
      };
      struct io_uring_cqe *cqe;
      int ret
          = io_uring_submit_and_wait_timeout (&tk->ring, &cqe, 1, &ts, null);
      if (uring_fatal (ret))
        return (descr){
          .prop = HERE "io_uring_submit_and_wait_timeout < 0",
          .ident = -ret,
        };
      return (descr){ 0 };
    }
  int ret = io_uring_submit_and_wait (&tk->ring, timeout < 0);
  if (uring_fatal (ret))
    return (descr){ .prop = HERE "io_uring_submit_and_wait < 0",
                    .ident = -ret };
  return (descr){ 0 };
}

static inline i64
io_timeout (struct ticker *tk)
{
  if (io_uring_cq_ready (&tk->ring)
      || (tk->runq.entry ? io_avail (tk) : !!tk->nextq.entry))
    return 0;
  return timer_expiry (&tk->timer);
}

static inline descr
io_wait (struct ticker *tk)
{
  if (tk->runq.entry)
    {
      int ret = io_uring_submit (&tk->ring);
      if (uring_fatal (ret))
        return (descr){ .prop = HERE "io_uring_submit < 0", .ident = -ret };
    }
  descr result = uring_wait (tk, io_timeout (tk));
  if (result.ident)
    return result;
  return uring_reap (tk);
}

static inline descr
io_init (struct ticker *tk)
{
  static unsigned const setups[] = {
    IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_COOP_TASKRUN
        | IORING_SETUP_TASKRUN_FLAG,
    IORING_SETUP_COOP_TASKRUN | IORING_SETUP_TASKRUN_FLAG,
    0,
  };
  int ret;
  for (usz i = 0; i < countof (setups); ++i)
    {
      ret = io_uring_queue_init (RING_ENTRIES, &tk->ring, setups[i]);
      if (ret != -EINVAL)
        break;
    }
  if (ret < 0)
    return (descr){ .prop = HERE "io_uring_queue_init < 0", .ident = -ret };
  return (descr){ 0 };
}

static inline void
io_deinit (struct ticker *tk)
{
  io_uring_queue_exit (&tk->ring);
}

#endif /* _INC_IO_URING_TICKER_ */
