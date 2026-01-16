/*
 * ask_user.h - User interaction tool for CodeOSX
 *
 * Provides interactive question/answer functionality
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef ASK_USER_H
#define ASK_USER_H

/*
 * Ask user tool handler
 * Input: {"questions": [{"question": "...", "options": [...]}]}
 * Output: {"answers": {"question1": "answer1", ...}}
 */
char* tool_ask_user(const char *input_json, void *context);

#endif /* ASK_USER_H */
