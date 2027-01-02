#pragma once
#ifndef _H_TIMER_TICKER_
#define _H_TIMER_TICKER_ 1

#include "syslib.h"

static inline int
timer_compar (struct srqnod const *a, struct srqnod const *b)
{
  return (a->deadline > b->deadline) - (a->deadline < b->deadline);
}

static inline void
timer_insert (struct srqnod **timer, struct srqnod *srq)
{
  if (srq->deadline)
    *timer = bst$ (ins) (*timer, srq, timer_compar);
}

static inline void
timer_remove (struct srqnod **timer, struct srqnod *srq)
{
  if (srq->deadline)
    {
      *timer = bst$ (rem) (srq);
      srq->deadline = 0;
    }
}

static inline struct srqnod *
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

static inline i64
timer_expiry (struct srqnod **timer)
{
  struct srqnod *srq = timer_next (timer);
  if (!srq)
    return -1;
  u64 now = monotimeus ();
  u64 delta = max (srq->deadline, now) - now;
  return min (delta, (u64)INT64_MAX);
}

#endif /* _H_TIMER_TICKER_ */
