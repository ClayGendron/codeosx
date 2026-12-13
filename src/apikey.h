/*
 * apikey.h - Where the API key comes from, and saving it for next time
 *
 * Order: ANTHROPIC_API_KEY (never saved), then a saved key, then ask once
 * at startup and save what was typed. The saved key lives in
 * ~/.codeosx/api_key (mode 0600, like ~/.ssh keys), or in the file
 * CODEOSX_KEY_FILE names. It is not kept in the macOS Keychain: a rebuilt
 * binary has a new signature, and the Keychain then asks for the login
 * password at every start.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef APIKEY_H
#define APIKEY_H

#include "config.h"

/*
 * Fill config->api_key if config_load() did not. may_ask: prompt on the
 * terminal (input hidden) when nothing is saved. Returns 0, or -1 after
 * printing why there is no key.
 */
int apikey_resolve(config_t *config, int may_ask);

/* Remove the saved key (--logout). Returns 0, or -1 after printing why. */
int apikey_forget(void);

/* The key file's path, for messages. */
const char *apikey_store_name(void);

#endif /* APIKEY_H */
