#pragma once
#ifndef _H_CORELIB_
#define _H_CORELIB_ 1
#include <cmacs.h>

#define skiptick()                                                            \
  do                                                                          \
    {                                                                         \
      $$.srq = null;                                                          \
      suspend$ (ETIMEDOUT);                                                   \
    }                                                                         \
  while (0)

void presult (struct descriptor result);

#endif /* _H_CORELIB_ */
