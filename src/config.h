/*
 * config.h - Configuration for CodeOSX (environment variables + flags)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef CONFIG_H
#define CONFIG_H

#define CODEOSX_VERSION "0.1.0-dev"

#define MAX_API_KEY_LEN 512
#define MAX_HOST_LEN 256
#define MAX_MODEL_LEN 128
#define MAX_PATH_LEN 1024

#define DEFAULT_MODEL           "opus"  /* a name: see config_model() */
#define DEFAULT_MAX_TOKENS      64000   /* streamed: long replies are fine */
#define DEFAULT_MAX_TOKENS_JSON 16000   /* CODEOSX_STREAM=0: one blocking read */
#define DEFAULT_EFFORT          "high"
#define DEFAULT_MAX_RETRIES     4
#define DEFAULT_TIMEOUT_S       600     /* idle: no bytes from the server for this long */
#define DEFAULT_BASH_WAIT_S     60
#define DEFAULT_COMPACT_AT      500000  /* input tokens, counted by the API */

/* config_t.fsync_mode: how the write and edit tools make data durable before the rename */
#define FILES_SYNC_NONE   0   /* fastest; a crash can leave a short file */
#define FILES_SYNC_FSYNC  1   /* fsync() (default) */
#define FILES_SYNC_FULL   2   /* F_FULLFSYNC on Mac OS X: also flushes the drive cache */

#define KEY_FROM_NONE    0      /* not found yet: see apikey_resolve() */
#define KEY_FROM_ENV     1      /* ANTHROPIC_API_KEY */
#define KEY_FROM_SAVED   2      /* saved earlier in the key file */
#define KEY_FROM_PROMPT  3      /* typed or pasted at startup, then saved */

typedef struct {
    char api_key[MAX_API_KEY_LEN];
    int api_key_source;     /* KEY_FROM_*: where api_key came from */
    char api_host[MAX_HOST_LEN];
    int api_port;
    int use_https;
    char model[MAX_MODEL_LEN];
    int max_tokens;
    char effort[8];         /* output_config.effort; "" lets the API choose */
    int max_retries;
    int timeout_s;
    int bash_wait_s;
    int tls_mode;           /* NET_TLS_*: CODEOSX_TLS=auto|system|pqpipe */
    char pqpipe[MAX_PATH_LEN];  /* CODEOSX_PQPIPE: pqpipe's full path, or "" to search */
    int fsync_mode;         /* FILES_SYNC_*: CODEOSX_FSYNC=0|1|full */
    int fallbacks;          /* server-side model fallback (CODEOSX_FALLBACKS) */
    int stream;             /* SSE streaming responses (CODEOSX_STREAM, default 1) */
    long compact_at;        /* input tokens that trigger server-side compaction; 0 off */
    int sub_agent;          /* started by a command of another CodeOSX (CODEOSX_SUB_AGENT) */
    int debug;              /* debug output to stderr (--debug) */
} config_t;

/*
 * Load configuration from the environment. Prints a helpful message to
 * stderr and returns -1 if something required is missing or invalid.
 */
int config_load(config_t *config);

/* Returns 1 if the key looks usable (non-empty, printable, no spaces). */
int config_validate_api_key(const char *api_key);

/* 1 if e is an effort level (low ... max); "default" becomes "" (send none). */
int config_effort_ok(char *e);

/* The effort levels, in order (NULL-terminated). */
extern const char *const config_efforts[];

/* The ids of the models offered: the newest of each family (NULL-terminated). */
extern const char *const config_models[];

/* Length of the name in a model id on that list ("opus" in "claude-opus-5-6"). */
int config_name_len(const char *id);

/* The id of the model called name (fable, opus, sonnet, haiku), or NULL. */
const char *config_model(const char *name);

#endif /* CONFIG_H */
