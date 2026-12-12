/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The default sanitizer options of the programs built by make asan (xmq and the
   testinternals), included once by the file with main. The variables ASAN_OPTIONS and
   UBSAN_OPTIONS are applied after these and can override them.

   exitcode=99                     A sanitizer error is not confused with the exit code 1
                                   that many tests expect from a failing command.
   strict_string_checks=1          The string arguments of strchr, strtol etc must be
                                   terminated, the parsers take start and stop pointers.
   detect_stack_use_after_return=1 A pointer to a local used after its function returned.
   detect_invalid_pointer_pairs=2  Comparing or subtracting pointers into different objects
                                   (with -fsanitize=pointer-compare,pointer-subtract).
   halt_on_error=1                 An undefined behaviour stops the program, instead of a
                                   message that a test with stderr thrown away never sees.
*/

#ifndef XMQ_SANITIZER_OPTIONS_H
#define XMQ_SANITIZER_OPTIONS_H

#if defined(__SANITIZE_ADDRESS__)
#define XMQ_ASAN_BUILD
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define XMQ_ASAN_BUILD
#endif
#endif

#ifdef XMQ_ASAN_BUILD

const char *__asan_default_options(void);
const char *__ubsan_default_options(void);

const char *__asan_default_options(void)
{
    return "exitcode=99:strict_string_checks=1:detect_stack_use_after_return=1:detect_invalid_pointer_pairs=2";
}

const char *__ubsan_default_options(void)
{
    return "exitcode=99:halt_on_error=1:print_stacktrace=1";
}

#endif

#endif
