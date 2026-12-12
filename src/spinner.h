/*
 * spinner.h - A spinner on the current line while something runs
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef SPINNER_H
#define SPINNER_H

/* Spinner on the current line (no-op when stdout is not a terminal). */
void spinner_start(const char *label);   /* NULL: a random phrase */
void spinner_stop(void);
void spinner_tick(void);                 /* safe to call often */

#endif /* SPINNER_H */
