#include "corelib.h"

void
presult (descr result)
{
  if (!result.prop && result.ident <= 0)
    return;
  flockfile (stderr);
  if (result.prop)
    puts (result.prop, stderr);
  if (result.ident > 0)
    {
      if (result.prop)
        puts (": ", stderr);
      puts (strerror (result.ident), stderr);
    }
  putc (EOL, stderr);
  funlockfile (stderr);
}
