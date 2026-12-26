#include "ticker.h"
#include "syslib.h"
#include <liburing.h>

#define RING_ENTRIES 4096

#define SRQ_CASE(node, op, type, ...)                                         \
  case op:                                                                    \
    {                                                                         \
      auto kf = container_of (node, struct type, srq);                        \
      __VA_ARGS__;                                                            \
    }                                                                         \
    break;
#define SRQ_SWITCH(node, X, ctx)                                              \
  switch ((node)->op)                                                         \
    {                                                                         \
      X (node, ctx, SRQ_AACCEPT, aaccept)                                     \
      X (node, ctx, SRQ_AREAD, aread)                                         \
      X (node, ctx, SRQ_AWRITE, awrite)                                       \
    default:                                                                  \
      unreachable$ ();                                                        \
    }
#define SRQ_CANCEL_CASE(node, owner, op, type)                                \
  SRQ_CASE (node, op, type, owner = &kf->super$)
#define SRQ_ADD_CASE(node, sqe, op, type)                                     \
  SRQ_CASE (node, op, type, uring_add_##type (sqe, kf))
#define SRQ_COMP_CASE(node, res, op, type)                                    \
  SRQ_CASE (node, op, type, kf->result$ = res)

static inline void
uring_add_aaccept (struct io_uring_sqe *sqe, struct aaccept *kf)
{
  io_uring_prep_accept (sqe, kf->sockfd, kf->addr, kf->addrlen,
                        SOCK_NONBLOCK | SOCK_CLOEXEC);
}
static inline void
uring_add_aread (struct io_uring_sqe *sqe, struct aread *kf)
{
  io_uring_prep_read (sqe, kf->fd, kf->buffer,
                      kf->size > UINT_MAX ? UINT_MAX : kf->size, -1);
}
static inline void
uring_add_awrite (struct io_uring_sqe *sqe, struct awrite *kf)
{
  usz len = kf->size - kf->offset;
  io_uring_prep_write (sqe, kf->fd, (byte const *)kf->buffer + kf->offset,
                       len > UINT_MAX ? UINT_MAX : len, -1);
}

static inline int
timer_compar (void const *lhs, void const *rhs)
{
  u64 l = ((struct srqnod const *)lhs)->deadline;
  u64 r = ((struct srqnod const *)rhs)->deadline;
  return (l > r) - (l < r);
}

static struct srqnod *
timer_next (struct srqnod **timer)
{
  struct srqnod *mn = *timer;
  if (!mn)
    return null;
  while (mn->left)
    mn = mn->left;
  *timer = bst$ (splay) (mn);
  return mn;
}

static i64
timer_expiry (struct srqnod **timer)
{
  if (!*timer)
    return -1;
  struct srqnod *srq = timer_next (timer);
  u64 now = monotimeus ();
  u64 delta = srq->deadline > now ? srq->deadline - now : 0;
  return delta > INT64_MAX ? INT64_MAX : delta;
}

static void
timer_flush (struct srqnod **timer, struct descriptor *runq,
             struct io_uring *ring)
{
  if (!*timer)
    return;
  u64 now = monotimeus ();
  for (struct srqnod *srq; (srq = timer_next (timer)) && srq->deadline <= now;)
    {
      if (srq->op == SRQ_ASLEEP)
        {
          auto kf = container_of (srq, struct asleep, srq);
          xlist$ (push) (&kf->super$.lentry, &runq->entry, &runq->prop);
        }
      else
        {
          struct io_uring_sqe *sqe = io_uring_get_sqe (ring);
          if (!sqe)
            break;
          void *owner;
          SRQ_SWITCH (srq, SRQ_CANCEL_CASE, owner);
          io_uring_prep_cancel (sqe, owner, 0);
          io_uring_sqe_set_data (sqe, null);
        }
      *timer = bst$ (rem) (srq);
      srq->deadline = 0;
    }
}

static int
uring_add (struct io_uring *ring, struct corosuperblk *k)
{
  struct srqnod *srq = k->srq;
  if (!srq)
    return -EINVAL;
  struct io_uring_sqe *sqe = io_uring_get_sqe (ring);
  if (!sqe)
    return -ENOSPC;
  SRQ_SWITCH (srq, SRQ_ADD_CASE, sqe);
  io_uring_sqe_set_data (sqe, k);
  return 0;
}

static void
uring_comp (struct corosuperblk *k, int res, struct descriptor *nextq,
            struct srqnod **timer)
{
  if (!k)
    return;
  struct srqnod *srq = k->srq;
  if (srq)
    {
      if (srq->deadline)
        {
          *timer = bst$ (rem) (srq);
          srq->deadline = 0;
        }
      if (res == -ECANCELED)
        res = -ETIMEDOUT;
      SRQ_SWITCH (srq, SRQ_COMP_CASE, res);
    }
  xlist$ (push) (&k->lentry, &nextq->entry, &nextq->prop);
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

static struct descriptor
uring_reap (struct io_uring *ring, struct descriptor *nextq,
            struct srqnod **timer)
{
  for (struct io_uring_cqe *cqe;;)
    {
      unsigned head, count = 0;
      io_uring_for_each_cqe (ring, head, cqe)
        {
          ++count;
          if (cqe->user_data != LIBURING_UDATA_TIMEOUT)
            uring_comp (io_uring_cqe_get_data (cqe), cqe->res, nextq, timer);
        }
      io_uring_cq_advance (ring, count);
      if (!io_uring_cq_has_overflow (ring))
        return (struct descriptor){ 0 };
      int ret = io_uring_get_events (ring);
      if (ret < 0)
        {
          if (uring_retry (ret))
            return (struct descriptor){ 0 };
          return (struct descriptor){ .prop = "io_uring_get_events < 0",
                                      .ident = -ret };
        }
    }
  unreachable$ ();
}

static void
dispatch (struct descriptor *runq, struct descriptor *nextq,
          struct io_uring *ring, struct srqnod **timer)
{
  xapr *nd = xlist$ (shift) (&runq->entry, &runq->prop);
  auto k = container_of (nd, struct corosuperblk, lentry);
  int (*f) (void *) = k->bindedfp;
  while (f && k)
    switch (f (k))
      {
      case 0:;
        k = null;
        break;
      case EINPROGRESS:;
        if ((k = k->kont))
          f = k->bindedfp;
        break;
      case ECHILD:;
        for (auto i = k; (i = i->kont);)
          xlist$ (push) (&i->lentry, &runq->entry, &runq->prop);
        break;
      case EIO:;
        switch (uring_add (ring, k))
          {
          case 0:;
            {
              struct srqnod *srq = k->srq;
              if (srq->deadline)
                *timer = bst$ (ins) (*timer, srq, timer_compar);
              k = null;
            }
            break;
          case -ENOSPC:;
            unreachable$ ();
          default:;
            f = coreject$ (k);
          }
        break;
      case ETIMEDOUT:;
        {
          struct srqnod *srq = k->srq;
          if (srq)
            *timer = bst$ (ins) (*timer, srq, timer_compar);
          else
            xlist$ (push) (&k->lentry, &nextq->entry, &nextq->prop);
          k = null;
        }
        break;
      default:;
        f = coreject$ (k);
      }
}

static struct descriptor
uring_wait (struct io_uring *ring, i64 timeout)
{
  if (timeout > 0)
    {
      struct __kernel_timespec ts = {
        .tv_sec = timeout / 1000000ull,
        .tv_nsec = timeout % 1000000ull * 1000ull,
      };
      struct io_uring_cqe *cqe;
      int ret = io_uring_submit_and_wait_timeout (ring, &cqe, 1, &ts, null);
      if (uring_fatal (ret))
        return (struct descriptor){ .prop
                                    = "io_uring_submit_and_wait_timeout < 0",
                                    .ident = -ret };
      return (struct descriptor){ 0 };
    }
  int ret = io_uring_submit_and_wait (ring, timeout < 0);
  if (uring_fatal (ret))
    return (struct descriptor){ .prop = "io_uring_submit_and_wait < 0",
                                .ident = -ret };
  return (struct descriptor){ 0 };
}

static i64
wait_timeout (struct io_uring *ring, struct descriptor const *runq,
              struct descriptor const *nextq, struct srqnod **timer)
{
  if (io_uring_cq_ready (ring)
      || (runq->entry ? !!io_uring_sq_space_left (ring) : !!nextq->entry))
    return 0;
  i64 timeout = timer_expiry (timer);
  if (timeout > 0 && !(ring->features & IORING_FEAT_EXT_ARG)
      && io_uring_sq_ready (ring))
    return 0;
  return timeout;
}

static struct descriptor
ticker_loop (struct io_uring *ring, struct corosuperblk *root)
{
  struct srqnod *timer = null;
  struct descriptor runq = { 0 }, nextq = { 0 };
  xlist$ (push) (&root->lentry, &runq.entry, &runq.prop);
  for (;; xlist$ (cat) (&runq.entry, &runq.prop, &nextq.entry, &nextq.prop))
    {
      while (runq.entry && io_uring_sq_space_left (ring))
        dispatch (&runq, &nextq, ring, &timer);
      if (runq.entry)
        {
          int ret = io_uring_submit (ring);
          if (uring_fatal (ret))
            return (struct descriptor){ .prop = "io_uring_submit < 0",
                                        .ident = -ret };
        }
      i64 timeout = wait_timeout (ring, &runq, &nextq, &timer);
      struct descriptor result = uring_wait (ring, timeout);
      if (result.ident)
        return result;
      result = uring_reap (ring, &nextq, &timer);
      if (result.ident)
        return result;
      timer_flush (&timer, &runq, ring);
    }
  unreachable$ ();
}

struct descriptor
ticker (struct corosuperblk *root)
{
  signal (SIGPIPE, SIG_IGN);
  static unsigned const setups[] = {
    IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_DEFER_TASKRUN
        | IORING_SETUP_TASKRUN_FLAG,
    IORING_SETUP_SINGLE_ISSUER | IORING_SETUP_COOP_TASKRUN
        | IORING_SETUP_TASKRUN_FLAG,
    IORING_SETUP_COOP_TASKRUN | IORING_SETUP_TASKRUN_FLAG,
    0,
  };
  struct io_uring ring;
  int ret;
  for (usz i = 0; i < countof (setups); ++i)
    {
      ret = io_uring_queue_init (RING_ENTRIES, &ring, setups[i]);
      if (ret != -EINVAL)
        break;
    }
  if (ret < 0)
    return (struct descriptor){ .prop = "io_uring_queue_init < 0",
                                .ident = -ret };
  struct descriptor result = ticker_loop (&ring, root);
  io_uring_queue_exit (&ring);
  return result;
}
