#include "clogger.h"

char const *static$ (clogger_level_string)[LG_COUNT]
    = { "error", "warning", "info" };
FILE *atomic static$ (clogger_level_stream)[LG_COUNT];

static inline __attribute__ ((__constructor__)) void
init ()
{
  for (usz i = 0; i < LG_COUNT; ++i)
    static$ (clogger_level_stream)[i] = stderr;
}
