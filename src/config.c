/*
 * config.c - Configuration for CodeOSX (environment variables + flags)
 *
 * Environment variables:
 *   ANTHROPIC_API_KEY        used first; otherwise a saved key, or ask (apikey.c)
 *   CODEOSX_KEY_FILE         save the key in this file instead of the default store
 *   CODEOSX_MODEL            default opus: fable, opus, sonnet, haiku, or a model id
 *   CODEOSX_MAX_TOKENS       default 64000 (16000 with CODEOSX_STREAM=0)
 *   CODEOSX_EFFORT           default high: low, medium, high, xhigh, max, or
 *                            "default" to leave it to the API
 *   CODEOSX_MAX_RETRIES      default 4
 *   CODEOSX_TIMEOUT          default 600 (seconds of server silence before giving up)
 *   CODEOSX_BASH_WAIT        default 60 (seconds until a command goes on in the background)
 *   CODEOSX_TLS              default auto: the system's TLS, then pqpipe if the
 *                            system's cannot reach the server; system; pqpipe
 *   CODEOSX_PQPIPE           pqpipe's full path (default: search PATH,
 *                            /usr/local/bin, /opt/homebrew/bin)
 *   CODEOSX_API_HOST         default api.anthropic.com
 *   CODEOSX_API_PORT         default 443 (80 when CODEOSX_USE_HTTPS=0)
 *   CODEOSX_USE_HTTPS        default 1; 0 is for local testing only
 *   CODEOSX_FSYNC            default 1 (fsync before rename); 0 none; full = F_FULLFSYNC
 *   CODEOSX_SUB_AGENT        set by CodeOSX for the commands it runs
 *   CODEOSX_FALLBACKS        default 1: let the API fall back to another model
 *                            when the model declines a request; 0 disables
 *   CODEOSX_COMPACT_AT       default 500000: the API summarises older turns once
 *                            a request's input reaches this many tokens (it
 *                            counts them, we never do); 0 disables, minimum 50000
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "config.h"
#include "util.h"
#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *const config_efforts[] = { "low", "medium", "high", "xhigh", "max", NULL };

/* One of each family, its newest: the only place that says which that is. */
const char *const config_models[] = {
    "claude-fable-5-2", "claude-opus-5-6", "claude-sonnet-5-6", "claude-haiku-5-5", NULL
};

int config_name_len(const char *id)
{
    return (int)strcspn(id + 7, "-");
}

const char *config_model(const char *name)
{
    size_t n = strlen(name);
    int i;

    for (i = 0; config_models[i] != NULL; i++) {
        if ((size_t)config_name_len(config_models[i]) == n
            && strncasecmp(config_models[i] + 7, name, n) == 0) {
            break;
        }
    }
    return config_models[i];
}

/* Printable ASCII, no spaces/control characters (no header injection). */
static int is_token(const char *s)
{
    if (*s == '\0') return 0;
    for (; *s; s++) {
        if ((unsigned char)*s <= 0x20 || (unsigned char)*s >= 0x7f) return 0;
    }
    return 1;
}

int config_validate_api_key(const char *api_key)
{
    size_t n = strlen(api_key);
    return is_token(api_key) && n >= 10 && n < MAX_API_KEY_LEN;
}

/* getenv("CODEOSX_" name); NULL if unset or empty. full gets the whole name. */
static const char *env(const char *name, char *full)
{
    const char *v;

    strcpy(full, "CODEOSX_");
    strcat(full, name);
    v = getenv(full);
    return v != NULL && *v != '\0' ? v : NULL;
}

static long env_int(const char *name, long def, long min, long max)
{
    char full[32];
    const char *v = env(name, full);
    char *end;
    long n;

    if (v == NULL) return def;
    n = strtol(v, &end, 10);
    if (*end != '\0' || n < min || n > max) {
        fprintf(stderr, "Warning: ignoring invalid %s=%s (expected %ld..%ld)\n",
                full, v, min, max);
        return def;
    }
    return n;
}

static int env_str(const char *name, const char *def, char *out, size_t size)
{
    char full[32];
    const char *v = env(name, full);

    if (v == NULL) v = def;
    if (strlen(v) >= size || !is_token(v)) {
        fprintf(stderr, "Error: invalid %s\n", full);
        return -1;
    }
    strcpy(out, v);
    return 0;
}

/* An effort level the API knows; "default" becomes "" (send none). */
int config_effort_ok(char *e)
{
    int i;

    if (strcmp(e, "default") == 0) {
        e[0] = '\0';
        return 1;
    }
    for (i = 0; config_efforts[i] != NULL; i++) {
        if (strcmp(e, config_efforts[i]) == 0) return 1;
    }
    return 0;
}

int config_load(config_t *c)
{
    const char *v;
    char full[32];

    memset(c, 0, sizeof(*c));

    /* Without it, apikey_resolve() looks for a saved key or asks for one. */
    v = getenv("ANTHROPIC_API_KEY");
    if (v != NULL && *v != '\0') {
        if (!config_validate_api_key(v)) {
            fprintf(stderr, "Error: ANTHROPIC_API_KEY looks malformed "
                            "(it must be one word with no spaces or control characters).\n");
            return -1;
        }
        strcpy(c->api_key, v);
        c->api_key_source = KEY_FROM_ENV;
    }

    c->sub_agent = getenv("CODEOSX_SUB_AGENT") != NULL;
    c->use_https = (int)env_int("USE_HTTPS", 1, 0, 1);
    if (env_str("API_HOST", "api.anthropic.com", c->api_host, sizeof(c->api_host)) != 0) {
        return -1;
    }
    c->api_port = (int)env_int("API_PORT", c->use_https ? 443 : 80, 1, 65535);
    if (env_str("MODEL", DEFAULT_MODEL, c->model, sizeof(c->model)) != 0) return -1;
    if ((v = config_model(c->model)) != NULL) strcpy(c->model, v);
    c->stream = (int)env_int("STREAM", 1, 0, 1);
    c->max_tokens = (int)env_int("MAX_TOKENS", c->stream ? DEFAULT_MAX_TOKENS
                                 : DEFAULT_MAX_TOKENS_JSON, 1, 128000);
    if (env_str("EFFORT", DEFAULT_EFFORT, c->effort, sizeof(c->effort)) != 0
        || !config_effort_ok(c->effort)) {
        fprintf(stderr, "Error: CODEOSX_EFFORT must be low, medium, high, xhigh, max "
                        "or default.\n");
        return -1;
    }
    c->max_retries = (int)env_int("MAX_RETRIES", DEFAULT_MAX_RETRIES, 0, 20);
    c->timeout_s = (int)env_int("TIMEOUT", DEFAULT_TIMEOUT_S, 5, 86400);
    c->bash_wait_s = (int)env_int("BASH_WAIT", DEFAULT_BASH_WAIT_S, 1, 86400);
    c->fallbacks = (int)env_int("FALLBACKS", 1, 0, 1);
    c->fsync_mode = FILES_SYNC_FSYNC;
    if ((v = getenv("CODEOSX_FSYNC")) != NULL) {
        if (strcmp(v, "0") == 0) c->fsync_mode = FILES_SYNC_NONE;
        else if (strcmp(v, "full") == 0) c->fsync_mode = FILES_SYNC_FULL;
    }
    c->compact_at = env_int("COMPACT_AT", DEFAULT_COMPACT_AT, 0, 100000000);
    if (c->compact_at > 0 && c->compact_at < 50000) {
        c->compact_at = 50000;                  /* the API's minimum trigger */
    }

    v = env("TLS", full);
    c->tls_mode = NET_TLS_AUTO;
    if (v != NULL && strcmp(v, "auto") != 0) {
        if (strcmp(v, "system") == 0) c->tls_mode = NET_TLS_SYSTEM;
        else if (strcmp(v, "pqpipe") == 0) c->tls_mode = NET_TLS_PQPIPE;
        else {
            fprintf(stderr, "Error: CODEOSX_TLS must be auto, system or pqpipe.\n");
            return -1;
        }
    }
    v = env("PQPIPE", full);
    if (v != NULL) util_strncpy_safe(c->pqpipe, v, sizeof(c->pqpipe));
    return 0;
}
