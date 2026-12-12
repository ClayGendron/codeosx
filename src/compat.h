/*
 * compat.h - Portability shims for Mac OS X 10.0 through current macOS
 *
 * Every feature test in the program lives here, so the rest of the code
 * can assume one baseline: C89 plus the POSIX calls Mac OS X 10.0 had.
 *
 * Rules for the rest of the codebase:
 *   - Never use printf's %zu / %zd / %lld / %ll. Cast to unsigned long and use %lu.
 *   - Never use poll(). It is broken for ttys and devices on many macOS releases.
 *     Use select().
 *   - Never use getline, strndup, strnlen, dprintf, arc4random_buf,
 *     clock_gettime or the *at() family. They are missing before 10.7+.
 *   - Name resolution goes through gethostbyname() (always present).
 */

#ifndef COMPAT_H
#define COMPAT_H

#include <sys/types.h>
#include <sys/socket.h>

/*
 * socklen_t appeared in Mac OS X 10.2/10.3. Older headers use int.
 * Build with -DCOMPAT_NO_SOCKLEN_T on systems that lack it.
 */
#ifdef COMPAT_NO_SOCKLEN_T
typedef int socklen_t;
#endif

/* MSG_NOSIGNAL does not exist on Darwin; we ignore SIGPIPE globally instead. */
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* Mark a parameter as intentionally unused (portable, C89). */
#define COMPAT_UNUSED(x) ((void)(x))

#endif /* COMPAT_H */
