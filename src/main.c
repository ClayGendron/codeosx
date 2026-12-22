/*
 * main.c - CodeOSX entry point
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config.h"
#include "apikey.h"
#include "util.h"
#include "agent.h"
#include "api.h"
#include "repl.h"
#include "strpack.h"
#include "spinner.h"

static void print_usage(const char *prog)
{
    printf(str_get(S_USAGE), prog);
    fputs(str_get(S_ENVHELP), stdout);
}

/*
 * Started by a path (./codeosx): commands should still find "codeosx", to
 * start a sub agent. Last in PATH, so nothing else changes.
 */
static void find_me(const char *prog)
{
    char dir[MAX_PATH_LEN];
    strbuf_t sb;
    const char *path = getenv("PATH");

    if (strchr(prog, '/') == NULL || path == NULL || strlen(prog) >= sizeof(dir) / 2) return;
    dir[0] = '\0';
    if (*prog != '/' && getcwd(dir, sizeof(dir) / 2) == NULL) return;
    strcat(strcat(dir, "/"), prog);
    *strrchr(dir, '/') = '\0';
    strbuf_init(&sb);
    strbuf_appendf(&sb, "%s:%s", path, dir);
    if (!sb.oom) setenv("PATH", sb.data, 1);
    strbuf_free(&sb);
}

int main(int argc, char *argv[])
{
    /* In pairs: the same option, short and long; then those with one name */
    static const char OPTS[] = "-v\0--version\0-h\0--help\0-y\0--yes\0-p\0--print\0"
                               "-m\0--model\0--logout\0--debug\0--system-prompt\0--upgrade\0--download";
    config_t config;
    const char *prompt = NULL;
    const char *model = NULL;
    const char *o;
    int debug = 0;
    int download = 0;
    int i;
    int k;
    int rc;

    for (i = 1; i < argc; i++) {
        for (k = 0, o = OPTS; k < 15 && strcmp(argv[i], o) != 0; k++) o += strlen(o) + 1;
        switch (k < 15 ? k >> 1 : -1) {
        case 0:
            printf("codeosx %s\n", CODEOSX_VERSION);
            return 0;
        case 1:
            print_usage(argv[0]);
            return 0;
        case 2:
            break;      /* --yes: tools never ask any more; still accepted */
        case 3:
        case 4:
            if (i + 1 < argc) {
                o = argv[++i];
                if (k < 8) {
                    prompt = o;
                } else if ((model = config_model(o)) == NULL) {
                    fprintf(stderr, str_get(S_M_NO_MODEL), o);
                    return 2;
                }
                break;
            }
            /* fall through */
        default:
            fprintf(stderr, "Unknown option: %s\n\n", argv[i]);
            print_usage(argv[0]);
            return 2;
        case 5:
            if (k == 10) return apikey_forget() == 0 ? 0 : 1;
            debug = 1;
            break;
        case 6:
            if (k == 12) return agent_show_prompt() == 0 ? 0 : 1;
            /* A script, which runs this program again with --download. */
            execl("/bin/sh", "sh", "-c", str_get(S_UPGRADE), argv[0], (char *)NULL);
            return 1;
        case 7:
            download = 1;
        }
    }

    if (config_load(&config) != 0) {
        return 1;
    }
    config.debug = debug;
    if (model != NULL) strcpy(config.model, model);     /* instead of CODEOSX_MODEL */
    find_me(argv[0]);

    util_install_signals();
    util_set_tick(spinner_tick);    /* every wait loop keeps the spinner moving */
    if (api_init(&config) != 0) {
        return 1;
    }
    rc = download ? api_download() : prompt != NULL ? repl_run_once(&config, prompt) : repl_run_interactive(&config);
    api_cleanup();
    return rc;
}
