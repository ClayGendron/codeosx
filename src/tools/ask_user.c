/*
 * ask_user.c - ask_user tool: multiple-choice questions for the user
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "ask_user.h"
#include "ask_user_ui.h"
#include "../compat.h"
#include "../strpack.h"

#include <stdio.h>
#include <unistd.h>



static void tool_ask_user(const cJSON *input, const config_t *config, tool_result_t *out) {
    ask_state_t state;
    char *text;

    COMPAT_UNUSED(config);
    if (!isatty(0) || !isatty(1)) {
        tool_error(out, "ask_user is unavailable: not running in an interactive terminal. "
                        "Proceed with your best judgment and state your assumptions.");
        return;
    }
    if (ask_parse(input, &state) != 0) {
        tool_error(out, "Invalid input: expected {\"questions\": [{\"question\", "
                        "\"header\", \"options\": [{\"label\", \"description\"}], "
                        "\"multiSelect\"}]}");
        return;
    }
    if (ask_run(&state) != 0) {
        ask_free(&state);
        tool_error(out, "The user declined to answer. Ask what they would like to do instead.");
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
    "ask_user", S_ASK_USER_DESC, S_ASK_USER_SCHEMA, TOOL_READ_ONLY | TOOL_INTERACTIVE, tool_ask_user
};
