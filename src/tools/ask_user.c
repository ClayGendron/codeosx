/*
 * ask_user.c - ask_user tool: multiple-choice questions for the user
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "ask_user.h"
#include "ask_user_ui.h"
#include "../compat.h"

#include <stdio.h>
#include <unistd.h>

const char *ASK_USER_DESC =
    "Ask the user 1-4 multiple-choice questions when a decision is genuinely "
    "theirs to make and cannot be resolved from the request or the code. "
    "Each question has 2-4 options; the user can also type their own answer.";

const char *ASK_USER_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"questions\":{"
            "\"type\":\"array\","
            "\"description\":\"Questions to ask the user (1-4 questions)\","
            "\"items\":{"
                "\"type\":\"object\","
                "\"properties\":{"
                    "\"question\":{"
                        "\"type\":\"string\","
                        "\"description\":\"The complete question to ask\""
                    "},"
                    "\"header\":{"
                        "\"type\":\"string\","
                        "\"description\":\"Short label (max 12 chars) for the question\""
                    "},"
                    "\"multiSelect\":{"
                        "\"type\":\"boolean\","
                        "\"description\":\"Allow multiple options to be selected\","
                        "\"default\":false"
                    "},"
                    "\"options\":{"
                        "\"type\":\"array\","
                        "\"description\":\"Available choices (2-4 options)\","
                        "\"items\":{"
                            "\"type\":\"object\","
                            "\"properties\":{"
                                "\"label\":{"
                                    "\"type\":\"string\","
                                    "\"description\":\"Display text for this option (1-5 words)\""
                                "},"
                                "\"description\":{"
                                    "\"type\":\"string\","
                                    "\"description\":\"Explanation of what this option means\""
                                "}"
                            "},"
                            "\"required\":[\"label\",\"description\"]"
                        "},"
                        "\"minItems\":2,"
                        "\"maxItems\":4"
                    "}"
                "},"
                "\"required\":[\"question\",\"header\",\"options\",\"multiSelect\"]"
            "},"
            "\"minItems\":1,"
            "\"maxItems\":4"
        "}"
    "},"
    "\"required\":[\"questions\"]"
    "}";

void tool_ask_user(const cJSON *input, const config_t *config, tool_result_t *out) {
    ui_state_t state;
    char *text;

    COMPAT_UNUSED(config);
    if (!isatty(0) || !isatty(1)) {
        tool_error(out, "ask_user is unavailable: not running in an interactive terminal. "
                        "Proceed with your best judgment and state your assumptions.");
        return;
    }
    if (parse_questions(input, &state) != 0) {
        tool_error(out, "Invalid input: expected {\"questions\": [{\"question\", "
                        "\"header\", \"options\": [{\"label\", \"description\"}], "
                        "\"multiSelect\"}]}");
        return;
    }
    if (run_interactive_ui(&state) != 0) {
        free_ui_state(&state);
        tool_error(out, "The user declined to answer. Ask what they would like to do instead.");
        return;
    }
    text = build_answers_text(&state);
    free_ui_state(&state);
    if (text == NULL) {
        tool_error(out, "Out of memory");
        return;
    }
    tool_ok(out, text, "Answered");
}
