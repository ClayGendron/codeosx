/*
 * config.h - Configuration management for CodeOSX
 *
 * Handles loading environment variables, validating API keys,
 * and setting default values for all configuration options.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef CONFIG_H
#define CONFIG_H

#define MAX_API_KEY_LEN 256
#define MAX_HOST_LEN 256
#define MAX_MODEL_LEN 128
#define MAX_PATH_LEN 512
#define MAX_AGENT_LEN 64

/* HTTP buffer sizes */
#define HTTP_SEND_BUF_SIZE    8192
#define HTTP_RECV_BUF_SIZE    65536

/* Error codes for HTTP/TLS operations */
#define COSX_OK              0
#define COSX_ERR_SOCKET      -1
#define COSX_ERR_TLS         -2
#define COSX_ERR_HTTP        -3
#define COSX_ERR_JSON        -4
#define COSX_ERR_API         -5
#define COSX_ERR_TIMEOUT     -6
#define COSX_ERR_CERT        -7
#define COSX_ERR_MEMORY      -8
#define COSX_ERR_IO          -9

/*
 * Configuration structure for CodeOSX
 */
typedef struct {
    char api_key[MAX_API_KEY_LEN];
    char api_host[MAX_HOST_LEN];
    int api_port;
    int use_https;
    char model[MAX_MODEL_LEN];
    int max_tokens;
    int prompt_caching;
    int max_iterations;
    char history_file[MAX_PATH_LEN];
    char session_db_path[MAX_PATH_LEN];
    char current_agent[MAX_AGENT_LEN];
    int debug;  /* Enable debug output to stderr */
} config_t;

/*
 * Loads configuration from environment variables.
 *
 * Reads ANTHROPIC_API_KEY, CODEOSX_* environment variables and
 * populates the config struct with values or defaults.
 *
 * @param config Pointer to config_t struct to populate
 * @return 0 on success, -1 if API key missing or invalid
 */
int config_load(config_t *config);

/*
 * Validates an API key format.
 *
 * Checks that the API key starts with "sk-ant-" and has
 * a minimum length.
 *
 * @param api_key The API key string to validate
 * @return 1 if valid, 0 if invalid
 */
int config_validate_api_key(const char *api_key);

#endif /* CONFIG_H */
