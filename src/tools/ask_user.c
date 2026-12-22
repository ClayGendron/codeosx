/*
 * ask_user.c - ask tool: multiple-choice questions for the user
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "ask_user.h"
#include "ask_user_ui.h"
#include "../compat.h"
#include "../strpack.h"

#include <stdio.h>
#include <unistd.h>



static void tool_ask(const cJSON *input, const config_t *config, tool_result_t *out) {
    ask_state_t state;
    char *text;

    COMPAT_UNUSED(config);
    if (!isatty(0) || !isatty(1)) {
        tool_error(out, str_get(S_M_ASK_NO_TTY));
        return;
    }
    if (ask_parse(input, &state) != 0) {
        tool_error(out, str_get(S_M_ASK_INPUT));
        return;
    }
    if (ask_run(&state) != 0) {
        ask_free(&state);
        tool_error(out, str_get(util_interrupted() ? S_M_CANCELED : S_M_ASK_DECLINED));
        return;
    }
    text = ask_answers_text(&state);
    ask_free(&state);
    if (text == NULL) {
        tool_error(out, "Out of memory");
        return;
    }
    tool_ok(out, text, "answered");
}

const tool_t TOOL_ASK_USER = {
    "ask", S_ASK_DESC, S_ASK_SCHEMA, TOOL_READ_ONLY | TOOL_INTERACTIVE, tool_ask
};
