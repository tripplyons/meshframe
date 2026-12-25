// What clang calls when a C++ exception passes. HarfBuzz is written to be compiled with
// -fno-exceptions, which Blood does not take, and nothing it calls throws, so these never run. They
// keep the C++ runtime out of the program, and being hidden they are not found by other libraries.
#include <stdlib.h>

#define NEVER __attribute__((visibility("hidden"), noreturn))

NEVER void __gxx_personality_v0(void) { abort(); }
NEVER void *__cxa_begin_catch(void *thrown) { (void)thrown; abort(); }
NEVER void _ZSt9terminatev(void) { abort(); }
