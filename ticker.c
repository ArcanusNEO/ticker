#include "ticker.h"

#if defined __linux__
#include "ticker/io_uring.inc"
#elif hasinclude$("sys/event.h")
#include "ticker/kqueue.inc"
#else
#error "io_uring or kqueue is required"
#endif

static void
dispatch (struct ticker *tk)
{
  xapr *nd = xlist$ (shift) (&tk->runq.entry, &tk->runq.prop);
  auto k = container_of (nd, struct corosuperblk, lentry);
  int (*f) (void *) = k->bindedfp;
  while (f && k)
    switch (f (k))
      {
      case 0:;
        return;
      case EINPROGRESS:;
        if ((k = k->kont))
          f = k->bindedfp;
        break;
      case ECHILD:;
        for (auto i = k; (i = i->kont);)
          xlist$ (push) (&i->lentry, &tk->nextq.entry, &tk->nextq.prop);
        break;
      case EIO:;
        {
          struct srqnod *srq = k->srq;
          if (srq)
            {
              io_prep (tk, srq);
              ++tk->pending;
              timer_insert (&tk->timer, srq);
            }
          else
            xlist$ (push) (&k->lentry, &tk->nextq.entry, &tk->nextq.prop);
          return;
        }
      case ETIMEDOUT:;
        {
          struct srqnod *srq = k->srq;
          if (srq)
            timer_insert (&tk->timer, srq);
          else
            xlist$ (push) (&k->lentry, &tk->runq.entry, &tk->runq.prop);
          return;
        }
      default:;
        f = coreject$ (k);
      }
}

static inline bool
ticker_done (struct ticker const *tk)
{
  return !tk->runq.entry && !tk->nextq.entry && !tk->timer && !tk->pending;
}

static descr
ticker_loop (struct ticker *tk, struct corosuperblk *root)
{
  xlist$ (push) (&root->lentry, &tk->runq.entry, &tk->runq.prop);
  for (;;)
    {
      while (tk->runq.entry && io_avail (tk))
        dispatch (tk);
      if (ticker_done (tk))
        return (descr){ 0 };
      descr result = io_wait (tk);
      if (result.ident)
        return result;
      result = timer_flush (tk);
      if (result.ident)
        return result;
      xlist$ (cat) (&tk->runq.entry, &tk->runq.prop, &tk->nextq.entry,
                    &tk->nextq.prop);
    }
}

descr
ticker (struct corosuperblk *root)
{
  smartptr struct ticker *tk = calloc (1, sizeof (*tk));
  if (!tk)
    return (descr){ .prop = HERE "calloc == null", .ident = ENOMEM };
  descr result = io_init (tk);
  if (result.ident)
    return result;
  result = ticker_loop (tk, root);
  io_deinit (tk);
  return result;
}
