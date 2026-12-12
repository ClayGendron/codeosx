/*
 * config.c - Configuration for CodeOSX (environment variables + flags)
 *
 * Environment variables:
 *   ANTHROPIC_API_KEY        used first; otherwise a saved key, or ask (apikey.c)
 *   CODEOSX_KEY_FILE         save the key in this file instead of the default store
 *   CODEOSX_MODEL            default claude-opus-5-5
 *   CODEOSX_MAX_TOKENS       default 64000 (16000 with CODEOSX_STREAM=0)
 *   CODEOSX_EFFORT           default high: low, medium, high, xhigh, max, or
 *                            "default" to leave it to the API
 *   CODEOSX_MAX_ITERATIONS   default 50 (tool-use rounds per message)
 *   CODEOSX_MAX_RETRIES      default 4
 *   CODEOSX_TIMEOUT          default 600 (seconds of server silence before giving up)
 *   CODEOSX_BASH_TIMEOUT     default 120 (seconds per bash command)
 *   CODEOSX_CA_FILE          extra PEM trust anchors (falls back to SSL_CERT_FILE)
 *   CODEOSX_API_HOST         default api.anthropic.com
 *   CODEOSX_API_PORT         default 443 (80 when CODEOSX_USE_HTTPS=0)
 *   CODEOSX_USE_HTTPS        default 1; 0 is for local testing only
 *   CODEOSX_FSYNC            default 1 (fsync before rename); 0 none; full = F_FULLFSYNC
 *   CODEOSX_FALLBACKS        default 1: let the API fall back to another model
 *                            when the requested one is overloaded; 0 disables
 *   CODEOSX_COMPACT_AT       default 500000: the API summarises older turns once
 *                            a request's input reaches this many tokens (it
 *                            counts them, we never do); 0 disables, minimum 50000
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "config.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Printable ASCII, no spaces/control characters (no header injection). */
static int is_token(const char *s)
{
    if (s == NULL || *s == '\0') {
        return 0;
    }
    for (; *s; s++) {
        if ((unsigned char)*s <= 0x20 || (unsigned char)*s >= 0x7f) {
            return 0;
        }
    }
    return 1;
}

int config_validate_api_key(const char *api_key)
{
    return is_token(api_key) && strlen(api_key) >= 10
        && strlen(api_key) < MAX_API_KEY_LEN;
}

static int env_int(const char *name, int def, int min, int max)
{
    const char *v;
    char *end;
    long n;

    v = getenv(name);
    if (v == NULL || *v == '\0') {
        return def;
    }
    n = strtol(v, &end, 10);
    if (*end != '\0' || n < min || n > max) {
        fprintf(stderr, "Warning: ignoring invalid %s=%s (expected %d..%d)\n",
                name, v, min, max);
        return def;
    }
    return (int)n;
}

static int env_str(const char *name, const char *def, char *out, size_t size,
                   int must_be_token)
{
    const char *v;

    v = getenv(name);
    if (v == NULL || *v == '\0') {
        v = def;
    }
    if (strlen(v) >= size || (must_be_token && !is_token(v))) {
        fprintf(stderr, "Error: invalid %s\n", name);
        return -1;
    }
    util_strncpy_safe(out, v, size);
    return 0;
}

/* An effort level the API knows; "default" becomes "" (send none). */
static int valid_effort(char *e)
{
    static const char *const LEVELS[] = { "low", "medium", "high", "xhigh", "max", NULL };
    int i;

    if (strcmp(e, "default") == 0) {
        e[0] = '\0';
        return 1;
    }
    for (i = 0; LEVELS[i] != NULL; i++) {
        if (strcmp(e, LEVELS[i]) == 0) return 1;
    }
    return 0;
}

int config_load(config_t *config)
{
    const char *api_key;
    const char *ca;

    memset(config, 0, sizeof(*config));

    /* Without it, apikey_resolve() looks for a saved key or asks for one. */
    api_key = getenv("ANTHROPIC_API_KEY");
    if (api_key != NULL && *api_key != '\0') {
        if (!config_validate_api_key(api_key)) {
            fprintf(stderr, "Error: ANTHROPIC_API_KEY looks malformed "
                            "(it must be one word with no spaces or control characters).\n");
            return -1;
        }
        util_strncpy_safe(config->api_key, api_key, sizeof(config->api_key));
        config->api_key_source = KEY_FROM_ENV;
    }

    config->use_https = env_int("CODEOSX_USE_HTTPS", 1, 0, 1);
    if (env_str("CODEOSX_API_HOST", "api.anthropic.com", config->api_host,
                sizeof(config->api_host), 1) != 0) {
        return -1;
    }
    config->api_port = env_int("CODEOSX_API_PORT", config->use_https ? 443 : 80,
                               1, 65535);
    if (env_str("CODEOSX_MODEL", DEFAULT_MODEL, config->model,
                sizeof(config->model), 1) != 0) {
        return -1;
    }
    config->stream = env_int("CODEOSX_STREAM", 1, 0, 1);
    config->max_tokens = env_int("CODEOSX_MAX_TOKENS", config->stream ? DEFAULT_MAX_TOKENS
                                 : DEFAULT_MAX_TOKENS_JSON, 1, 128000);
    if (env_str("CODEOSX_EFFORT", DEFAULT_EFFORT, config->effort,
                sizeof(config->effort), 1) != 0 || !valid_effort(config->effort)) {
        fprintf(stderr, "Error: CODEOSX_EFFORT must be low, medium, high, xhigh, max "
                        "or default.\n");
        return -1;
    }
    config->max_iterations = env_int("CODEOSX_MAX_ITERATIONS",
                                     DEFAULT_MAX_ITERATIONS, 1, 10000);
    config->max_retries = env_int("CODEOSX_MAX_RETRIES", DEFAULT_MAX_RETRIES, 0, 20);
    config->timeout_s = env_int("CODEOSX_TIMEOUT", DEFAULT_TIMEOUT_S, 5, 86400);
    config->bash_timeout_s = env_int("CODEOSX_BASH_TIMEOUT",
                                     DEFAULT_BASH_TIMEOUT_S, 1, 86400);

    config->fallbacks = env_int("CODEOSX_FALLBACKS", 1, 0, 1);
    {
        const char *f = getenv("CODEOSX_FSYNC");
        config->fsync_mode = FILES_SYNC_FSYNC;
        if (f != NULL && strcmp(f, "0") == 0) config->fsync_mode = FILES_SYNC_NONE;
        else if (f != NULL && strcmp(f, "full") == 0) config->fsync_mode = FILES_SYNC_FULL;
    }
    config->compact_at = env_int("CODEOSX_COMPACT_AT", DEFAULT_COMPACT_AT, 0, 100000000);
    if (config->compact_at > 0 && config->compact_at < 50000) {
        config->compact_at = 50000;             /* the API's minimum trigger */
    }

    ca = getenv("CODEOSX_CA_FILE");
    if (ca == NULL || *ca == '\0') {
        ca = getenv("SSL_CERT_FILE");
    }
    if (ca != NULL) {
        util_strncpy_safe(config->ca_file, ca, sizeof(config->ca_file));
    }
    return 0;
}
