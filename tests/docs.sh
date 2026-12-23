#!/bin/sh
# docs.sh [BIN] : check that the documentation matches the code.
#   - the usage text in docs/reference/cli.md is what `codeosx -h` prints;
#   - the /help text in docs/reference/interactive.md is what /help prints;
#   - every slash command in src/repl.c is in docs/reference/interactive.md;
#   - every environment variable the code reads has a row in
#     docs/reference/environment.md, with its default and range from
#     src/config.c and src/config.h;
#   - every make target is in docs/reference/build.md and in the
#     Makefile's header comment, and every make variable of that comment
#     is in docs/reference/build.md;
#   - every user-facing error message in the code is in
#     docs/how-to/troubleshoot.md (tool results: docs/reference/tools.md),
#     and every message quoted in a troubleshoot.md heading is in the code;
#   - the tools, models and their prices, API version and CodeOSX version are
#     where the reference shows them;
#   - src/strpack.c and src/strpack.h are generated from src/strings.txt;
#   - every relative link (and #anchor) in the Markdown files resolves.
# Needs sh and python3. Prints one line per problem; exits 1 if there is any.

cd "$(dirname "$0")/.." || exit 1
BIN=${1:-build/codeosx}
TMP=$(mktemp -d "${TMPDIR:-/tmp}/codeosx-docs.XXXXXX") || exit 1
trap 'rm -rf "$TMP"' EXIT

if [ ! -x "$BIN" ]; then
    echo "  docs: $BIN not found; run make first"
    exit 1
fi

# What the binary prints, with an environment that cannot reach anything.
"$BIN" -h > "$TMP/usage" 2>&1
printf '/help\n/quit\n' | env -i HOME="$TMP" PATH=/usr/bin:/bin TERM=dumb COLUMNS=100 \
    ANTHROPIC_API_KEY=sk-docs-check-0000 CODEOSX_KEY_FILE="$TMP/none" "$BIN" \
    > "$TMP/help" 2>&1
python3 scripts/strpack.py src/strings.txt "$TMP/strpack" > /dev/null 2>&1

exec python3 - "$TMP" <<'PY'
import os, re, sys

tmp = sys.argv[1]
problems = []
checks = 0


def miss(msg):
    problems.append(msg)


def read(path):
    if not os.path.exists(path):
        miss("%s is missing" % path)
        return ""
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def norm(s):
    """Text with Markdown backticks and line breaks taken out."""
    return re.sub(r"\s+", " ", s.replace("`", "")).strip()


def block(path, tag):
    """The fenced block between <!-- tag --> and <!-- /tag -->."""
    m = re.search(r"<!-- %s -->\n```[^\n]*\n(.*?)```\n<!-- /%s -->" % (tag, tag),
                  read(path), re.S)
    return m.group(1) if m else None


def check(cond, msg):
    global checks
    checks += 1
    if not cond:
        miss(msg)


# ---------------------------------------------------------------- usage, /help
usage = re.sub(r"^Usage: \S+", "Usage: codeosx", read(os.path.join(tmp, "usage")))
check(block("docs/reference/cli.md", "usage") == usage,
      "usage text in docs/reference/cli.md differs from codeosx -h")

out = read(os.path.join(tmp, "help")).splitlines(True)
start = [i for i, l in enumerate(out) if l == "Commands:\n"]
end = [i for i, l in enumerate(out) if l.startswith("> /quit")]
help_text = "".join(out[start[0]:end[0]]).rstrip("\n") + "\n" if start and end else "?"
check(block("docs/reference/interactive.md", "help") == help_text,
      "/help text in docs/reference/interactive.md differs from what /help prints")

# ---------------------------------------------------------------- slash commands
interactive = read("docs/reference/interactive.md")
for c in sorted(set(re.findall(r'"(/[a-z]+)"', read("src/repl.c")))):
    check("`%s" % c in interactive, "command %s not in docs/reference/interactive.md" % c)

# ---------------------------------------------------------------- environment
env_doc = read("docs/reference/environment.md")
rows = {}
for line in env_doc.splitlines():
    if line.startswith("| `"):
        for name in re.findall(r"`([A-Z_]+)`", line.split("|")[1]):
            rows[name] = line
macros = dict(re.findall(r"#define (DEFAULT_[A-Z_]+)\s+(\S+)", read("src/config.h")))
config = read("src/config.c")
names = set()
for kind, name, rest in re.findall(r'\benv(_int|_str|)\("([A-Z_]+)",?([^;]*)', config):
    var = "CODEOSX_" + name
    names.add(var)
    if var not in rows:
        continue
    args = [a.strip() for a in re.sub(r"\s+", " ", rest).split(",")]
    if kind == "_int" and len(args) >= 3:
        lo, hi = args[1], args[2].rstrip(")")
        check("%s to %s" % (lo, hi) in rows[var],
              "%s: range %s to %s not in docs/reference/environment.md" % (var, lo, hi))
    if kind:
        defaults = re.findall(r"DEFAULT_[A-Z_]+", args[0]) or [args[0]]
        for d in defaults:
            d = macros.get(d, d).strip('"')
            if re.match(r"^[\w.-]+$", d):
                check("`%s`" % d in rows[var],
                      "%s: default %s not in docs/reference/environment.md" % (var, d))
for path in ["src/" + f for f in os.listdir("src") if f.endswith(".c")] + \
        ["src/tools/" + f for f in os.listdir("src/tools") if f.endswith(".c")]:
    for v in re.findall(r'getenv\("([A-Z_]+)"\)', read(path)):
        names.add(v)
for v in re.findall(r'setenv\("([A-Z_]+)"', read("src/tools/shell.c")):
    names.add(v)
names.update(re.findall(r'"(LC_ALL|LC_CTYPE|LANG)"', read("src/term.c")))
names.update(["COLUMNS", "LINES"])
for v in sorted(names):
    check(v in rows, "%s has no row in docs/reference/environment.md" % v)

# ---------------------------------------------------------------- make
makefile = read("Makefile")
build_doc = read("docs/reference/build.md")
header = "\n".join(l for l in makefile.splitlines() if l.startswith("#"))
targets = re.search(r"^\.PHONY:(.*)$", makefile, re.M).group(1).split()
for t in targets:
    if t == "FORCE":
        continue
    check(re.search(r"^\| `%s` \|" % re.escape(t), build_doc, re.M),
          "make %s not in docs/reference/build.md" % t)
    if t != "all":
        check(re.search(r"#\s+make %s\b" % re.escape(t), header),
              "make %s not in the Makefile's header comment" % t)
for v in sorted(set(re.findall(r"#\s+make ([A-Z_]+)=", makefile))):
    check("`%s" % v in build_doc, "make variable %s not in docs/reference/build.md" % v)

# ---------------------------------------------------------------- messages
def literals(stmt):
    """Groups of adjacent C string literals in stmt, each joined and unescaped."""
    groups, cur, last = [], None, -1
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', stmt):
        between = stmt[last:m.start()] if last >= 0 else None
        s = m.group(1).encode().decode("unicode_escape")
        if cur is not None and between is not None and between.strip() == "":
            cur += s
        else:
            if cur is not None:
                groups.append(cur)
            cur = s
        last = m.end()
    if cur is not None:
        groups.append(cur)
    return groups


def statements(src, pattern):
    """The text of each statement that starts where pattern matches."""
    for m in re.finditer(pattern, src):
        i, depth, quote = m.start(), 0, False
        while i < len(src):
            c = src[i]
            if quote:
                if c == "\\":
                    i += 1
                elif c == '"':
                    quote = False
            elif c == '"':
                quote = True
            elif c == ";" and depth <= 0:
                break
            elif c in "({":
                depth += 1
            elif c in ")}":
                depth -= 1
            i += 1
        yield src[m.start():i]


CONV = r"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?l?[diouxXcsfeEgG%]"


def fragments(msg):
    for f in re.split(CONV + r"|\n", msg):
        f = re.sub(r"\s+", " ", f).strip(" :")
        if len(f) >= 8 and re.search(r"[a-z]{3}", f):
            yield f


SOURCES = {
    "docs/how-to/troubleshoot.md": [
        ("src/config.c", r"fprintf\(stderr,|\bfputs\("),
        ("src/apikey.c", r"fprintf\(stderr,|\bfputs\("),
        ("src/net.c", r"snprintf\((?:c->err|err|first)\b|install_help\(err|\bm = "),
        ("src/http.c", r"snprintf\(err,"),
        ("src/api.c", r"snprintf\((?:err|note)\b"),
        ("src/msgstream.c", r"\bbad\(ms,|snprintf\(err,"),
        ("src/agent.c", r"set_error\(ag,|snprintf\(ag->error,"),
        ("src/repl.c", r"term_wrap\(stderr,"),
        ("src/strings.txt", None),
    ],
    "docs/how-to/set-up-api-key.md": [
        ("src/apikey.c", r"\bprintf\("),
    ],
    "docs/reference/tools.md": [
        ("src/tools/files.c", r"tool_error\(out,|\berr\(out,|snprintf\(msg,|strbuf_appendf\(&res,|strbuf_appends\(&res,|\bwhy = "),
        ("src/tools/shell.c", r"tool_error\(out,|\berr = |strbuf_appendf\(&?sb,|strbuf_appends\(&sb,|strbuf_appendf\(&g_job_news,"),
        ("src/tools/ask_user.c", r"tool_error\(out,"),
        ("src/tools/registry.c", r"tool_error\(out,|snprintf\(msg,"),
        ("src/agent.c", r"add_tool_result\(results, id, \"|run_tools\(ag, content,\s*\""),
    ],
    "docs/reference/output.md": [
        ("src/agent.c", r"\bprintf\(|print_note\((?=\")|snprintf\(cut,"),
    ],
}
# Messages packed in strings.txt (M_...), put back where the code uses them.
PACKED = dict(re.findall(r'^(M_\w+) ("[^\n]*"(?:\n +"[^\n]*")*)', read("src/strings.txt"), re.M))
for doc, srcs in SOURCES.items():
    text = norm(read(doc))
    for path, pattern in srcs:
        src = re.sub(r"str_get\(S_(M_\w+)\)", lambda m: PACKED[m.group(1)], read(path))
        if pattern is None:     # strings.txt: the install help
            msgs = [m.encode().decode("unicode_escape") for m in
                    re.findall(r'^PQPIPE_HELP "([^"]*)"', src, re.M)]
        else:
            msgs = [g for s in statements(src, pattern) for g in literals(s)]
        for msg in msgs:
            for f in fragments(msg):
                check(norm(f) in text, 'message "%s" (%s) not in %s' % (f, path, doc))

# Messages quoted in troubleshoot.md headings must be in the code.
code = read("scripts/install.sh") + read("scripts/upgrade.sh")
code = " ".join(literals(code.replace("\\$", "$"))) + " "
for d in ("src", "src/tools"):
    for f in sorted(os.listdir(d)):
        if f.endswith(".c") or f == "strings.txt":
            code += " ".join(literals(read(os.path.join(d, f)))) + " "
code = norm(code)
PLACEHOLDER = r"\b(?:[A-Z][A-Z0-9_]*[A-Z0-9]|N|M|Ns)\b|\.\.\."
for h in re.findall(r"^#{2,4} (.*`.*)$", read("docs/how-to/troubleshoot.md"), re.M):
    for quoted in re.findall(r"`([^`]+)`", h):
        for f in re.split(PLACEHOLDER, quoted):
            f = f.strip(" :=,()")
            if len(f) >= 8:
                check(norm(f) in code, 'troubleshoot.md quotes "%s", which is not in the code' % f)

# ---------------------------------------------------------------- tools, models, versions
tools_doc = read("docs/reference/tools.md")
output_doc = read("docs/reference/output.md")
shown = re.search(r'for \(p = "([^"]*)"', read("src/tool_display.c"))
shown = shown.group(1).split("\\0") if shown else []
for name in re.findall(r'^const tool_t TOOL_[A-Z_]+ = \{\s*"([a-z_]+)"', "".join(
        read("src/tools/" + f) for f in sorted(os.listdir("src/tools")) if f.endswith(".c")), re.M):
    check("\n## `%s`\n" % name in tools_doc, "tool %s has no section in docs/reference/tools.md" % name)
    short = name.capitalize()
    check(short in shown, "tool %s is not in tool_display_name (src/tool_display.c)" % name)
    check("| `%s` | `%s` |" % (name, short) in output_doc,
          "tool %s (%s) not in docs/reference/output.md" % (name, short))

api_doc = read("docs/reference/messages-api.md")
agent = read("src/agent.c")
flags = re.search(r"MODEL_FLAGS\[\] =(.*?);", agent, re.S).group(1)
for entry, price, cached in re.findall(r'"\d([^"\\ ]+)(?: (\d+) (\d+))?[^"\\]*\\0"', flags):
    row = re.search(r"^\| (?:ids starting with )?`claude-%s`.*$" % entry, api_doc, re.M)
    check(row, "model claude-%s not in docs/reference/messages-api.md" % entry)
    want = "| $%.2f | $%.2f |" % (int(price) / 100, int(cached) / 100) if price else "| not known | not known |"
    check(row and row.group(0).endswith(want),
          "model claude-%s: its prices in docs/reference/messages-api.md are not %s" % (entry, want))
for beta in re.findall(r'#define (?:FALLBACK|COMPACT)_BETA "([^"]+)"', agent):
    check("`%s`" % beta in api_doc, "beta %s not in docs/reference/messages-api.md" % beta)
for model in re.findall(r'"(claude-[a-z0-9-]+)"', re.search(r"config_models\[\] = \{(.*?)\};", config, re.S).group(1)):
    name = model.split("-")[1]
    check("| `%s` | `%s`" % (name, model) in interactive,
          "model %s (%s) not in docs/reference/interactive.md" % (name, model))
    check("| `%s` | `%s` |" % (name, model) in read("docs/how-to/choose-model-and-effort.md"),
          "model %s (%s) not in docs/how-to/choose-model-and-effort.md" % (name, model))
    price = re.search(r'"\d%s (\d+) ' % model[7:], flags)
    check(price, "model %s has no MODEL_FLAGS entry with its prices" % model)
    row = "| `%s` | $%.2f | $%.2f |" % (model, int(price.group(1)) / 100, int(price.group(1)) / 20) if price else "?"
    check(row in interactive, "docs/reference/interactive.md does not have %s" % row)
    said, rest = [], []
    for line in read("src/strings.txt").split("\n"):
        (said if line.startswith("M_NO_MODEL ") else rest).append(line)
    for lines, what in ((said, "the -m message"), (rest, "the -h and /help text")):
        check(name in "\n".join(lines), "model name %s not in src/strings.txt (%s)" % (name, what))
v = re.search(r'#define API_VERSION "([^"]+)"', read("src/api.h")).group(1)
check("anthropic-version: %s" % v in api_doc, "API version %s not in docs/reference/messages-api.md" % v)
v = re.search(r'#define CODEOSX_VERSION "([^"]+)"', read("src/config.h")).group(1)
for doc, shown in (("reference/cli.md", "`codeosx %s`"), ("reference/interactive.md", "Version   %s\n"),
                   ("reference/messages-api.md", "codeosx/%s\n"), ("how-to/install.md", "\ncodeosx %s\n"),
                   ("tutorials/first-session.md", "\ncodeosx %s\n")):
    check(shown % v in read("docs/" + doc), "docs/%s does not show version %s: run scripts/bump_version.sh" % (doc, v))

# ---------------------------------------------------------------- strpack
for ext in ("c", "h"):
    check(read(os.path.join(tmp, "strpack." + ext)) == read("src/strpack." + ext),
          "src/strpack.%s is not generated from src/strings.txt: run python3 "
          "scripts/strpack.py src/strings.txt src/strpack" % ext)

# ---------------------------------------------------------------- links
def slugs(path):
    out = set()
    for h in re.findall(r"^#{1,6} (.+)$", read(path), re.M):
        s = re.sub(r"[^\w\- ]", "", h.lower().replace("`", "")).replace(" ", "-")
        out.add(s)
    return out


mds = ["README.md", "CONTRIBUTING.md", "CHANGELOG.md", "ROADMAP.md", "fuzz/README.md"]
mds += ["Documentation/" + f for f in sorted(os.listdir("Documentation")) if f.endswith(".md")]
for root, _, files in os.walk("docs"):
    mds += [os.path.join(root, f) for f in sorted(files) if f.endswith(".md")]
for md in mds:
    text = re.sub(r"```.*?```", "", read(md), flags=re.S)
    for link in re.findall(r"\]\(([^)\s]+)\)", text):
        if re.match(r"^[a-z]+:", link):
            continue
        target, _, anchor = link.partition("#")
        path = os.path.normpath(os.path.join(os.path.dirname(md), target)) if target else md
        check(os.path.exists(path), "%s: broken link %s" % (md, link))
        if anchor and path.endswith(".md") and os.path.exists(path):
            check(anchor in slugs(path), "%s: no heading for #%s in %s" % (md, anchor, path))

for p in problems:
    print("  docs: " + p)
if problems:
    sys.exit(1)
print("docs: %d checks ok (usage, /help, commands, environment, make, messages, "
      "tools, models, strpack, links)" % checks)
PY
