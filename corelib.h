#pragma once
#ifndef _H_CORELIB_
#define _H_CORELIB_ 1
#include <cmacs.h>

#if !defined _REENTRANT || macro$(PLATFORM) == macro$(UNKNOWN)
#define flockfile (void)
#define funlockfile (void)
#elif macro$(PLATFORM) == macro$(WINDOWS)
#define flockfile _lock_file
#define funlockfile _unlock_file
#endif

#define HERE __FILE__ ":" quote$ (__LINE__) ": "

#define skiptick()                                                            \
  do                                                                          \
    {                                                                         \
      $$.srq = null;                                                          \
      suspend$ (EIO);                                                         \
    }                                                                         \
  while (0)

static inline void *
memoff (void const *ptr, usz off)
{
  return ptr ? (byte *)ptr + off : null;
}

void presult (descr result);

#endif /* _H_CORELIB_ */
