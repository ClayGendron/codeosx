/*
 * apikey.c - Where the API key comes from, and saving it for next time
 *
 * Compatible with: Mac OS X 10.0+ (C89)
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

static char g_path[1024];
static int g_own_dir;       /* the default path: we create its directory */

/* ------------------------------------------------------------------ */
/* Key file                                                            */
/* ------------------------------------------------------------------ */

static const char *key_path(void)
{
    const char *f = getenv("CODEOSX_KEY_FILE");
    const char *home;

    g_own_dir = 0;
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
    g_own_dir = 1;
    return g_path;
}

const char *apikey_store_name(void)
{
    const char *path = key_path();
    return path != NULL ? path : "~/.codeosx/api_key";
}

static void trim(char *s)
{
    size_t n = strlen(s);
    size_t i = 0;

    while (n > 0 && strchr("\n\r \t", s[n - 1]) != NULL) s[--n] = '\0';
    while (s[i] == ' ' || s[i] == '\t') i++;
    memmove(s, s + i, n - i + 1);
}

/* Save the key (temporary file, then rename) and say how it went. */
static void save_key(const char *key)
{
    char tmp[1100];
    const char *path = key_path();
    const char *what = tmp;
    const char *sep = ": ";
    const char *why;
    char *slash;
    int fd;
    int ok;
    int e;

    if (path == NULL) {
        what = "no home directory";
        sep = why = "";
        goto fail;
    }
    strcpy(tmp, path);
    if (g_own_dir) {
        slash = strrchr(tmp, '/');
        if (slash != NULL) *slash = '\0';
        if (mkdir(tmp, 0700) != 0 && errno != EEXIST) goto failed;
    }
    sprintf(tmp, "%s.tmp", path);
    unlink(tmp);
    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) goto failed;
    ok = util_write_all(fd, key, strlen(key)) == 0 && util_write_all(fd, "\n", 1) == 0
         && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (ok && rename(tmp, path) == 0) {
        printf("Saved in %s. To remove it: codeosx --logout\n", path);
        return;
    }
    e = errno;
    unlink(tmp);
    errno = e;
    what = path;
failed:
    why = strerror(errno);
fail:
    printf("Could not save the key (%s%s%s); using it for this session only.\n",
           what, sep, why);
}

/* ------------------------------------------------------------------ */
/* Asking                                                              */
/* ------------------------------------------------------------------ */

/* Read one line with echo off. Returns 0, or -1 on EOF / Ctrl-C. */
static int read_hidden(char *buf, size_t size)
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
    fputs("API key: ", stdout);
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

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

int apikey_resolve(config_t *config, int may_ask)
{
    char buf[MAX_API_KEY_LEN + 64];
    const char *path;
    struct stat st;
    ssize_t n;
    int fd;
    int tries;
    int rc = -1;

    if (config->api_key_source != KEY_FROM_NONE) return 0;   /* environment */

    path = key_path();
    if (path != NULL && (fd = open(path, O_RDONLY)) >= 0) {
        n = 0;
        /* Like ssh: a key others can read is not trusted. */
        if (fstat(fd, &st) != 0 || st.st_uid != getuid() || (st.st_mode & 077) != 0) {
            fprintf(stderr, "Warning: ignoring %s: it must belong to you and be readable "
                            "only by you (chmod 600 %s)\n", path, path);
        } else {
            n = read(fd, buf, sizeof(buf) - 1);
        }
        close(fd);
        if (n > 0) {
            buf[n] = '\0';
            trim(buf);
            if (config_validate_api_key(buf)) {
                config->api_key_source = KEY_FROM_SAVED;
                goto take;
            }
            if (buf[0] != '\0') {
                fprintf(stderr, "Warning: the key saved in %s looks malformed; "
                                "ignoring it.\n", path);
            }
        }
    } else if (path != NULL && errno != ENOENT) {
        fprintf(stderr, "Warning: cannot read %s: %s\n", path, strerror(errno));
    }
    if (!may_ask || !isatty(0) || !isatty(1)) {
        fprintf(stderr, "Error: no API key. Set ANTHROPIC_API_KEY, or run codeosx once "
                        "in a\nterminal to save one.\n");
        goto out;
    }
    printf("Please input Anthropic API Key or set ANTHROPIC_API_KEY environment variable.\n"
           "Key will be saved at %s.\n\n", apikey_store_name());
    for (tries = 0; tries < 3; tries++) {
        if (read_hidden(buf, sizeof(buf)) != 0 || buf[0] == '\0') {
            fprintf(stderr, "No API key entered.\n");
            goto out;
        }
        if (config_validate_api_key(buf)) {
            config->api_key_source = KEY_FROM_PROMPT;
            save_key(buf);
            goto take;
        }
        printf("That does not look like an API key (one word, no spaces). Try again.\n");
    }
    goto out;
take:
    strcpy(config->api_key, buf);
    rc = 0;
out:
    memset(buf, 0, sizeof(buf));
    return rc;
}

int apikey_forget(void)
{
    const char *path = key_path();

    if (path != NULL && unlink(path) == 0) {
        printf("Removed the API key saved in %s.\n", path);
    } else if (path == NULL || errno == ENOENT) {
        printf("No API key is saved in %s.\n", apikey_store_name());
    } else {
        fprintf(stderr, "Error: cannot remove %s: %s\n", path, strerror(errno));
        return -1;
    }
    return 0;
}
