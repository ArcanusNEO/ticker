#pragma once
#ifndef _H_CLOGGER_
#define _H_CLOGGER_ 1
#include "corelib.h"

#define LG_ERROR 0
#define LG_WARN 1
#define LG_INFO 2
#define LG_COUNT 3

extern char const *static$ (clogger_level_string)[LG_COUNT];
extern FILE *atomic static$ (clogger_level_stream)[LG_COUNT];

#define _P_clogger_(a)                                                        \
  choose$ (ipe$ (a), ({ puts (choose$ (ipe$ (a), a, ""), _M_ustream_); }),    \
           ({ puti (choose$ (ipe$ (a), 0, a), _M_ustream_); }))
#define _P_clogger_helper_(a, b)                                              \
  a;                                                                          \
  putc (' ', _M_ustream_);                                                    \
  _P_clogger_ (b);
#define _P_clogger_n_(a, ...)                                                 \
  do                                                                          \
    {                                                                         \
      __VA_OPT__ (fold$)                                                      \
      (__VA_OPT__ (_P_clogger_helper_, ) _P_clogger_ (a) __VA_OPT__ (, )      \
           __VA_ARGS__);                                                      \
    }                                                                         \
  while (0)
#define _P_clogger_do_log_(stream, level, ...)                                \
  do                                                                          \
    {                                                                         \
      flockfile (stream);                                                     \
      puts (__FILE__ ":" quote$ (__LINE__) ": ", stream);                     \
      puts (static$ (clogger_level_string)[level], stream);                   \
      puts (" [", stream);                                                    \
      puti (timestamp$ (CLOCK_REALTIME), stream);                             \
      puts ("] ", stream);                                                    \
      puts (__func__, stream);                                                \
      puts (": ", stream);                                                    \
      __VA_OPT__ (auto _M_ustream_ = stream);                                 \
      __VA_OPT__ (_P_clogger_n_ (__VA_ARGS__));                               \
      putc (EOL, stream);                                                     \
      funlockfile (stream);                                                   \
    }                                                                         \
  while (0)
#define _P_clogger_worker_(ulv, ust, level, ...)                              \
  ({                                                                          \
    auto ulv = (usz)(level);                                                  \
    if (ulv < LG_COUNT)                                                       \
      {                                                                       \
        auto ust = static$ (clogger_level_stream)[ulv];                       \
        if (ust)                                                              \
          _P_clogger_do_log_ (ust, ulv __VA_OPT__ (, ) __VA_ARGS__);          \
      }                                                                       \
  })
#define clogger(level, ...)                                                   \
  _P_clogger_worker_ (uniq$ (ulv), uniq$ (ust),                               \
                      level __VA_OPT__ (, ) __VA_ARGS__)

#define _P_clgredir_(ulv, level, stream)                                      \
  do                                                                          \
    {                                                                         \
      auto ulv = (usz)(level);                                                \
      if (ulv < LG_COUNT)                                                     \
        static$ (clogger_level_stream)[ulv] = stream;                         \
    }                                                                         \
  while (0)
#define clgredir(level, stream) _P_clgredir_ (uniq$ (ulv), level, stream)

#endif /* _H_CLOGGER_ */
