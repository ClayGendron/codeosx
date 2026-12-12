/*
 * apikey.c - Where the API key comes from, and saving it for next time
 *
 * Compatible with: Mac OS X 10.0+ (C89). The Keychain store needs 10.6
 * (SecItem API); builds for older systems use the key file.
 */

#include "apikey.h"
#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

#if defined(__APPLE__) && defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__)
#if __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ >= 1060
#define APIKEY_KEYCHAIN 1
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif
#endif

#define KC_SERVICE "codeosx"
#define KC_ACCOUNT "anthropic-api-key"

static char g_path[1024];

/* Results of the store functions. */
#define FOUND     1
#define NONE      0
#define FAILED   -1

/* ------------------------------------------------------------------ */
/* Key file                                                            */
/* ------------------------------------------------------------------ */

static int use_file(void)
{
#ifdef APIKEY_KEYCHAIN
    const char *f = getenv("CODEOSX_KEY_FILE");
    return f != NULL && *f != '\0';
#else
    return 1;
#endif
}

/* The key file's path; *own_dir is 1 for the default (we create the dir). */
static const char *key_path(int *own_dir)
{
    const char *f = getenv("CODEOSX_KEY_FILE");
    const char *home;

    *own_dir = 0;
    if (f != NULL && *f != '\0') {
        util_strncpy_safe(g_path, f, sizeof(g_path));
        return g_path;
    }
    home = getenv("HOME");
    if (home == NULL || *home == '\0') {
        struct passwd *pw = getpwuid(getuid());
        home = pw != NULL ? pw->pw_dir : NULL;
    }
    if (home == NULL) return NULL;
    snprintf(g_path, sizeof(g_path), "%s/.codeosx/api_key", home);
    *own_dir = 1;
    return g_path;
}

static void trim(char *s)
{
    size_t n = strlen(s);
    size_t i = 0;

    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' '
                     || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i > 0) memmove(s, s + i, n - i + 1);
}

static int file_load(char *out, size_t size)
{
    int own_dir;
    const char *path = key_path(&own_dir);
    struct stat st;
    ssize_t n;
    int fd;

    if (path == NULL) return NONE;
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        if (errno == ENOENT) return NONE;
        fprintf(stderr, "Warning: cannot read %s: %s\n", path, strerror(errno));
        return FAILED;
    }
    /* Like ssh: a key others can read is not trusted. */
    if (fstat(fd, &st) != 0 || st.st_uid != getuid() || (st.st_mode & 077) != 0) {
        fprintf(stderr, "Warning: ignoring %s: it must belong to you and be readable "
                        "only by you (chmod 600 %s)\n", path, path);
        close(fd);
        return FAILED;
    }
    n = read(fd, out, size - 1);
    close(fd);
    if (n <= 0) return NONE;
    out[n] = '\0';
    trim(out);
    return out[0] != '\0' ? FOUND : NONE;
}

static int file_save(const char *key, char *err, size_t err_size)
{
    int own_dir;
    const char *path = key_path(&own_dir);
    char tmp[1100];
    size_t len = strlen(key);
    int fd;
    int ok;

    if (path == NULL) {
        snprintf(err, err_size, "no home directory");
        return -1;
    }
    if (own_dir) {
        char dir[1024];
        char *slash;
        util_strncpy_safe(dir, path, sizeof(dir));
        slash = strrchr(dir, '/');
        if (slash != NULL) *slash = '\0';
        if (mkdir(dir, 0700) != 0 && errno != EEXIST) {
            snprintf(err, err_size, "%s: %s", dir, strerror(errno));
            return -1;
        }
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    unlink(tmp);
    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        snprintf(err, err_size, "%s: %s", tmp, strerror(errno));
        return -1;
    }
    ok = util_write_all(fd, key, len) == 0 && util_write_all(fd, "\n", 1) == 0
         && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok || rename(tmp, path) != 0) {
        snprintf(err, err_size, "%s: %s", path, strerror(errno));
        unlink(tmp);
        return -1;
    }
    return 0;
}

static int file_delete(void)
{
    int own_dir;
    const char *path = key_path(&own_dir);

    if (path == NULL) return NONE;
    if (unlink(path) == 0) return FOUND;
    if (errno == ENOENT) return NONE;
    fprintf(stderr, "Error: cannot remove %s: %s\n", path, strerror(errno));
    return FAILED;
}

/* ------------------------------------------------------------------ */
/* macOS Keychain                                                      */
/* ------------------------------------------------------------------ */

#ifdef APIKEY_KEYCHAIN

static CFMutableDictionaryRef kc_query(void)
{
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (q == NULL) return NULL;
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR(KC_SERVICE));
    CFDictionarySetValue(q, kSecAttrAccount, CFSTR(KC_ACCOUNT));
    return q;
}

static int kc_load(char *out, size_t size)
{
    CFMutableDictionaryRef q = kc_query();
    CFTypeRef res = NULL;
    OSStatus st;
    CFIndex len;

    if (q == NULL) return FAILED;
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    st = SecItemCopyMatching(q, &res);
    CFRelease(q);
    if (st == errSecItemNotFound) return NONE;
    if (st != errSecSuccess || res == NULL || CFGetTypeID(res) != CFDataGetTypeID()) {
        if (res != NULL) CFRelease(res);
        fprintf(stderr, "Warning: could not read the API key from the Keychain "
                        "(error %ld)\n", (long)st);
        return FAILED;
    }
    len = CFDataGetLength((CFDataRef)res);
    if (len <= 0 || (size_t)len >= size) {
        CFRelease(res);
        return NONE;
    }
    memcpy(out, CFDataGetBytePtr((CFDataRef)res), (size_t)len);
    out[len] = '\0';
    CFRelease(res);
    trim(out);
    return out[0] != '\0' ? FOUND : NONE;
}

static int kc_save(const char *key, char *err, size_t err_size)
{
    CFMutableDictionaryRef q = kc_query();
    CFDataRef data;
    OSStatus st;

    if (q == NULL) {
        snprintf(err, err_size, "out of memory");
        return -1;
    }
    SecItemDelete(q);                   /* replace any older key */
    data = CFDataCreate(NULL, (const UInt8 *)key, (CFIndex)strlen(key));
    if (data == NULL) {
        CFRelease(q);
        snprintf(err, err_size, "out of memory");
        return -1;
    }
    CFDictionarySetValue(q, kSecValueData, data);
    CFDictionarySetValue(q, kSecAttrLabel, CFSTR("CodeOSX: Anthropic API key"));
    st = SecItemAdd(q, NULL);
    CFRelease(data);
    CFRelease(q);
    if (st != errSecSuccess) {
        snprintf(err, err_size, "Keychain error %ld", (long)st);
        return -1;
    }
    return 0;
}

static int kc_delete(void)
{
    CFMutableDictionaryRef q = kc_query();
    OSStatus st;

    if (q == NULL) return FAILED;
    st = SecItemDelete(q);
    CFRelease(q);
    if (st == errSecSuccess) return FOUND;
    if (st == errSecItemNotFound) return NONE;
    fprintf(stderr, "Error: could not remove the key from the Keychain (error %ld)\n",
            (long)st);
    return FAILED;
}

#endif /* APIKEY_KEYCHAIN */

/* ------------------------------------------------------------------ */
/* Store dispatch                                                      */
/* ------------------------------------------------------------------ */

static int store_load(char *out, size_t size)
{
#ifdef APIKEY_KEYCHAIN
    if (!use_file()) return kc_load(out, size);
#endif
    return file_load(out, size);
}

static int store_save(const char *key, char *err, size_t err_size)
{
#ifdef APIKEY_KEYCHAIN
    if (!use_file()) return kc_save(key, err, err_size);
#endif
    return file_save(key, err, err_size);
}

static int store_delete(void)
{
#ifdef APIKEY_KEYCHAIN
    if (!use_file()) return kc_delete();
#endif
    return file_delete();
}

const char *apikey_store_name(void)
{
    int own_dir;
    const char *path;

    if (!use_file()) return "the macOS Keychain";
    path = key_path(&own_dir);
    return path != NULL ? path : "~/.codeosx/api_key";
}

/* ------------------------------------------------------------------ */
/* Asking                                                              */
/* ------------------------------------------------------------------ */

/* Read one line with echo off. Returns 0, or -1 on EOF / Ctrl-C. */
static int read_hidden(const char *prompt, char *buf, size_t size)
{
    struct termios old;
    struct termios quiet;
    int have = tcgetattr(0, &old) == 0;
    int ok;

    /*
     * Echo off before the prompt appears, and never TCSAFLUSH: that drops
     * input already typed, so a fast paste would be lost and we would wait.
     */
    if (have) {
        quiet = old;
        quiet.c_lflag &= ~(tcflag_t)ECHO;
        tcsetattr(0, TCSANOW, &quiet);
    }
    fputs(prompt, stdout);
    fflush(stdout);
    ok = fgets(buf, (int)size, stdin) != NULL && !util_interrupted();
    if (have) tcsetattr(0, TCSANOW, &old);
    fputs("\n", stdout);
    if (!ok) {
        clearerr(stdin);
        return -1;
    }
    trim(buf);
    return 0;
}

static int ask(config_t *config)
{
    char buf[MAX_API_KEY_LEN + 64];
    char err[1400];
    int tries;

    printf("\nCodeOSX needs an Anthropic API key. Create one in the Claude Console\n"
           "under API keys, then paste it here. It is saved in %s,\n"
           "so this happens once. (ANTHROPIC_API_KEY, when set, is used instead.)\n\n",
           apikey_store_name());
    for (tries = 0; tries < 3; tries++) {
        if (read_hidden("API key (input hidden; Enter to quit): ", buf, sizeof(buf)) != 0
            || buf[0] == '\0') {
            memset(buf, 0, sizeof(buf));
            fprintf(stderr, "No API key entered.\n");
            return -1;
        }
        if (config_validate_api_key(buf)) break;
        printf("That does not look like an API key (one word, no spaces). Try again.\n");
    }
    if (tries == 3) {
        memset(buf, 0, sizeof(buf));
        return -1;
    }
    util_strncpy_safe(config->api_key, buf, sizeof(config->api_key));
    config->api_key_source = KEY_FROM_PROMPT;
    if (store_save(buf, err, sizeof(err)) == 0) {
        printf("Saved in %s. To remove it: codeosx --logout\n", apikey_store_name());
    } else {
        printf("Could not save the key (%s); using it for this session only.\n", err);
    }
    memset(buf, 0, sizeof(buf));
    return 0;
}

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

int apikey_resolve(config_t *config, int may_ask)
{
    char buf[MAX_API_KEY_LEN + 64];
    int r;

    if (config->api_key_source != KEY_FROM_NONE) return 0;   /* environment */

    r = store_load(buf, sizeof(buf));
    if (r == FOUND) {
        if (config_validate_api_key(buf)) {
            util_strncpy_safe(config->api_key, buf, sizeof(config->api_key));
            config->api_key_source = KEY_FROM_SAVED;
            memset(buf, 0, sizeof(buf));
            return 0;
        }
        fprintf(stderr, "Warning: the key saved in %s looks malformed; ignoring it.\n",
                apikey_store_name());
    }
    memset(buf, 0, sizeof(buf));
    if (may_ask && isatty(0) && isatty(1)) {
        return ask(config);
    }
    fprintf(stderr, "Error: no API key. Set ANTHROPIC_API_KEY, or run codeosx once in a\n"
                    "terminal to save one.\n");
    return -1;
}

int apikey_forget(void)
{
    int r = store_delete();

    if (r == FOUND) {
        printf("Removed the API key saved in %s.\n", apikey_store_name());
    } else if (r == NONE) {
        printf("No API key is saved in %s.\n", apikey_store_name());
    }
    return r == FAILED ? -1 : 0;
}
