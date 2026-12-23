#!/usr/bin/env python3
"""
Offline end-to-end tests for codeosx.

A scripted mock of the Messages API runs on 127.0.0.1 over plain HTTP
(CODEOSX_USE_HTTPS=0). Each test lists the responses the mock returns, runs
`codeosx -p ...`, and checks the output, the files touched, and the exact
requests the client sent.

Usage: python3 tests/e2e.py [path/to/codeosx] [-k name-substring]
Needs only the Python 3 standard library.
"""

import functools
import glob
import json
import os
import re
import select
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.join(ROOT, "build", "codeosx")
for _name in ("CODEOSX_MODEL", "CODEOSX_EFFORT", "CODEOSX_SUB_AGENT"):
    os.environ.pop(_name, None)     # set when CodeOSX itself runs these tests


# --------------------------------------------------------------------------
# Mock server (raw sockets, so chunking and truncation are fully controlled)
# --------------------------------------------------------------------------

INVALID = []        # requests the API would refuse; each test ends with a look here


def invalid(messages):
    """What the API would refuse in this list of messages, or None."""
    owed = []               # tool calls of the message before, without a result yet
    for i, m in enumerate(messages):
        blocks = m["content"]
        kinds = [b["type"] for b in blocks]
        if m["role"] != ("user" if i % 2 == (messages[0]["role"] != "user") else "assistant"):
            return "message %d: roles do not alternate" % i
        if i == 0 and m["role"] != "user" and kinds[:1] != ["compaction"]:
            return "starts with the assistant"
        if not blocks:
            return "message %d is empty" % i
        for b in blocks:
            if b["type"] == "text" and not b["text"].strip():
                return "message %d: blank text" % i
            if b["type"] == "thinking" and (m["role"] == "user" or not b.get("signature")):
                return "message %d: thinking without a signature" % i
            if b["type"] == "tool_use" and not isinstance(b["input"], dict):
                return "message %d: tool input" % i
        answers = [b["tool_use_id"] for b in blocks if b["type"] == "tool_result"]
        if m["role"] == "user" and sorted(answers) != sorted(owed):
            return "message %d: results %r for calls %r" % (i, answers, owed)
        if answers and kinds[:len(answers)] != ["tool_result"] * len(answers):
            return "message %d: results are not first" % i
        owed = [b["id"] for b in blocks if b["type"] == "tool_use"]
    return None if messages and messages[-1]["role"] == "user" else "does not end with the user"


def pause(conn, secs):
    """Wait, or less if the client goes away: then True."""
    return bool(select.select([conn], [], [], secs)[0])


class Mock:
    def __init__(self, script, keepalive=False):
        self.script = list(script)
        self.keepalive = keepalive
        self.connections = 0
        self.requests = []          # (headers dict, parsed JSON body)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(8)
        self.port = self.sock.getsockname()[1]
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        while True:
            try:
                conn, _ = self.sock.accept()
            except OSError:
                return
            self.connections += 1
            f = None
            try:
                f = conn.makefile("rb")
                while self.handle(conn, f) and self.keepalive:
                    pass
            except Exception as e:  # keep serving; the test will fail on output
                sys.stderr.write("mock error: %r\n" % (e,))
            finally:
                try:
                    if f is not None:
                        f.close()   # the fd stays open while a makefile exists
                    conn.close()
                except OSError:
                    pass

    def handle(self, conn, f):
        """Serve one request. Returns True if the connection may be reused."""
        line = f.readline()
        if not line:
            return False
        headers = {}
        while True:
            h = f.readline()
            if h in (b"\r\n", b"\n", b""):
                break
            k, _, v = h.decode("latin-1").partition(":")
            headers[k.strip().lower()] = v.strip()
        n = int(headers.get("content-length", "0"))
        body = f.read(n)
        self.note(headers, json.loads(body.decode("utf-8")))

        step = self.script.pop(0) if self.script else {"status": 500, "json": {}}
        step.get("came", []).append(1)
        if step.get("delay") and pause(conn, step["delay"]):
            return False
        status = step.get("status", 200)
        payload = step.get("raw")
        if payload is None:
            payload = json.dumps(step.get("json", {})).encode("utf-8")
        extra = step.get("headers", {})
        head = "HTTP/1.1 %d X\r\nContent-Type: application/json\r\n" % status
        reuse = self.keepalive and not step.get("close")
        if not reuse:
            head += "Connection: close\r\n"
        for k, v in extra.items():
            head += "%s: %s\r\n" % (k, v)
        chunk = step.get("chunk")
        if chunk:
            head += "Transfer-Encoding: chunked\r\n\r\n"
            out = head.encode()
            for i in range(0, len(payload), chunk):
                piece = payload[i:i + chunk]
                out += b"%x\r\n" % len(piece) + piece + b"\r\n"
            out += b"0\r\n\r\n"
        else:
            head += "Content-Length: %d\r\n\r\n" % len(payload)
            out = head.encode() + payload
        if step.get("truncate"):
            out = out[:len(out) - step["truncate"]]
        # Send in small pieces to exercise partial reads
        for i in range(0, len(out), 7):
            conn.sendall(out[i:i + 7])
        return reuse and not step.get("truncate") and not step.get("close_silently")

    def note(self, headers, body):
        self.requests.append((headers, body))
        why = invalid(body["messages"])
        if why:
            INVALID.append("request %d: %s\n%s" % (len(self.requests), why, json.dumps(body["messages"])[-1500:]))

    def close(self):
        self.sock.close()


def msg(content, stop="end_turn", model="claude-opus-5-6"):
    return {"json": {"id": "msg_1", "type": "message", "role": "assistant",
                     "model": model, "content": content, "stop_reason": stop,
                     "usage": {"input_tokens": 10, "output_tokens": 5}}}


def text(t):
    return {"type": "text", "text": t}


def tool(name, inp, id_="toolu_1"):
    return {"type": "tool_use", "id": id_, "name": name, "input": inp}


# What the model is told when the user stops it
CANCELED = "[The human canceled this tool call]"
NOT_RUN = "[The human canceled this tool call before it ran]"
STOPPED = "[The human stopped you here]"

THINK = {"type": "thinking", "thinking": "hmm", "signature": "sig-abc"}


# --------------------------------------------------------------------------
# Runner
# --------------------------------------------------------------------------

class Run:
    def __init__(self, script, prompt="hi", args=("--yes",), env=None,  # prompt None: REPL
                 stdin=None, timeout=30, keepalive=False, wrap=()):
        self.mock = Mock(script, keepalive)
        self.dir = tempfile.mkdtemp(prefix="codeosx-e2e-")
        e = dict(os.environ)
        e.update({
            "ANTHROPIC_API_KEY": "sk-test-0123456789",
            "CODEOSX_USE_HTTPS": "0",
            "CODEOSX_API_HOST": "127.0.0.1",
            "CODEOSX_API_PORT": str(self.mock.port),
            "CODEOSX_MAX_RETRIES": "2",
            "NO_COLOR": "1",
            "TERM": "dumb",
        })
        if env:
            e.update(env)
        e = {k: v for k, v in e.items() if v is not None}     # None: unset
        t0 = time.time()
        argv = list(wrap) + [BINARY] + (["-p", prompt] if prompt is not None else [])
        p = subprocess.run(argv + list(args), cwd=self.dir,
                           env=e, input=stdin, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, timeout=timeout)
        self.elapsed = time.time() - t0
        self.code = p.returncode
        self.out = p.stdout.decode("utf-8", "replace")
        self.err = p.stderr.decode("utf-8", "replace")
        self.requests = self.mock.requests
        self.connections = self.mock.connections
        self.mock.close()
        for marker in ("AddressSanitizer", "LeakSanitizer", "runtime error:"):
            if marker in self.err:
                raise AssertionError("sanitizer report:\n" + self.err)

    def path(self, name):
        return os.path.join(self.dir, name)

    def results(self, i):
        """tool_result blocks in the last message of request i."""
        last = self.requests[i][1]["messages"][-1]
        return [b for b in last["content"] if b.get("type") == "tool_result"]

    def cleanup(self):
        shutil.rmtree(self.dir, ignore_errors=True)


TESTS = []


def and_valid(fn):
    """The test, and then: the API would have taken every request in it."""
    @functools.wraps(fn)
    def run():
        del INVALID[:]
        fn()
        check(not INVALID, "\n".join(INVALID))
    return run


def test(fn):
    TESTS.append(and_valid(fn))
    return fn


def check(cond, what, run=None):
    if not cond:
        extra = ""
        if run is not None:
            extra = "\n--- stdout ---\n%s\n--- stderr ---\n%s" % (run.out, run.err)
        raise AssertionError(what + extra)


# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------

@test
def plain_reply():
    r = Run([msg([text("Hello from the mock")])])
    check(r.code == 0, "exit 0", r)
    check("Hello from the mock" in r.out, "text printed", r)
    req = r.requests[0]
    h, body = req
    check(h.get("x-api-key") == "sk-test-0123456789", "api key header")
    check(h.get("anthropic-version"), "version header")
    check(body["model"] == "claude-opus-5-6", "default model")
    check(body["cache_control"] == {"type": "ephemeral"}, "top-level cache_control")
    check(body["messages"] == [{"role": "user", "content": [text("hi")]}], "messages")
    check(sorted(t["name"] for t in body["tools"]) ==
          ["ask", "bash", "edit", "read", "write"], "five tools")
    check("fallback" in h.get("anthropic-beta", ""), "fallback beta header on")
    check(body.get("fallbacks") == "default", "fallbacks param")
    r.cleanup()


@test
def fallbacks_disabled():
    r = Run([msg([text("ok")])], env={"CODEOSX_FALLBACKS": "0"})
    h, body = r.requests[0]
    check("fallbacks" not in body and "fallback" not in h.get("anthropic-beta", ""),
          "no fallback", r)
    r.cleanup()


COMPACT = {"type": "compaction", "content": "Summary: the user asked for X; we did Y."}


def compact_edit(body):
    edits = body.get("context_management", {}).get("edits", [])
    return edits[0] if edits else None


@test
def compaction_requested_at_500k_by_default():
    r = Run([msg([text("ok")])])
    h, body = r.requests[0]
    e = compact_edit(body)
    check(e == {"type": "compact_20260112",
                "trigger": {"type": "input_tokens", "value": 500000}}, "compaction edit", r)
    check("compact-2026-01-12" in h.get("anthropic-beta", ""), "compaction beta header", r)
    check("fallback" in h.get("anthropic-beta", ""), "fallback beta kept", r)
    r.cleanup()


@test
def compaction_threshold_env_and_off():
    r = Run([msg([text("ok")])], env={"CODEOSX_COMPACT_AT": "1000"})
    check(compact_edit(r.requests[0][1])["trigger"]["value"] == 50000, "clamped to minimum", r)
    r.cleanup()
    r = Run([msg([text("ok")])], env={"CODEOSX_COMPACT_AT": "0"})
    h, body = r.requests[0]
    check("context_management" not in body and "compact" not in h.get("anthropic-beta", ""),
          "off", r)
    r.cleanup()
    r = Run([msg([text("ok")])], env={"CODEOSX_MODEL": "claude-haiku-4-5"})
    check("context_management" not in r.requests[0][1], "not sent to unsupported model", r)
    r.cleanup()


@test
def compaction_block_starts_later_requests():
    first = msg([COMPACT, text("running"), tool("bash", {"command": "echo hi"})], "tool_use")
    first["json"]["usage"]["iterations"] = [
        {"type": "compaction", "input_tokens": 512345, "output_tokens": 3000},
        {"type": "message", "input_tokens": 9000, "output_tokens": 5}]
    r = Run([first, msg([text("done")])])
    check(r.code == 0, "exit 0", r)
    msgs = r.requests[1][1]["messages"]
    check(len(msgs) == 2, "history before the compaction block not sent", r)
    check(msgs[0]["role"] == "assistant" and msgs[0]["content"][0] == COMPACT,
          "compaction message first, verbatim", r)
    check(msgs[1]["role"] == "user" and r.results(1), "tool results follow", r)
    check("context compacted: 512345" in r.out, "user is told", r)
    r.cleanup()


@test
def compaction_twice_in_one_turn():
    """What a summary replaces is freed during the turn; a request that fails
    after that leaves the conversation as it was, from the last summary on."""
    again = dict(COMPACT, content="Summary: more of Y.")
    r = Run([msg([text("Hi.")]), msg([tool("bash", {"command": "echo a"}, "t1")], "tool_use"),
             msg([COMPACT, tool("bash", {"command": "echo b"}, "t2")], "tool_use"),
             msg([tool("bash", {"command": "echo c"}, "t3")], "tool_use"),
             msg([again, tool("bash", {"command": "echo d"}, "t4")], "tool_use"),
             fail("Not now."), msg([text("Fine.")])], prompt=None, stdin=b"hello\ngo\nnext\n")
    sent = [body["messages"] for h, body in r.requests]
    check([len(m) for m in sent] == [1, 3, 5, 2, 4, 2, 2], "lengths: %r" % [len(m) for m in sent], r)
    check(sent[4][0]["content"][0] == COMPACT and sent[5][0]["content"][0] == again, "from the last summary", r)
    last = sent[6][1]["content"]
    check(sent[6][0] == sent[5][0] and last[0]["tool_use_id"] == "t4" and last[-1]["text"] == "next",
          "kept after the failure: %r" % last, r)
    r.cleanup()


@test
def empty_compaction_block_is_not_a_cut_point():
    empty = {"type": "compaction", "content": None}
    r = Run([msg([empty, text("running"), tool("bash", {"command": "true"})], "tool_use"),
             msg([text("done")])])
    msgs = r.requests[1][1]["messages"]
    check(len(msgs) == 3 and msgs[0]["role"] == "user", "full history still sent", r)
    r.cleanup()


@test
def fallback_model_is_reported():
    r = Run([msg([text("ok")], model="claude-opus-5-5")])
    check("answered by claude-opus-5-5" in r.out, "fallback notice", r)
    r.cleanup()


@test
def bash_tool_roundtrip_keeps_thinking():
    r = Run([msg([THINK, text("running"), tool("bash", {"command": "echo hi; echo err >&2"})],
                 "tool_use"),
             msg([text("done")])])
    check(r.code == 0, "exit 0", r)
    check(len(r.requests) == 2, "two requests", r)
    asst = r.requests[1][1]["messages"][1]
    check(asst["role"] == "assistant" and asst["content"][0] == THINK,
          "thinking block passed back verbatim", r)
    res = r.results(1)
    check(len(res) == 1 and res[0]["tool_use_id"] == "toolu_1", "one tool_result", r)
    check("hi" in res[0]["content"] and "err" in res[0]["content"], "stdout+stderr", r)
    check("[Exit code 0]" in res[0]["content"], "exit code", r)
    r.cleanup()


@test
def parallel_tools_one_user_message():
    r = Run([msg([tool("bash", {"command": "echo a"}, "t1"),
                  tool("bash", {"command": "echo b"}, "t2")], "tool_use"),
             msg([text("ok")])])
    res = r.results(1)
    check([b["tool_use_id"] for b in res] == ["t1", "t2"], "both results, in order", r)
    r.cleanup()


@test
def tools_run_without_asking():
    r = Run([msg([tool("bash", {"command": "touch ran"})], "tool_use"),
             msg([text("ok")])], args=())
    check(os.path.exists(r.path("ran")), "command ran with no prompt and no --yes", r)
    check(len(r.requests) == 2, "result sent back", r)
    r.cleanup()


@test
def read_only_tool_runs_without_approval():
    r = Run([msg([tool("read", {"filePath": "/etc/hostname"})], "tool_use"),
             msg([text("ok")])], args=())
    check(len(r.requests) == 2, "read ran without approval", r)
    r.cleanup()


@test
def write_then_edit():
    r = Run([msg([tool("write", {"filePath": "a.txt", "content": "one\ntwo\n"})],
                 "tool_use"),
             msg([tool("edit", {"filePath": "a.txt", "oldString": "two",
                                     "newString": "TWO"})], "tool_use"),
             msg([text("ok")])])
    with open(r.path("a.txt")) as f:
        check(f.read() == "one\nTWO\n", "file edited", r)
    check(not r.results(2)[0].get("is_error"), "edit ok", r)
    r.cleanup()


def edit(edits, id_="toolu_1", **more):
    return tool("edit", dict({"filePath": "f.txt", "edits": edits}, **more), id_)


def swap(old, new, **more):
    return dict({"oldString": old, "newString": new}, **more)


@test
def edit_makes_several_changes_at_once():
    """All are matched against the file as it was: two edits can swap words."""
    r = Run([msg([tool("write", {"filePath": "f.txt", "content": "alpha\nbeta\ngamma gamma\n"})],
                 "tool_use"),
             msg([edit([swap("beta", "alpha"), swap("alpha", "beta"),
                        swap("gamma", "delta", replaceAll=True)])], "tool_use"),
             msg([text("ok")])])
    with open(r.path("f.txt")) as f:
        check(f.read() == "beta\nalpha\ndelta delta\n", "all applied", r)
    res = r.results(2)[0]
    check(not res.get("is_error") and "replaced 4 occurrences" in res["content"], str(res), r)
    check(r.out.count("Edit f.txt") == 1 and "in 4 places" in r.out, "one block", r)
    r.cleanup()


@test
def edit_applies_all_changes_or_none():
    """One bad change: nothing is written, and every problem is listed."""
    was = "one two two three\n"
    need = "oldString and newString are required."
    cases = [
        ([swap("one", "1"), swap("four", "4"), swap("two", "2")], {},
         ["No edit was applied. edits[1]: oldString was not found", "\nedits[2]: oldString occurs 2 times"]),
        ([swap("one two", "x"), swap("two two", "y")], {}, ["edits[0] and edits[1] overlap"]),
        ([swap("one", "x"), swap("one", "x")], {}, ["overlap"]),
        ([swap("one", "1"), swap("", "x"), swap("two two", "two two")], {},
         ["edits[1]: oldString is empty", "edits[2]: oldString and newString are identical"]),
        ([swap("one", "1", oldString2="three", newString2="3")], {}, ["its own item of edits"]),
        ([swap("one", "1"), {"oldString": "three"}], {}, ["edits[1]: " + need]),
        ([None], {}, [need]), ([7], {}, [need]), (["one"], {}, [need]),
        ([], {}, ["Missing required"]), ("not json", {}, ["Missing required"]),
        (None, {}, [need]),
        ([swap("one", "1")], swap("three", "3"), ["Missing required"]),
    ]
    r = Run([msg([tool("write", {"filePath": "f.txt", "content": was})], "tool_use"),
             msg([edit(e, "t%d" % i, **more) for i, (e, more, w) in enumerate(cases)], "tool_use"),
             msg([text("ok")])])
    for res, (e, more, want) in zip(r.results(2), cases):
        check(res.get("is_error") and all(w in res["content"] for w in want),
              "%r: %r" % (e, res["content"]), r)
    with open(r.path("f.txt")) as f:
        check(f.read() == was, "unchanged", r)
    r.cleanup()


@test
def edit_takes_the_shapes_models_send():
    """The list as a JSON string, one edit without a list, or the old form."""
    script = [msg([tool("write", {"filePath": "f.txt", "content": "a b c d\n"})], "tool_use"),
              msg([edit(json.dumps([swap("a", "1"), swap("b", "2")]), "t1"),
                   edit(swap("c", "3"), "t2"),
                   tool("edit", swap("d", "4", filePath="f.txt"), "t3")], "tool_use"),
              msg([text("ok")])]
    r = Run(script)
    with open(r.path("f.txt")) as f:
        check(f.read() == "1 2 3 4\n", "all applied", r)
    check(not any(b.get("is_error") for b in r.results(2)), "no errors", r)
    r.cleanup()


@test
def fsync_mode_reaches_the_file_tools():
    """CODEOSX_FSYNC=0 writes without fsync; the default syncs each write
    (checked with strace where it is available)."""
    if not shutil.which("strace") or subprocess.run(
            ["strace", "-o", os.devnull, "true"]).returncode != 0:
        return
    counts = {}
    for mode in ("0", "1"):
        log = tempfile.mktemp(prefix="codeosx-strace-")
        r = Run([msg([tool("write", {"filePath": "a.txt", "content": "one\n"})],
                     "tool_use"),
                 msg([tool("edit", {"filePath": "a.txt", "oldString": "one",
                                         "newString": "two"})], "tool_use"),
                 msg([text("ok")])],
                # LeakSanitizer cannot run under ptrace (make SANITIZE=1)
                env={"CODEOSX_FSYNC": mode, "ASAN_OPTIONS": "detect_leaks=0"},
                wrap=("strace", "-f", "-e", "trace=fsync", "-o", log))
        with open(r.path("a.txt")) as f:
            check(f.read() == "two\n", "written and edited", r)
        with open(log) as f:
            counts[mode] = f.read().count("fsync(")
        os.unlink(log)
        r.cleanup()
    check(counts == {"0": 0, "1": 2}, "fsync calls per mode: %r" % counts)


@test
def read_file_cap_never_cuts_a_line():
    gen = "awk 'BEGIN{for(i=1;i<=400;i++){s=sprintf(\"%04d\",i); while(length(s)<1000)s=s \"x\"; print s}}' > big.txt"
    r = Run([msg([tool("bash", {"command": gen})], "tool_use"),
             msg([tool("read", {"filePath": "big.txt"})], "tool_use"),
             msg([text("ok")])])
    out = r.results(2)[0]["content"]
    lines = [l for l in out.split("\n") if "\t" in l]
    check(len(lines) > 100, "many lines returned", r)
    check(all(len(l.split("\t", 1)[1]) == 1000 for l in lines), "every line complete", r)
    last = int(lines[-1].split("\t")[0])
    check(("offset=%d" % (last + 1)) in out or ("offset %d" % (last + 1)) in out,
          "continuation points at the next line:\n" + out[-300:], r)
    r.cleanup()


@test
def edit_requires_read_first():
    d = tempfile.mkdtemp()
    r = Run([msg([tool("edit", {"filePath": "x", "oldString": "a", "newString": "b"})],
                 "tool_use"), msg([text("ok")])])
    res = r.results(1)[0]
    check(res.get("is_error"), "edit of unread file is an error", r)
    r.cleanup()
    shutil.rmtree(d)


@test
def stale_file_refused():
    script = [msg([tool("read", {"filePath": "s.txt"})], "tool_use"),
              msg([tool("bash", {"command": "sleep 1; echo changed > s.txt"})], "tool_use"),
              msg([tool("edit", {"filePath": "s.txt", "oldString": "orig",
                                      "newString": "new"})], "tool_use"),
              msg([text("ok")])]
    m_dir = tempfile.mkdtemp(prefix="codeosx-e2e-")
    # Run() makes its own dir; create the file through a bash step instead.
    script.insert(0, msg([tool("bash", {"command": "echo orig > s.txt"})], "tool_use"))
    r = Run(script)
    res = r.results(4)[0]
    check(res.get("is_error") and "changed" in res["content"].lower(), "stale edit refused", r)
    r.cleanup()
    shutil.rmtree(m_dir)


@test
def bash_goes_on_in_the_background_after_the_wait():
    """Its output so far comes back at once, the rest goes to the file."""
    r = Run([msg([tool("bash", {
                 "command": "echo $$ > id; echo early; until test -f go; do sleep 0.1; done; echo late; exit 5"})], "tool_use"),
             msg([tool("bash", {"command": "touch go; while kill -0 `cat id` 2>/dev/null; do sleep 0.1; done; "
                                           "cat /tmp/codeosx-$PPID-1.log"})], "tool_use"),
             msg([text("ok")])], env={"CODEOSX_BASH_WAIT": "3"})
    a = r.results(1)[0]
    m = re.match(r"early\n\[Still running, now as background job (\d+); output in (\S+)\. Stop it with "
                 r"kill -TERM -\1\]$", a["content"])
    check(m and not a.get("is_error"), "what it wrote so far: %r" % a, r)
    b = r.results(2)[0]["content"]
    check("early\nlate\n[Exit code 0]" in b, "the rest: " + b, r)
    check(b.count("[Background job %s ended with exit code 5; output in %s]" % m.groups()) == 1,
          "its end: " + b, r)
    r.cleanup()


@test
def bash_background_job_does_not_hang():
    r = Run([msg([tool("bash", {"command": "sleep 20 & echo started"})], "tool_use"),
             msg([text("ok")])])
    check("started" in r.results(1)[0]["content"], "output captured", r)
    check(r.elapsed < 8, "returned promptly (%.1fs)" % r.elapsed, r)
    r.cleanup()


@test
def bash_output_flood_is_capped():
    r = Run([msg([tool("bash", {"command": "head -c 3000000 /dev/zero | tr '\\0' x >&2; echo END"})],
                 "tool_use"), msg([text("ok")])])
    c = r.results(1)[0]["content"]
    check("bytes omitted" in c and "END" in c, "head+tail with marker", r)
    check(len(c) < 100000, "capped size (%d)" % len(c), r)
    r.cleanup()


@test
def bash_binary_output_is_valid_utf8():
    r = Run([msg([tool("bash", {"command": "printf 'a\\000b\\377c\\n'"})], "tool_use"),
             msg([text("ok")])])
    c = r.results(1)[0]["content"]
    check(c.startswith("a?b?c"), "NUL and invalid bytes replaced: %r" % c[:10], r)
    r.cleanup()


@test
def retry_on_529():
    r = Run([{"status": 529, "json": {"type": "error", "error": {
                "type": "overloaded_error", "message": "Overloaded"}},
              "headers": {"retry-after": "0"}},
             msg([text("after retry")])])
    check(r.code == 0 and "after retry" in r.out, "recovered", r)
    check(len(r.requests) == 2, "two attempts", r)
    r.cleanup()


@test
def no_retry_on_400():
    r = Run([{"status": 400, "json": {"type": "error", "error": {
                "type": "invalid_request_error", "message": "bad thing"}},
              "headers": {"request-id": "req_123"}}])
    check(r.code != 0, "fails", r)
    check(len(r.requests) == 1, "no retry", r)
    check("bad thing" in r.err and "req_123" in r.err, "error + request id shown", r)
    r.cleanup()


@test
def truncated_body_is_retried():
    good = msg([text("whole")])
    bad = dict(good)
    bad["truncate"] = 10
    r = Run([bad, good])
    check(r.code == 0 and "whole" in r.out, "retry after truncation", r)
    r.cleanup()


@test
def chunked_one_byte():
    s = msg([text("chunky reply")])
    s["chunk"] = 1
    r = Run([s])
    check("chunky reply" in r.out, "1-byte chunks decoded", r)
    r.cleanup()


@test
def chunked_odd_sizes():
    for size in (2, 3, 13, 255, 4096):
        s = msg([text("x" * 3000 + "tail")])
        s["chunk"] = size
        r = Run([s])
        check("tail" in r.out, "chunk size %d" % size, r)
        r.cleanup()


@test
def max_tokens_with_tool_use_not_run():
    r = Run([msg([tool("bash", {"command": "touch should_not_exist"})], "max_tokens"),
             msg([text("ok")])])
    check(not os.path.exists(r.path("should_not_exist")), "tool not run", r)
    res = r.results(1)
    check(res and res[0].get("is_error") and "max_tokens" in res[0]["content"],
          "error result sent", r)
    r.cleanup()


@test
def three_cut_off_replies_in_a_row_stop_the_turn():
    """Not three in all: a call that ran starts the count again. What was sent
    stays, and the next message goes on from there."""
    cut = lambda i: msg([tool("bash", {"command": "touch cut"}, "c%d" % i)], "max_tokens")
    ran = msg([tool("bash", {"command": "echo ran"}, "r1")], "tool_use")
    r = Run([cut(1), cut(2), ran, cut(3), cut(4), cut(5), msg([text("Fine.")])], prompt=None,
            stdin=b"go\nsmaller\n")
    check(len(r.requests) == 7 and not os.path.exists(r.path("cut")), "%d requests" % len(r.requests), r)
    check(r.err.count("Stopped after three replies in a row") == 1 and "Fine." in r.out, "stops, goes on", r)
    last = r.requests[6][1]["messages"][-1]["content"]
    check(last[0]["tool_use_id"] == "c5" and last[-1]["text"] == "smaller", "kept: %r" % last, r)
    r.cleanup()
    r = Run([cut(1), cut(2), cut(3)])
    check(r.code == 1 and len(r.requests) == 3, "-p: exit status 1", r)
    r.cleanup()


@test
def pause_turn_resends():
    r = Run([msg([text("part one")], "pause_turn"), msg([text("part two")])])
    check(len(r.requests) == 2, "resent", r)
    check(r.requests[1][1]["messages"][-1]["role"] == "assistant", "ends with assistant", r)
    check(len(INVALID) == 1 and "does not end with the user" in INVALID.pop(), "right only here", r)
    check("part two" in r.out, "continued", r)
    r.cleanup()


@test
def refusal_never_runs_tools():
    r = Run([msg([tool("bash", {"command": "touch refused"})], "refusal")])
    check(not os.path.exists(r.path("refused")), "tool not run", r)
    check(r.code != 0, "reported as error", r)
    r.cleanup()


@test
def unknown_tool_is_error_result():
    r = Run([msg([tool("nope", {})], "tool_use"), msg([text("ok")])])
    res = r.results(1)[0]
    check(res.get("is_error") and "Unknown tool" in res["content"], "unknown tool", r)
    r.cleanup()


@test
def server_silence_times_out():
    r = Run([{"delay": 20, **msg([text("late")])}],
            env={"CODEOSX_TIMEOUT": "5", "CODEOSX_MAX_RETRIES": "0"}, timeout=30)
    check(r.code != 0 and r.elapsed < 18, "idle timeout (%.1fs)" % r.elapsed, r)
    r.cleanup()


@test
def no_limit_on_tool_calls():
    loop = [msg([tool("bash", {"command": "true"}, "t%d" % i)], "tool_use") for i in range(60)]
    r = Run(loop + [msg([text("All done.")])], timeout=60)
    check(len(r.requests) == 61 and r.code == 0 and "All done." in r.out, "goes on to the end", r)
    r.cleanup()


@test
def keepalive_reuses_connection():
    r = Run([msg([tool("bash", {"command": "true"}, "t1")], "tool_use"),
             msg([tool("bash", {"command": "true"}, "t2")], "tool_use"),
             msg([text("done")])], keepalive=True)
    check(r.code == 0 and len(r.requests) == 3, "three requests", r)
    check(r.connections == 1, "one connection (got %d)" % r.connections, r)
    r.cleanup()


@test
def keepalive_server_drop_is_transparent():
    # The server closes after the first response without saying so; the
    # client must notice on reuse and reconnect without a user-visible retry.
    first = msg([tool("bash", {"command": "true"})], "tool_use")
    first["close_silently"] = True
    r = Run([first, msg([text("done")])], keepalive=True)
    check(r.code == 0 and "done" in r.out, "recovered", r)
    check("Retrying" not in r.err, "no visible retry", r)
    r.cleanup()


@test
def clear_forgets_files_read():
    def session(lines):
        return Run([msg([tool("bash", {"command": "echo orig > c.txt"})], "tool_use"),
                    msg([tool("read", {"filePath": "c.txt"})], "tool_use"),
                    msg([text("read it")]),
                    msg([tool("edit", {"filePath": "c.txt", "oldString": "orig",
                                            "newString": "new"})], "tool_use"),
                    msg([text("ok")])], prompt=None, stdin=lines)
    r = session(b"first\nsecond\n")
    check(not r.results(4)[0].get("is_error"), "same conversation: edit allowed", r)
    r.cleanup()
    r = session(b"first\n/clear\nsecond\n")
    check("\n\nNew chat with opus. Type /model to change the model.\n\n> " in r.out, "cleared", r)
    check(len(r.requests[3][1]["messages"]) == 1, "new conversation starts empty", r)
    res = r.results(4)[0]
    check(res.get("is_error") and "not been read" in res["content"],
          "after /clear the file must be read again", r)
    r.cleanup()


# --------------------------------------------------------------------------
# Interactive (pseudo-terminal) tests
# --------------------------------------------------------------------------

def pty_read(p, master, wait=0.05):
    """What p printed next: b"" once it has exited and all of it was read,
    None if there is nothing yet. Callers keep the slave open until then:
    when its last user closes it, the system may drop what was not read."""
    exited = False
    while True:
        if select.select([master], [], [], wait)[0]:
            try:
                return os.read(master, 65536)
            except OSError:
                return b""
        if exited:
            return b""
        if p.poll() is None:
            return None
        exited = True           # what it printed just before may still be there
        wait = 0


def run_pty(script, prompt="hi", args=(), env_extra=None, key=None):
    """Run under a pty; send key when the API key prompt appears."""
    import pty
    mock = Mock(script)
    d = tempfile.mkdtemp(prefix="codeosx-pty-")
    env = dict(os.environ, ANTHROPIC_API_KEY="sk-test-0123456789",
               CODEOSX_USE_HTTPS="0", CODEOSX_API_HOST="127.0.0.1",
               CODEOSX_API_PORT=str(mock.port), TERM="xterm", NO_COLOR="1")
    env.update(env_extra or {})
    env = {k: v for k, v in env.items() if v is not None}
    master, slave = pty.openpty()
    p = subprocess.Popen([BINARY, "-p", prompt] + list(args), cwd=d, env=env,
                         stdin=slave, stdout=slave, stderr=slave, close_fds=True)
    out = b""
    deadline = time.time() + 20
    while time.time() < deadline:
        data = pty_read(p, master)
        if data == b"":
            break
        out += data or b""
        if key is not None and b"Key will be saved at" in out and out.endswith(b"API key: "):
            os.write(master, key.encode() + b"\n")
            key = None
    p.wait(timeout=10)
    os.close(slave)
    os.close(master)
    mock.close()
    return p.returncode, out.decode("utf-8", "replace"), d, mock.requests


@test
def pty_tool_line_escapes_control_chars():
    cmd = "touch ran # \x1b[2K\x1b[1Ahidden"
    code, out, d, reqs = run_pty([msg([tool("bash", {"command": cmd})], "tool_use"),
                                  msg([text("ok")])])
    check(os.path.exists(os.path.join(d, "ran")), "ran:\n" + out)
    check("\x1b[2K" not in out and "^[[2K" in out, "ESC shown as ^[:\n" + repr(out))
    shutil.rmtree(d, ignore_errors=True)


def pty_resize(rows, cols):
    """For run_pty_keys: instead of bytes, resize the terminal (and tell it)."""
    def go(p, master):
        import fcntl
        import signal
        import struct
        import termios
        fcntl.ioctl(master, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
        p.send_signal(signal.SIGWINCH)
    return go


def _ctty():
    import fcntl
    import termios
    os.setsid()
    fcntl.ioctl(0, termios.TIOCSCTTY, 0)


def running(pid):
    """A process that exists and is not a zombie."""
    p = subprocess.run(["ps", "-o", "stat=", "-p", str(pid)], stdout=subprocess.PIPE)
    st = p.stdout.decode().strip()
    return st != "" and not st.startswith("Z")


def job(command, id_="toolu_1"):
    return tool("bash", {"command": command, "background": True}, id_)


def job_dir():
    """A directory with a script j: a shell and its child that write their ids and stay."""
    d = tempfile.mkdtemp(prefix="cj-", dir="/tmp")
    with open(d + "/j", "w") as f:
        f.write("echo $$ > %s/a; sleep 300 & echo $! > %s/b; wait\n" % (d, d))
    with open(d + "/w", "w") as f:      # waits for the file go
        f.write("echo $$ > %s/w.id; until test -f %s/go; do sleep 0.1; done\n" % (d, d))
    return d


def job_pids(d):
    return [int(open(os.path.join(d, n)).read()) for n in "ab"]


def all_gone(pids):
    end = time.time() + 5
    while any(running(p) for p in pids) and time.time() < end:
        time.sleep(0.05)
    return not any(running(p) for p in pids)


@test
def background_job_goes_on_and_reports_its_end():
    look = "cat /tmp/codeosx-$PPID-1.log; ls -l /tmp/codeosx-$PPID-1.log | cut -c1-10"
    ended = "touch go; while kill -0 `cat id` 2>/dev/null; do sleep 0.1; done; "
    r = Run([msg([job("echo $$ > id; echo first; until test -f go; do sleep 0.1; done; echo last >&2; exit 3")],
                 "tool_use"),
             msg([tool("bash", {"command": look})], "tool_use"),
             msg([tool("bash", {"command": ended + look})], "tool_use"),
             msg([job("echo oops; exit 7")], "tool_use"),
             msg([text("ok")])])
    a, b, c, e = [r.results(i)[0]["content"] for i in (1, 2, 3, 4)]
    m = re.match(r"first\n\[Still running, now as background job (\d+); output in "
                 r"(/tmp/codeosx-\d+-1\.log)\. Stop it with kill -TERM -\1\]$", a)
    check(m, "started: " + a, r)
    check(b == "first\n-rw-------\n[Exit code 0]", "still running: " + b, r)
    note = "[Background job %s ended with exit code 3; output in %s]" % m.groups()
    check(c == "first\nlast\n-rw-------\n[Exit code 0]\n" + note, "its end: " + c, r)
    check(e == "oops\n[Exit code 7]", "what fails at once is a plain result: " + e, r)
    check(r.out.count(note) == 1 and re.search(r"o Bash echo [^\n]*\.\.\.  background job \d+\n", r.out),
          "shown, though the command fills the row", r)
    check(not os.path.exists(m.group(2)), "the file is removed at the end", r)
    r.cleanup()


@test
def background_jobs_stop_with_codeosx():
    """At a normal end, and killed or hung up: in -p, in a turn, at the prompt."""
    d = job_dir()
    start = msg([job(". %s/j" % d)], "tool_use")
    r = Run([start, msg([text("ok")])])
    check(r.code == 0 and all_gone(job_pids(d)), "stopped at the end", r)
    r.cleanup()
    slow = dict(msg([text("late")]), delay=5)       # (stopped long before that)
    for sig, args, script, when in (
            (signal.SIGTERM, ("-p", "hi"), [start, slow], b"background job"),
            (signal.SIGHUP, (), [start, slow], b"background job"),
            (signal.SIGHUP, (), [start, msg([text("Ready.")])], b"Ready.")):
        for n in "ab":
            os.unlink(os.path.join(d, n))
        seen = []
        files = []

        def hit(p, master):
            seen.extend(job_pids(d))
            files.extend(glob.glob("/tmp/codeosx-%d-*.log" % p.pid))
            check(all(running(x) for x in seen), "running before")
            p.send_signal(sig)
        out, reqs = run_pty_keys(script, ([] if args else [(b">", b"go\r")]) + [(when, hit)],
                                 ui_env(), args=args, settle=when == b"Ready.")
        check(len(seen) == 2 and all_gone(seen), "signal %d %r: jobs stopped\n%s" % (sig, args, out))
        check(not files or not os.path.exists(files[0]), "file removed: %r" % files)
        check(len(files) == 1, "one file: %r" % files)
    shutil.rmtree(d, ignore_errors=True)


@test
def nohup_keeps_codeosx_running():
    """Ending jobs on a hangup must not undo nohup."""
    r = Run([msg([tool("bash", {"command": "kill -HUP $PPID; echo still"})], "tool_use"),
             msg([text("Here.")])], wrap=("nohup",))
    check(r.code == 0 and "Here." in r.out, "it went on", r)
    r.cleanup()


def spins(raw):
    """The spinner's frames in raw terminal output (its phrase alone)."""
    return re.findall(r"\r(\* [A-Z][A-Za-z ]* [-|/\\])(?=[\r\x1b])", re.sub(r"\x1b\[0?m", "", raw))


@test
def pty_running_call_shows_only_the_spinner():
    """A call is on the screen once, when it has ended; it is cut to fit."""
    for utf8, width in ((True, 80), (False, 80), (True, 30)):
        done, ell = (u"\u2022", u"\u2026") if utf8 else ("o", "...")
        for cmd in ("sleep 1; echo hi", "sleep 1; echo hi; : " + "x" * 90):
            out, reqs = run_pty_keys([msg([tool("bash", {"command": cmd})], "tool_use"), msg([text("ok")])],
                                     [], ui_env(**({} if utf8 else {"LC_ALL": "C"})), size=(24, width))
            check(out.count("Bash") == 1 and len(spins(out.split("Bash")[0])) >= 4,
                  "the spinner, then the call:\n" + repr(out))
            line = [l for l in last_states(out).split("\n") if "Bash" in l][0]
            check(line.startswith(done + " Bash sleep 1; echo hi") and len(line) < width, "its line: %r" % line)
            check((ell in line) == (len(cmd) > 20), "cut if it is long: %r" % line)
            check("\n" + line + "\n  | hi\n\nok" in last_states(out), "blank lines:\n" + last_states(out))


@test
def nothing_goes_on_after_the_end():
    """A job's child that ignores SIGTERM, one whose shell has ended, and a
    command in the foreground, when CodeOSX ends or is killed."""
    d = job_dir()
    stay = "sh -c 'echo $$ > %s/%s; trap \"\" TERM; while :; do sleep 0.2; done'"
    a, b = stay % (d, "a"), stay % (d, "b")
    r = Run([msg([job(a + " & wait"), job(b + " & sleep 1.3", "t2")], "tool_use"),
             msg([tool("bash", {"command": "sleep 0.6"})], "tool_use"), msg([text("ok")])])
    check(r.code == 0 and "ended with exit code 0" in json.dumps(r.requests[2][1]), "one shell ended", r)
    check(all_gone(job_pids(d)), "stopped at the end", r)
    r.cleanup()
    for sig in (signal.SIGTERM, signal.SIGHUP):
        for n in "ab":
            os.unlink(os.path.join(d, n))
        seen = []

        def hit(p, master):
            end = time.time() + 10
            while time.time() < end and not all(os.path.exists(os.path.join(d, n)) and
                                                os.path.getsize(os.path.join(d, n)) for n in "ab"):
                time.sleep(0.05)
            seen.extend(job_pids(d))
            p.send_signal(sig)
        run_pty_keys([msg([tool("bash", {"command": "%s & %s" % (a, b)})], "tool_use"), msg([text("late")])],
                     [(b"* ", hit)], ui_env())
        check(len(seen) == 2 and all_gone(seen), "signal %d: the running command stopped" % sig)
    shutil.rmtree(d, ignore_errors=True)


@test
def job_note_after_a_long_result():
    """The result of the running call stays whole when a job's note joins it."""
    wait = "until test -f go; do sleep 0.05; done"
    r = Run([msg([job(wait), tool("bash", {"command": "sleep 1.5; touch go; sleep 0.5; i=0; while [ $i -lt 400 ]; do "
                                           "echo $i d\u00e9j\u00e0 vu; i=$((i+1)); done; exit 5"}, "t2")], "tool_use"),
             msg([text("ok")])])
    got = r.results(1)[1]["content"]
    want = "".join(u"%d d\u00e9j\u00e0 vu\n" % i for i in range(400)) + "[Exit code 5]\n[Background job "
    check(got.startswith(want) and got.endswith("]") and "ended with exit code 0; output in" in got[len(want):],
          "all of it, then the note: %d characters, %r" % (len(got), got[-200:]), r)
    r.cleanup()


def bashes(*commands):
    """A reply with a bash call for each, ids t0, t1, ..."""
    return msg([tool("bash", {"command": c}, "t%d" % i) for i, c in enumerate(commands)], "tool_use")


def wait_for(*names):
    return "until %s; do sleep 0.05; done; " % " && ".join("test -f %s" % n for n in names)


@test
def bash_calls_in_a_row_run_at_the_same_time():
    """Each waits for the others, so one after another they would never end.
    The results are in the order of the calls, not of their ends; the user sees
    them as they end."""
    r = Run([bashes("touch a; " + wait_for("b", "c") + "sleep 0.5; echo one",
                    "touch b; " + wait_for("a", "c") + "echo two; exit 3",
                    "touch c; " + wait_for("a", "b") + "echo three >&2"), msg([text("ok")])],
            env={"CODEOSX_BASH_WAIT": "10"})
    got = [(b["tool_use_id"], b["content"]) for b in r.results(1)]
    check(got == [("t0", "one\n[Exit code 0]"), ("t1", "two\n[Exit code 3]"), ("t2", "three\n[Exit code 0]")],
          "results: %r" % got, r)
    check(r.out.index("| one") > max(r.out.index("| two"), r.out.index("| three")), "the last to end, last", r)
    r.cleanup()


@test
def bash_calls_wait_for_other_tools():
    """Only calls in a row overlap: what comes after a write sees the file, and
    the write waits for the command before it."""
    r = Run([msg([tool("bash", {"command": "sleep 0.5; ls; touch first"}, "t0"),
                  tool("write", {"filePath": "w.txt", "content": "new\n"}, "t1"),
                  tool("bash", {"command": "cat first w.txt"}, "t2")], "tool_use"), msg([text("ok")])])
    got = [b["content"] for b in r.results(1)]
    check(got[0] == "(no output)\n[Exit code 0]" and got[2] == "new\n[Exit code 0]", "in order: %r" % got, r)
    r.cleanup()


@test
def bash_calls_run_eight_at_a_time():
    """The first eight wait for each other; the ninth starts when one has ended,
    any of them: here the third, and the others wait for what the ninth makes."""
    names = ["r%d" % i for i in range(8)]
    first = ["touch %s; %s%secho %s" % (n, wait_for(*names), "test -f r8 && echo early; " if n == "r2"
                                        else wait_for("r8"), n) for n in names]
    r = Run([bashes(*(first + ["touch r8; echo r8", "echo r9", "echo r10"])), msg([text("ok")])],
            env={"CODEOSX_BASH_WAIT": "15"})
    got = [b["content"].split("\n") for b in r.results(1)]
    check(got[2] == ["r2", "[Exit code 0]"], "the ninth waits for the third: %r" % got, r)
    check([g[-2] for g in got] == names + ["r8", "r9", "r10"], "all, in order: %r" % got, r)
    r.cleanup()


@test
def bash_flood_beside_a_slow_command():
    """The output of a later call is read while the first one is waited for: it
    ends only if its 3 MB get through."""
    r = Run([bashes(wait_for("done") + "echo first",
                    "head -c 3000000 /dev/zero | tr '\\0' x; echo END; touch done"), msg([text("ok")])],
            env={"CODEOSX_BASH_WAIT": "15"})
    a, b = [x["content"] for x in r.results(1)]
    check(a == "first\n[Exit code 0]", "the first: " + a[:200], r)
    check("bytes omitted" in b and b.endswith("END\n[Exit code 0]") and len(b) < 90000, "the flood: " + b[-200:], r)
    r.cleanup()


@test
def bash_calls_in_a_row_with_a_bad_one():
    r = Run([msg([tool("bash", {"command": "echo a"}, "t0"), tool("bash", {}, "t1"), tool("nope", {}, "t2"),
                  tool("bash", {"command": "echo b"}, "t3")], "tool_use"), msg([text("ok")])])
    got = [b["content"] for b in r.results(1)]
    check(got == ["a\n[Exit code 0]", "Missing required parameter: command", "Unknown tool: nope",
                  "b\n[Exit code 0]"], "each its own: %r" % got, r)
    r.cleanup()


@test
def bash_calls_in_a_row_become_jobs_together():
    r = Run([bashes("echo a; sleep 20", "echo b; sleep 20", "echo c; sleep 20"), msg([text("ok")])],
            env={"CODEOSX_BASH_WAIT": "2"})
    got = [b["content"] for b in r.results(1)]
    check(all(g.startswith("%s\n[Still running, now as background job " % c) for g, c in zip(got, "abc")),
          "three jobs: %r" % got, r)
    check(len(set(re.findall(r"/tmp/codeosx-\d+-\d+\.log", "".join(got)))) == 3, "a file each: %r" % got, r)
    check(r.elapsed < 5.5, "after one wait, not three: %.1fs" % r.elapsed, r)
    r.cleanup()


@test
def pty_bash_calls_are_shown_as_they_end():
    """The first takes longest, the third is done first: shown third, second,
    first, each once with its own time, and the spinner below what is there.
    What has been printed is not touched again. The model gets them in order."""
    cmds = ["sleep 2.2; echo a", "sleep 1.4; echo b", "sleep 0.6; echo c"]
    out, reqs = run_pty_keys([bashes(*cmds), msg([text("ok")])], [], ui_env())
    plain = last_states(out)
    check(re.search(u"\u2022 Bash sleep 0.6; echo c(  1\\.\\ds)?\n  \\| c\n\n\u2022 Bash sleep 1.4; echo b  \\d\\.\\ds\n  \\| b\n\n"
                    u"\u2022 Bash sleep 2.2; echo a  \\d\\.\\ds\n  \\| a\n\nok", plain), "in the order they end:\n" + plain)
    parts = out.split("Bash ")
    check(len(parts) == 4 and all(len(spins(p)) >= 2 for p in parts[:3]), "the spinner before each:\n" + repr(out))
    check(len(set(f[:-2] for p in parts[1:3] for f in spins(p))) == 1, "its phrase stays:\n" + repr(out))
    check(not re.search(r"\x1b\[\d*[AHJ]", out), "the cursor never goes up:\n" + repr(out))
    got = [b["content"] for b in reqs[1][1]["messages"][-1]["content"]]
    check(got == ["%s\n[Exit code 0]" % c for c in "abc"], "for the model, in order: %r" % got)


@test
def pty_esc_stops_all_commands_together():
    """Three that ignore SIGTERM take one second, not three. One that had ended
    keeps its result, and what had not started is not run."""
    d = job_dir()
    stay = "echo $$ > %s/%s; trap '' TERM; echo %s; while :; do sleep 0.2; done"
    calls = [stay % (d, "a", "a"), "echo quick", stay % (d, "b", "b"), stay % (d, "c", "c")]
    script = bashes(*calls)
    script["json"]["content"].append(tool("write", {"filePath": d + "/no", "content": "x"}, "t4"))
    seen = []
    when = []

    def stop(p, master):
        end = time.time() + 10
        while time.time() < end and not all(os.path.exists("%s/%s" % (d, n)) and
                                            os.path.getsize("%s/%s" % (d, n)) for n in "abc"):
            time.sleep(0.05)
        time.sleep(0.5)
        seen.extend(int(open("%s/%s" % (d, n)).read()) for n in "abc")
        when.append(time.time())
        os.write(master, b"\x1b")

    def again(p, master):
        when.append(time.time())
        os.write(master, b"why\r")
    out, reqs = run_pty_keys([script, msg([text("Fine.")])],
                             [(PROMPT, b"go\r"), (b"| quick", stop), (PROMPT, again), (b"Fine.", b"/quit\r")],
                             ui_env(), args=(), ctty=True)
    got = [b["content"] for b in reqs[1][1]["messages"][-1]["content"] if b["type"] == "tool_result"]
    check(got == ["a\n" + CANCELED, "quick\n[Exit code 0]", "b\n" + CANCELED, "c\n" + CANCELED, NOT_RUN],
          "results: %r\n%s" % (got, out))
    check(when[1] - when[0] < 2.5, "together: %.1fs" % (when[1] - when[0]))
    check(len(seen) == 3 and all_gone(seen) and not os.path.exists(d + "/no"), "all stopped")
    shutil.rmtree(d, ignore_errors=True)


@test
def commands_in_a_row_stop_with_codeosx():
    d = job_dir()
    stay = "echo $$ > %s/%s; trap '' TERM; while :; do sleep 0.2; done"
    for sig in (signal.SIGTERM, signal.SIGHUP):
        seen = []

        def hit(p, master):
            end = time.time() + 30
            while time.time() < end and not all(os.path.exists("%s/%s" % (d, n)) and
                                                os.path.getsize("%s/%s" % (d, n)) for n in "xyz"):
                time.sleep(0.05)
            seen.extend(int(open("%s/%s" % (d, n)).read()) for n in "xyz")
            p.send_signal(sig)
        run_pty_keys([bashes(*[stay % (d, n) for n in "xyz"]), msg([text("late")])], [(b"* ", hit)], ui_env())
        check(len(seen) == 3 and all_gone(seen), "signal %d: all stopped" % sig)
        for n in "xyz":
            os.unlink("%s/%s" % (d, n))
    shutil.rmtree(d, ignore_errors=True)


@test
def command_that_closes_its_output_can_be_moved():
    r = Run([msg([tool("bash", {"command": "echo up; exec >&- 2>&-; sleep 20"})], "tool_use"), msg([text("ok")])],
            env={"CODEOSX_BASH_WAIT": "1"})
    got = r.results(1)[0]["content"]
    check(got.startswith("up\n[Still running, now as background job ") and r.elapsed < 10, got, r)
    r.cleanup()


def fail(why):
    return {"status": 400, "json": {"type": "error", "error": {"type": "invalid_request_error", "message": why}}}


@test
def pty_note_outlives_a_failed_turn():
    """The end of a job and the output of a !COMMAND go along with the next
    message when the turn that had them fails."""
    d = job_dir()

    def end_it(p, master):
        os.write(master, b"te")
        time.sleep(0.2)
        open(d + "/go", "w").close()

    out, reqs = run_pty_keys(
        [msg([job(". %s/w; exit 4" % d)], "tool_use"), msg([text("Runs.")]), fail("Not now."), fail("Nope."),
         fail("Never."), msg([text("Fine.")])],
        [(b">", b"one\r"), (b"Runs.", b"!echo mine\r"), (b"Not now.", end_it), (b"Nope.", b"ll\r"),
         (b"Never.", b"again\r"), (b"Fine.", b"/quit\r")], ui_env(), args=(), ctty=True, settle=True)
    check(len(reqs) == 6, "six requests, not %d:\n%s" % (len(reqs), out))
    sent = [r[1]["messages"][-1]["content"][-1].get("text", "") for r in reqs[3:]]
    for s, last in zip(sent, ("not by the user.]", "\ntell", "\nagain")):
        check(s.count("ended with exit code 4") == 1 and s.count("$ echo mine\nmine\n") == 1 and s.endswith(last),
              "with %r: %r\n%s" % (last, s, out))
    check("tell" not in sent[2] and "The note above" not in sent[1], "a failed message itself is not repeated: %r" % sent)
    shutil.rmtree(d, ignore_errors=True)


@test
def pty_job_in_a_narrow_window():
    out, reqs = run_pty_keys([msg([job("sleep 20; echo a b c d e f g")], "tool_use"), msg([text("Up.")])],
                             [(b"Up.", b"")], ui_env(), size=(24, 40))
    check(re.search(u"\u2022 Bash sleep [^\n]*\u2026  background job \\d+\n", last_states(out)),
          "the command is cut, not its state:\n" + last_states(out))


@test
def pty_sub_agent_in_the_background():
    """codeosx -p as a background job: found without being in PATH, with the
    model and effort chosen here; its answer wakes the parent."""
    out, reqs = run_pty_keys(
        [msg([job("codeosx -p 'Count the files'")], "tool_use"),
         dict(msg([text("There are 3 files.")]), delay=2.5), msg([text("Started.")]),
         msg([tool("bash", {"command": "tail -n 5 /tmp/codeosx-$PPID-1.log"})], "tool_use"), msg([text("All done.")])],
        [(b">", b"/model sonnet\r"), (b"claude-sonnet-5-6", b"/effort low\r"), (b"Effort", b"go\r"),
         (b"All done.", b"/quit\r")], ui_env(), args=(), ctty=True, settle=True)
    plain = last_states(out)
    check(len(reqs) == 5, "requests: %d\n%s" % (len(reqs), plain))
    parent, child = reqs[0][1], reqs[1][1]
    check("Count the files" in json.dumps(child["messages"]) and len(child["messages"]) == 1, "its own chat")
    check((child["model"], child["output_config"]) == (parent["model"], parent["output_config"])
          == ("claude-sonnet-5-6", {"effort": "low"}), "same model and effort: %r" % child["output_config"])
    check("codeosx -p" in parent["system"] and "codeosx -p" not in child["system"], "who is told")
    check(re.search(r"Started\.\n\s*(\[answered [^\n]*\n\n)?\[Background job \d+ ended with exit code 0;", plain), "woken:\n" + plain)
    check("There are 3 files.\\n" in json.dumps(reqs[4][1]["messages"][-1]), "its answer:\n" + plain)


@test
def pty_background_job_notes():
    """A job that ends while a message is being typed starts a turn too, with
    the text still in the prompt; Esc in its first second stops it like any
    command; /clear stops jobs."""
    d = job_dir()
    pids = []

    def wait_for_end(p, master):
        with open(d + "/w.id") as f:
            pid = int(f.read())
        os.write(master, b"ne")
        time.sleep(0.2)
        open(d + "/go", "w").close()

    def grab(p, master):
        pids.extend(job_pids(d))
        os.write(master, b"/clear\r")

    out, reqs = run_pty_keys(
        [msg([job("echo up; . %s/w; exit 4" % d)], "tool_use"), msg([text("Runs.")]), msg([text("Seen.")]),
         msg([text("Next.")]), msg([job("sleep 300")], "tool_use"),
         msg([job(". %s/j" % d)], "tool_use"), msg([text("Both up.")])],
        [(b">", b"one\r"), (b"Runs.", wait_for_end), (b"Seen.", b"xt\r"), (b"Next.", b"three\r"),
         (b"* ", lambda p, master: (time.sleep(0.5), os.write(master, b"\x1b"))),
         (b"interrupted", b"four\r"), (b"Both up.", grab), (b"commands", b"/quit\r")],
        ui_env(), args=(), ctty=True)
    plain = last_states(out)
    check(re.search(u"\u2022 Bash echo up; \\. %s/w; exit 4  background job \\d+  [\\d.]+s\n  \\| up\n\nRuns\\.\n" % re.escape(d), plain),
          "moved, with its output so far:\n" + plain)
    check(re.search(r"Runs\.\n\n\[Background job \d+ ended with exit code 4; output in\s[^\n]*\]\n\nSeen\.\n\n> next\n\nNext\.", plain),
          "at once, and the text is still there:\n" + plain)
    check("ended with exit code 4" in json.dumps(reqs[2][1]["messages"][-1]) and
          reqs[3][1]["messages"][-1]["content"][-1]["text"] == "next", "told: %r" % reqs[2][1]["messages"][-1])
    check("\n\n\n" not in plain.split("> one")[1].split("> /clear")[0], "single blank lines:\n" + plain)
    check(len(pids) == 2 and all_gone(pids), "/clear stops jobs:\n" + plain)
    shutil.rmtree(d, ignore_errors=True)


@test
def pty_job_end_wakes_the_model():
    """A job that ends while nothing is typed starts a turn by itself: the
    note where the prompt was, then the reply. The model is told that it is
    not from the user. Several at once make one turn; also from a job that
    ended before the prompt was back."""
    d = job_dir()
    note = r"\[Background job \d+ ended with exit code %d; output in\s[^\n]*\]"

    def go(p, master):
        open(d + "/go", "w").close()

    out, reqs = run_pty_keys(
        [msg([job(". %s/w; exit 4" % d), job("sleep 1.5; exit 5", "t2")], "tool_use"),
         msg([text("Both run.")]), msg([text("Five ended.")]), msg([text("Four ended.")])],
        [(b">", b"one\r"), (b"Five ended.", go), (b"Four ended.", b"/quit\r")],
        ui_env(), args=(), ctty=True)
    plain = last_states(out)
    check(re.search(r"Both run\.\n\n" + note % 5 + r"\n\nFive ended\.\n\n" + note % 4
                    + r"\n\nFour ended\.\n\n> /quit", plain), "note, then the reply:\n" + plain)
    check(len(reqs) == 4, "one request each: %d" % len(reqs))
    sent = reqs[2][1]["messages"][-1]
    check(sent["role"] == "user" and re.search(note % 5, json.dumps(sent).replace("\\n", " "))
          and "sent by CodeOSX, not by the user" in json.dumps(sent), "told: " + json.dumps(sent))
    check("You will be woken when it ends]" in json.dumps(reqs[1][1]["messages"][-1]), "announced")
    r = Run([msg([job("sleep 30")], "tool_use"), msg([text("ok")])])
    check("be woken" not in r.results(1)[0]["content"], "not with -p", r)
    r.cleanup()
    shutil.rmtree(d, ignore_errors=True)


@test
def pty_job_end_that_wakes_nobody():
    """The end of the user's own job, or of one stopped with SIGTERM, is shown
    at the prompt and told with the next message; a failed turn does not lose
    the note that started it."""
    d = job_dir()
    out, reqs = run_pty_keys(
        [msg([job("sleep 100")], "tool_use"), msg([text("Runs.")]), msg([text("Seen.")]),
         msg([job("sleep 1.3")], "tool_use"), msg([text("Short.")]), fail("No."), msg([text("End.")])],
        [(b">", b"one\r"), (b"Runs.", lambda p, master: subprocess.call(["pkill", "-TERM", "-P", str(p.pid), "sleep"])),
         (b"signal 15", b"two\r"), (b"Seen.", b"three\r"), (b"No.", b"four\r"), (b"End.", b"/quit\r")],
        ui_env(CODEOSX_BASH_WAIT="1"), args=(), ctty=True, settle=True)
    plain = last_states(out)
    check(re.search(r"\n\n\[Background job \d+ was killed by signal 15; output in\s[^\n]*\]\n\n> two", plain),
          "the note, then the prompt:\n" + plain)
    check(len(reqs) == 7, "no request of their own: %d\n%s" % (len(reqs), plain))
    two = json.dumps(reqs[2][1]["messages"][-1])
    check("killed by signal 15" in two and two.rstrip('"]}').endswith("two"), "told: " + two)
    four = json.dumps(reqs[6][1]["messages"][-1])
    check("ended with exit code 0" in four and four.rstrip('"]}').endswith("four"), "told again: " + four)
    shutil.rmtree(d, ignore_errors=True)


def run_pty_keys(script, keys, env_extra, args=("-p", "hi"), size=None, ctty=False,
                 settle=False, limit=60):
    """Run under a pty; keys is a list of (marker, bytes): send the bytes
    (or call them: pty_resize) once the marker has appeared in the output
    since the last send. size: (rows, cols) of the terminal. ctty: the pty
    is the controlling terminal (Ctrl-C typed sends SIGINT). settle: after
    the marker, wait until the output has been quiet for 0.15 s (2 s at
    most), so a redraw in progress ends before the next key (slow machines,
    sanitizers); without it keys may arrive while CodeOSX is drawing. limit:
    seconds until it is given up, on a slow or busy machine."""
    import pty
    mock = Mock(script)
    d = tempfile.mkdtemp(prefix="codeosx-pty-")
    env = dict(os.environ, ANTHROPIC_API_KEY="sk-test-0123456789",
               CODEOSX_USE_HTTPS="0", CODEOSX_API_HOST="127.0.0.1",
               CODEOSX_API_PORT=str(mock.port), LC_ALL=None, LC_CTYPE=None, LANG=None)
    env.update(env_extra)
    env = {k: v for k, v in env.items() if v is not None}
    master, slave = pty.openpty()
    if size is not None:
        import fcntl
        import struct
        import termios
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", size[0], size[1], 0, 0))
    p = subprocess.Popen([BINARY] + list(args), cwd=d, env=env,
                         stdin=slave, stdout=slave, stderr=slave, close_fds=True,
                         preexec_fn=_ctty if ctty else None)
    out = b""
    pos = 0
    keys = list(keys)
    deadline = time.time() + limit
    while time.time() < deadline:
        data = pty_read(p, master)
        if data == b"":
            break
        out += data or b""
        if data and keys and keys[0][0] in out[pos:]:
            k = keys.pop(0)[1]
            quiet_by = time.time() + 2
            while settle and time.time() < quiet_by:
                data = pty_read(p, master, 0.15)
                if not data:
                    break
                out += data
            if callable(k):
                k(p, master)
            else:
                os.write(master, k)
            pos = len(out)
    try:
        p.wait(timeout=10)
    finally:
        p.kill()
    os.close(slave)
    os.close(master)
    mock.close()
    shutil.rmtree(d, ignore_errors=True)
    return out.decode("utf-8", "replace"), mock.requests


@test
def effort_status_and_shell_commands():
    r = Run([msg([text("Saw it.")]), msg([text("one")])], prompt=None,
            stdin=b"/effort low\n/status\n!echo hi; exit 2\n/effort 5\n/effort nope\nfirst\n")
    check(len(r.requests) == 2, "two messages", r)
    check(r.requests[0][1]["output_config"]["effort"] == "low", "low sent", r)
    check(r.requests[1][1]["output_config"]["effort"] == "max", "5 is max", r)
    said = [r.requests[i][1]["messages"][-1]["content"][-1]["text"] for i in (0, 1)]
    check(said[0].strip() == "<user-shell-command>\n$ echo hi; exit 2\nhi\n[Exit code 2]\n</user-shell-command>",
          "the command and its output are a message: %r" % said[0], r)
    check(said[1] == "first", "sent once: %r" % said[1], r)
    check("Effort    low" in r.out and "Cost      $0.00 (see /cost)" in r.out, "status", r)
    check("x Bash echo hi; exit 2  exit 2" in r.out and "| hi" in r.out, "shown as a tool", r)
    check("costs more" in r.out and "Effort is one of" in r.out, "notes", r)
    r.cleanup()


@test
def pty_shell_command_starts_a_turn():
    """!COMMAND runs in the foreground, then its output is a message by itself.
    Still running after the wait, it goes on in the background: the model is
    told so at once, and again when it ends."""
    out, reqs = run_pty_keys(
        [msg([text("One file.")]), msg([text("It goes on.")]), msg([text("It failed.")])],
        [(PROMPT, b"!echo a.txt\r"), (b"One file.", b"!echo begun; sleep 2.5; exit 6\r"),
         (b"It failed.", b"/quit\r")], ui_env(CODEOSX_BASH_WAIT="1"), args=(), ctty=True, settle=True)
    plain = last_states(out)
    check(len(reqs) == 3, "three requests, not %d:\n%s" % (len(reqs), plain))
    said = [body["messages"][-1]["content"][-1]["text"] for h, body in reqs]
    check(said[0].strip() == "<user-shell-command>\n$ echo a.txt\na.txt\n[Exit code 0]\n</user-shell-command>", repr(said[0]))
    check(re.search(r"\$ echo begun; [^\n]*\nbegun\n\[Still running, now as background job (\d+); output in \S+ "
                    r"Stop it with kill -TERM -\1\. You will be woken when it ends\]\n</user", said[1]), "moved: " + repr(said[1]))
    check(re.match(r"\[Background job \d+ ended with exit code 6; output in ", said[2])
          and "user-shell-command" not in said[2], "its end: " + repr(said[2]))
    check(re.search(u"\n! ?echo a.txt\n\n\u2022 Bash echo a.txt\n  \\| a.txt\n\nOne file.\n\n!", plain), "layout:\n" + plain)


@test
def pty_stopped_shell_command_starts_no_turn():
    """Esc stops a !COMMAND and sends nothing; the next message takes it along."""
    out, reqs = run_pty_keys([msg([text("Bye.")])],
        [(PROMPT, b"!echo c; sleep 30\r"), (b"* ", lambda p, master: (time.sleep(0.5), os.write(master, b"\x1b"))), (b"interrupted", b"why\r"),
         (b"Bye.", b"/quit\r")], ui_env(), args=(), ctty=True, settle=True)
    check(len(reqs) == 1, "one request, not %d:\n%s" % (len(reqs), last_states(out)))
    said = reqs[0][1]["messages"][-1]["content"][-1]["text"]
    check(said == "<user-shell-command>\n$ echo c; sleep 30\nc\n[The human canceled this command]\n</user-shell-command>\n\nwhy", repr(said))


@test
def pty_messages_sent_during_a_turn_go_with_the_tool_results():
    """Several are one text after the results, with line breaks. They wait in
    grey above the prompt, and are printed where the model gets them."""
    script = [msg([text("I look."), tool("bash", {"command": "sleep 1.2; echo hi"})], "tool_use"),
              msg([text("Both seen.")])]
    keys = [(PROMPT, b"go\r"), (b"* ", b"first\r"), (b"> first", b"second"), (b"second", b"\r"),
            (b"Both seen.", b"/quit\r")]
    out, reqs = run_pty_keys(script, keys, ui_env(NO_COLOR=None), args=(), size=(40, 80), ctty=True)
    check(len(reqs) == 2, "two requests, not %d:\n%s" % (len(reqs), last_states(out)))
    sent = reqs[1][1]["messages"][-1]["content"]
    check([b["type"] for b in sent] == ["tool_result", "text"] and sent[1]["text"] == "first\nsecond",
          "one text after the results: %r" % sent)
    before = drawn(out, "Bash", (40, 80), True)[-1]
    check(re.search(r"\n\n\* [A-Z][A-Za-z ]* [-|/\\]\n\n~> first\n~> second\n> $", before),
          "spinner, sent, prompt:\n" + before)
    plain = last_states(out, (40, 80), True)
    plain = re.sub(r"(echo hi  )\d\.\ds", r"\1TIME", plain)
    check(u"\n~> go\n\n* I look.\n\n\u2022 Bash sleep 1.2; echo hi  TIME\n  | hi\n\n~> first\n~> second\n\n"
          u"* Both seen.\n\n~> /quit" in plain, "layout:\n" + plain)


@test
def pty_messages_sent_during_the_last_reply_start_a_turn():
    """Text not sent yet stays in the prompt, with the cursor where it was."""
    slow = msg([text("One.")])
    slow["delay"] = 1
    keys = [(PROMPT, b"go\r"), (b"* ", b"a\r"), (b"> a", b"b\r"), (b"> b", b"hal typed\x1b[1;5D\x1b[D"),
            (b"Two.", later(b"f")), (b"> half typed", b"\x15\x0b/quit\r")]
    out, reqs = run_pty_keys([slow, msg([text("Two.")])], keys, ui_env(), args=(), size=(40, 80), ctty=True)
    check(len(reqs) == 2 and reqs[1][1]["messages"][-1]["content"][0]["text"] == "a\nb",
          "one message: %r\n%s" % ([r[1]["messages"][-1] for r in reqs], out))
    plain = last_states(out, (40, 80))
    check("\n> go\n\nOne.\n\n> a\n> b\n\nTwo.\n\n> /quit" in plain, "layout:\n" + plain)


@test
def pty_commands_sent_during_a_turn_wait_for_its_end():
    """/ and ! lines run one by one after the turn; what was sent after them waits too."""
    keys = [(PROMPT, b"!sleep 1\r"), (b"* ", b"one\r"), (b"> one", b"!echo two\r"), (b"! echo two", b"/effort low\r"),
            (b"> /effort", b"three\r"), (b"ok three", b"/quit\r")]
    out, reqs = run_pty_keys([msg([tool("bash", {"command": "echo t"})], "tool_use"), msg([text("ok one")]),
                              msg([text("ok two")]), msg([text("ok three")])],
                             keys, ui_env(), args=(), size=(50, 80), ctty=True)
    plain = last_states(out, (50, 80))
    check(len(reqs) == 4, "four requests, not %d:\n%s" % (len(reqs), plain))
    sent = [body["messages"][-1]["content"][-1] for h, body in reqs]
    check(sent[0]["text"].startswith("<user-shell-command>\n$ sleep 1\n") and sent[0]["text"].endswith("\n\none"),
          "with the output of the command it was sent under: %r" % sent[0])
    check(sent[1]["type"] == "tool_result", "nothing with the results: %r" % sent[1])
    check(re.search(r"\ntwo\n(.*\n)*</user-shell-command>\s*$", sent[2]["text"]), "then the command: %r" % sent[2])
    check(sent[3]["text"] == "three" and reqs[3][1]["output_config"]["effort"] == "low", "then the rest: %r" % sent[3])
    at = [plain.find(x) for x in ("\n! sleep 1\n", "\n\n> one\n\n", "\n\nok one\n\n! echo two\n\n", "\n\nok two\n\n> /effort low\n\n",
                                  "\n\n> three\n\nok three\n\n> /quit")]
    check(-1 not in at and at == sorted(at), "in turn: %r\n%s" % (at, plain))


@test
def pty_esc_does_not_take_back_what_was_sent():
    """It stops the model; then what was sent goes out, and the text being typed stays."""
    keys = [(PROMPT, b"go\r"), (b"* ", b"stop that\r"), (b"> stop that", b"dra"),
            (b"> dra", later(b"\x1b", 0.8)), (b"Fine.", later(b"\x15/quit\r"))]
    out, reqs = run_pty_keys([msg([tool("bash", {"command": "sleep 9"})], "tool_use"), msg([text("Fine.")])],
                             keys, ui_env(), args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check(len(reqs) == 2, "two requests, not %d:\n%s" % (len(reqs), plain))
    sent = reqs[1][1]["messages"][-1]["content"]
    check(sent[0]["content"].endswith(CANCELED) and [b["text"] for b in sent[1:]] == [STOPPED, "stop that"], "sent: %r" % sent)
    check("\n\n[interrupted]\n\n> stop that\n\nFine.\n\n> /quit" in plain and "\r> dra\x1b[K\r\x1b[5C\x1b[?25h" in out,
          "layout:\n" + plain)


@test
def pty_message_dropped_early_goes_with_what_was_sent_after_it():
    """Nothing had run when the turn failed: the message sent meanwhile may
    make no sense alone. Once, and not after /clear. One stopped with Esc is
    not dropped at all."""
    def wait(m):
        m["delay"] = 1.2
        return m
    out, reqs = run_pty_keys(
        [wait(msg([text("Never seen.")])), msg([text("One.")]), wait(fail("No.")), msg([text("Two.")]),
         wait(fail("Not that.")), msg([text("Three.")])],
        [(PROMPT, b"go\r"), (b"* ", b"but slowly\r"), (b"> but slowly", later(b"\x1b")), (b"One.", later(b"turn\r")),
         (b"turn", b""), (b"* ", b"left\r"), (b"Two.", later(b"old\r")), (b"old", b""), (b"* ", b"/clear\r"), (b"/clear", b"new\r"), (b"Three.", b"/quit\r")],
        ui_env(), args=(), size=(50, 80), ctty=True)
    plain = last_states(out, (50, 80))
    check(len(reqs) == 6, "six requests, not %d:\n%s" % (len(reqs), plain))
    sent = [r[1]["messages"][-1]["content"] for r in reqs]
    check([[b["text"] for b in c] for c in sent] == [["go"], ["go", STOPPED, "but slowly"], ["turn"], ["turn\nleft"],
                                                    ["old"], ["new"]], "sent: %r" % sent)
    check("> go\n\n[interrupted]\n\n> but slowly\n\nOne." in plain, "layout:\n" + plain)


@test
def pty_stopped_message_stays_once():
    """With the note that the user stopped there, and what comes next after
    it: the output of a "!" line sent meanwhile, or another message."""
    slow = [msg([text("Never seen.")]), msg([text("Never seen.")])]
    for m in slow:
        m["delay"] = 20
    esc = [esc_after(m) for m in slow]
    out, reqs = run_pty_keys(
        [slow[0], msg([text("One.")]), slow[1], msg([text("Two.")])],
        [(PROMPT, b"delete it\r"), (b"* ", b"!echo mine\r"), (b"echo mine", esc[0]), (b"One.", later(b"again\r")),
         (b"again", b""), (b"* ", b"!\r"), (b"!", esc[1]), (b"Type a command", later(b"a new topic\r")), (b"Two.", b"/quit\r")],
        ui_env(), args=(), size=(50, 80), ctty=True)
    plain = last_states(out, (50, 80))
    check(len(reqs) == 4, "four requests, not %d:\n%s" % (len(reqs), plain))
    sent = [r[1]["messages"] for r in reqs]
    first = [b["text"] for b in sent[1][0]["content"]]
    check(len(sent[1]) == 1 and first[:2] == ["delete it", STOPPED] and "$ echo mine\nmine\n" in first[2], "with the output: %r" % first)
    check([b["text"] for b in sent[3][-1]["content"]] == ["again", STOPPED, "a new topic"], "later: %r" % sent[3][-1])


@test
def pty_cut_reply_notes_stay():
    """The notes about a cut-off reply are above the prompt, not in its place."""
    cut = tool("bash", {"command": "true"})
    keys = [(PROMPT, b"go\r"), (b"response cut off:", b"/quit\r")]
    out, reqs = run_pty_keys([msg([text("Short."), cut], "max_tokens"), msg([text("A long reply")], "max_tokens")], keys,
                             ui_env(), args=(), size=(40, 100), ctty=True)
    plain = last_states(out, (40, 100))
    check(re.search(r"Short\.\n\n\[response cut off at max_tokens; asking[^\]]*\]\n\nA long reply\n\n"
                    r"\[response cut off: max_tokens \(\d+\) reached;[^\]]*\]\n\n> /quit", plain), "both notes:\n" + plain)


@test
def pty_command_that_asks_waits_for_a_pause():
    """/effort sent during a turn: its list does not open in the middle of a word."""
    slow = msg([text("Done.")])
    slow["delay"] = 0.6

    def word(p, master):
        for c in b"after all":
            os.write(master, bytes(bytearray([c])))
            time.sleep(0.12)

    out, reqs = run_pty_keys([slow, msg([text("Next.")])],
                             [(PROMPT, b"go\r"), (b"* ", b"/effort\r"), (b"/effort", word), (b"Enter keeps", b"2\r"),
                              (b"Effort:", later(b"\r")), (b"Next.", b"/quit\r")],
                             ui_env(), args=(), size=(50, 80), ctty=True)
    plain = last_states(out, (50, 80))
    check(re.search(r"\(Enter keeps \w+\): 2\n", plain) and len(reqs) == 2, "only the answer in it:\n" + plain)
    check(reqs[1][1]["messages"][-1]["content"][0]["text"] == "after all", "the text stays: %r" % reqs[1][1]["messages"][-1])


@test
def pty_plain_paste_while_busy_is_not_sent():
    """A terminal without bracketed paste, and CodeOSX was held up: what comes
    faster than anyone types is a paste, so its line breaks do not send.
    (Long enough for that also when a slow computer holds it up for seconds.)"""
    lines = ["line %d%s" % (n, " and more" * 7) for n in range(3)]

    def paste(p, master):
        os.kill(p.pid, signal.SIGSTOP)
        time.sleep(0.3)
        os.write(master, "\r".join(lines).encode())
        os.kill(p.pid, signal.SIGCONT)

    slow = msg([tool("bash", {"command": "sleep 2"})], "tool_use")
    out, reqs = run_pty_keys([slow, msg([text("Done.")]), msg([text("Got it.")])],
                             [(PROMPT, b"go\r"), (b"* ", later(b"")), (b"* ", paste), (b"Done.", later(b"\r")), (b"Got it.", b"/quit\r")],
                             ui_env(), args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check(len(reqs) == 3 and reqs[2][1]["messages"][-1]["content"][0]["text"] == "\n".join(lines),
          "one text, sent by Enter:\n" + plain)


@test
def pty_draft_in_a_very_narrow_window():
    """Eight columns: rows no wider than the window, or each output leaves a copy."""
    def step(n):
        return msg([text("Step %d" % n), tool("bash", {"command": "sleep 0.2"}, "t%d" % n)], "tool_use")
    out, reqs = run_pty_keys([step(n) for n in range(5)] + [msg([text("End.")])],
                             [(PROMPT, b"go\r"), (b"Step", b"word another"), (b"End.", later(b"\x15/quit\r"))],
                             ui_env(), args=(), size=(24, 8), ctty=True)
    plain = last_states(out, (24, 8))
    check("word" not in plain and "Step 4" in plain and len(reqs) == 6, "no copies:\n" + plain)


@test
def pty_esc_before_a_question_stops_it():
    """While the question waits for a pause in the typing."""
    ask = tool("ask", {"questions": [{"question": "Which?", "header": "Pick", "options": [{"label": "A"}, {"label": "B"}]}]})
    first = msg([text("Let me ask."), ask], "tool_use")
    first["delay"] = 0.5

    def stop(p, master):
        os.write(master, b"a")
        time.sleep(0.5)
        os.write(master, b"\x1b")

    keys = [(PROMPT, b"go\r"), (b"* ", b"h"), (b"Let me ask.", stop),
            (b"interrupted", later(b"\x15next\r")), (b"Fine.", b"/quit\r")]
    out, reqs = run_pty_keys([first, msg([text("Fine.")])], keys, ui_env(),
                             args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check("Which?" not in plain and len(reqs) == 2, "no question:\n" + plain)
    sent = reqs[1][1]["messages"][-1]["content"]
    check(sent[0]["content"] == NOT_RUN and [b["text"] for b in sent[1:]] == [STOPPED, "next"], "told: %r" % sent)


@test
def pty_esc_at_a_question():
    """It stops the turn, like anywhere else; a cursor key does not."""
    ask = tool("ask", {"questions": [{"question": "Which?", "header": "Pick", "options": [{"label": "A"}, {"label": "B"}]}]})
    last = tool("write", {"filePath": "no", "content": "x"}, "t2")
    choose = u"\u203a ".encode("utf-8")
    keys = [(PROMPT, b"go\r"), (choose, later(b"\x1b[A")), (choose, later(b"2\r")), (b"Again.", b"more\r"),
            (choose, later(b"1\x1b")), (b"interrupted", b"next\r"), (b"Fine.", b"/quit\r")]
    out, reqs = run_pty_keys([msg([ask], "tool_use"), msg([text("Again.")]), msg([ask, last], "tool_use"), msg([text("Fine.")])],
                             keys, ui_env(), args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check(len(reqs) == 4 and "-> B" in reqs[1][1]["messages"][-1]["content"][0]["content"], "answered:\n" + plain)
    sent = reqs[3][1]["messages"][-1]["content"]
    check([b.get("content", b.get("text")) for b in sent] == [CANCELED, NOT_RUN, STOPPED, "next"], "told: %r\n%s" % (sent, plain))


@test
def pty_ctrl_c_while_the_model_works_ends_codeosx():
    """With the command it was running, or the user's own; the terminal is as before."""
    d = job_dir()
    script = msg([tool("bash", {"command": "echo $$ > %s/a; echo up; sleep 60" % d})], "tool_use")
    for name, typed in (("a", b"go\r"), ("b", b"!echo $$ > %s/b; echo up; sleep 60\r" % d.encode())):
        t0 = time.time()
        out, reqs = run_pty_keys([script], [(PROMPT, typed), (b"* ", once(os.path.join(d, name), b"\x03"))], ui_env(), args=(), size=(40, 80), ctty=True)
        plain = last_states(out, (40, 80))
        check(time.time() - t0 < 30 and "sleep 60  interrupted" in plain and not plain.rstrip().endswith(">"), "ended:\n" + plain)
        check(out.rfind("\x1b[?2004l") > out.rfind("\x1b[?2004h"), "paste mode is off")
    check(all_gone([int(open(d + "/" + n).read()) for n in "ab"]), "no command left")
    # Without the prompt at the bottom Esc is not seen: there it stops the turn
    out, reqs = run_pty_keys([script, msg([text("Fine.")])],
                             [(PROMPT, b"go\r"), (b"request: ", later(b"\x03", 1)), (b"[interrupted]", b"next\r"), (b"Fine.", b"/quit\r")],
                             ui_env(), args=("--debug",), size=(40, 80), ctty=True)
    check(len(reqs) == 2, "--debug:\n" + last_states(out, (40, 80)))
    shutil.rmtree(d, ignore_errors=True)


@test
def pty_after_esc_a_job_wakes_nobody():
    """Everything waits for the user then: the end of a job is shown, and told
    with the next message (a "/" command is none). After that one it wakes the
    model again."""
    d = job_dir()
    go = lambda p, master: (time.sleep(0.4), open(d + "/go", "w").close())
    slow = msg([text("Never seen.")])
    slow["delay"] = 1.5
    out, reqs = run_pty_keys(
        [msg([job(". %s/w; exit 4" % d)], "tool_use"), slow, msg([job("sleep 3; exit 5")], "tool_use"), msg([text("Both.")]), msg([text("Woken.")])],
        [(PROMPT, b"go\r"), (b"background job", later(b"\x1b")), (b"interrupted", later(b"/nope\r")), (b"Unknown command", go), (b"exit code 4", later(b"next\r", 1.5)),
         (b"Woken.", b"/quit\r")], ui_env(), args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check(len(reqs) == 5, "five requests, not %d:\n%s" % (len(reqs), plain))
    sent = [b["text"] for b in reqs[2][1]["messages"][-1]["content"][1:]]
    check(sent[0] == STOPPED and "exit code 4" in sent[1] and sent[1].endswith("\n\nnext"), "told: %r" % sent)
    shutil.rmtree(d, ignore_errors=True)


@test
def pty_after_esc_a_failed_turn_takes_nothing_away():
    """Only its own message is forgotten: what was there after Esc is there again."""
    keys = [(PROMPT, b"go\r"), (b"| up", later(b"\x1b", 0.3)), (b"interrupted", b"next\r"), (b"No.", b"last\r"), (b"Fine.", b"/quit\r")]
    out, reqs = run_pty_keys([msg([text("I run it."), tool("bash", {"command": "echo up; sleep 9"})], "tool_use"), fail("No."), msg([text("Fine.")])],
                             [keys[0], (b"I run it.", later(b"\x1b", 1))] + keys[2:], ui_env(), args=(), size=(40, 80), ctty=True)
    check(len(reqs) == 3, "three requests, not %d:\n%s" % (len(reqs), last_states(out, (40, 80))))
    two, three = [r[1]["messages"] for r in reqs[1:]]
    check([b.get("content", b.get("text")) for b in two[-1]["content"]] == ["up\n" + CANCELED, STOPPED, "next"], "told: %r" % two[-1])
    check(two[:-1] == three[:-1] and two[-1]["content"][:-1] == three[-1]["content"][:-1]
          and three[-1]["content"][-1] == text("last"), "then: %r" % three)


def upgrade(tar=None, status=200, cut=0, wrong="", cc="cc", locked=False, by_name=False):
    """Run `codeosx --upgrade` on a copy of the program, against a server that
    has the source `tar` (default: a small one, whose Makefile writes a script).
    Returns the run, the copy's path, whether it is unchanged, and the requests."""
    import http.server
    d = tempfile.mkdtemp(prefix="codeosx-up-")
    top = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    src = os.path.join(d, "codeosx-main")
    os.makedirs(os.path.join(src, "scripts"))
    for f in ("install.sh", "upgrade.sh"):
        shutil.copy(os.path.join(top, "scripts", f), os.path.join(src, "scripts"))
    with open(os.path.join(src, "Makefile"), "w") as f:
        f.write("all:\n\tmkdir -p build\n\tprintf '#!/bin/sh\\necho codeosx 9.9\\n' > build/codeosx\n"
                "\tchmod 755 build/codeosx\n\t%s\n" % (wrong or "true"))
    subprocess.check_call(["tar", "czf", "s.tgz", "codeosx-main"], cwd=d)
    with open(os.path.join(d, "s.tgz"), "rb") as f:
        data = f.read()
    seen = []

    class Source(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self):
            seen.append((self.path, dict(self.headers)))
            self.send_response(status)
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for i in range(0, len(data) - cut, 100):
                part = data[i:i + 100]
                self.wfile.write(b"%x\r\n" % len(part) + part + b"\r\n")
            if not cut:
                self.wfile.write(b"0\r\n\r\n")
            self.close_connection = True

        def log_message(self, *args):
            pass

    server = http.server.HTTPServer(("127.0.0.1", 0), Source)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    bindir, tmp, fake = (os.path.join(d, n) for n in ("a bin", "t m p", "fake"))
    for n in (bindir, tmp, fake):
        os.mkdir(n)
    prog = os.path.join(bindir, "codeosx")
    shutil.copy(BINARY, prog)
    with open(os.path.join(fake, "sudo"), "w") as f:      # what root could do
        f.write("#!/bin/sh\nchmod 755 '%s'\nexec \"$@\"\n" % bindir)
    os.chmod(os.path.join(fake, "sudo"), 0o755)
    if locked:
        os.chmod(bindir, 0o555)
    env = dict(os.environ, HOME=d, TMPDIR=tmp, CC=cc, CODEOSX_USE_HTTPS="0",
               CODEOSX_API_HOST="127.0.0.1", CODEOSX_API_PORT=str(server.server_address[1]),
               ANTHROPIC_API_KEY="sk-test-0123456789",
               PATH=":".join([fake] + ([bindir] if by_name else []) + [os.environ["PATH"]]))
    p = subprocess.run(["codeosx" if by_name else "./codeosx", "--upgrade"], cwd=d if by_name else bindir,
                       executable=prog, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=60)
    server.shutdown()
    p.out, p.err = p.stdout.decode("utf-8", "replace"), ""
    with open(prog, "rb") as f, open(BINARY, "rb") as g:
        same = f.read() == g.read()
    check(os.listdir(tmp) == [] and os.listdir(bindir) == ["codeosx"], "nothing left behind", p)
    check(all("api" not in k.lower() and "sk-test" not in v for _, h in seen for k, v in h.items()),
          "the key is not sent to GitHub: %r" % seen)
    now = subprocess.run([prog, "-v"], stdout=subprocess.PIPE).stdout.decode()
    check(same or now == "codeosx 9.9\n", "the new program runs: %r" % now, p)
    shutil.rmtree(d)
    return p, same, seen


@test
def upgrade_replaces_the_program():
    for how in ({}, {"by_name": True}, {"locked": True}):
        p, same, seen = upgrade(**how)
        check(p.returncode == 0 and not same and "This is now codeosx 9.9." in p.out, "%r" % how, p)
        check([r[0] for r in seen] == ["/ClayGendron/codeosx/tar.gz/refs/heads/main"], "%r" % seen)
        check(("sudo may ask" in p.out) == bool(how.get("locked") and os.getuid()), "%r" % how, p)


@test
def upgrade_that_fails_leaves_the_program():
    for how, said, asked in (({"status": 404}, "GitHub answered with status 404", 1),
                             ({"cut": 200}, "Error: ", 1),
                             ({"wrong": "echo oh dear; false"}, "oh dear", 1),
                             ({"cc": "no-such-cc"}, "Not installed, or not working: cc", 0)):
        p, same, seen = upgrade(**how)
        check(p.returncode == 1 and same and said in p.out and len(seen) == asked, "%r" % how, p)


@test
def make_install_puts_the_program_in_place():
    top = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    d = tempfile.mkdtemp(prefix="codeosx-in-")
    dest = os.path.join(d, "a b", "bin", "codeosx")
    for _ in range(2):          # (the second time over the first)
        out = subprocess.check_output(["sh", os.path.join(top, "scripts", "install.sh"), BINARY, dest])
        check(out.decode() == "Installed %s\n" % dest and os.listdir(os.path.dirname(dest)) == ["codeosx"], repr(out))
        check(subprocess.check_output([dest, "-v"]).startswith(b"codeosx "), "it runs")
    plan = subprocess.check_output(["make", "-n", "-o", "build/codeosx", "install", "PREFIX=/x y"], cwd=top).decode()
    check('scripts/install.sh build/codeosx "/x y/bin/codeosx"' in plan, plan)
    if os.getuid():
        os.chmod(os.path.dirname(dest), 0o555)
        p = subprocess.run(["sh", os.path.join(top, "scripts", "install.sh"), BINARY, dest], stderr=subprocess.PIPE)
        os.chmod(os.path.dirname(dest), 0o755)
        check(p.returncode == 1 and b"sudo make install" in p.stderr, repr(p.stderr))
    shutil.rmtree(d)


@test
def pty_paste_and_keys_that_come_in_parts():
    """Slowly, or with a signal in the middle: a paste stays one text that is not
    sent, a cursor key stays a key, and a character whole."""
    def parts(*seq):
        def go(p, master):
            for b in seq:
                if isinstance(b, bytes):
                    os.write(master, b)
                else:
                    b(p, master)
                time.sleep(0.005)       # (Esc and what follows it: 50 ms in all)
        return go
    slow = msg([tool("bash", {"command": "sleep 3"})], "tool_use")
    wide, narrow = pty_resize(24, 70), pty_resize(24, 60)
    out, reqs = run_pty_keys(
        [slow, msg([text("Done.")]), msg([text("Got it.")])],
        [(PROMPT, b"go\r"),
         (b"* ", parts(b"\x1b[200~one\rtwo\r\n", lambda p, m: time.sleep(1.2), narrow, b"thr", wide, b"ee\n\x1b[2", narrow,
                      lambda p, m: time.sleep(0.15), b"01~", b"xy\x1b", wide, b"[D", b"\xc3", narrow,
                      lambda p, m: time.sleep(0.15), b"\xa9")),
         (b"Done.", later(b"\r")), (b"Got it.", b"/quit\r")],
        ui_env(LC_ALL="en_US.UTF-8"), args=(), size=(24, 60), ctty=True)
    plain = last_states(out, (24, 60))
    check(len(reqs) == 3 and [b["type"] for b in reqs[1][1]["messages"][-1]["content"]] == ["tool_result"],
          "nothing sent by itself:\n" + plain)
    check(reqs[2][1]["messages"][-1]["content"][0]["text"] == u"one\ntwo\nthree\nx\u00e9y",
          "whole: %r" % reqs[2][1]["messages"][-1])


@test
def pty_sent_message_is_shown_in_a_small_window():
    keys = [(PROMPT, b"go\r"), (b"* ", b"hello\r"), (b"Done.", b"/quit\r")]
    out, reqs = run_pty_keys([msg([tool("bash", {"command": "sleep 0.7"})], "tool_use"), msg([text("Done.")])], keys,
                             ui_env(), args=(), size=(6, 40), ctty=True)
    steps = drawn(out, "Bash", (6, 40))
    check(re.search(r"\n\n\* [^\n]*\n\n> hello\n> $", steps[-1]), "above the prompt:\n" + steps[-1])


@test
def pty_answers_are_typed_like_messages():
    """Cursor and erase keys work on the whole answer; a paste loses only its
    escape sequences, and its lines stay together."""
    ask = tool("ask", {"questions": [{"question": "Which?", "header": "Pick", "options": [{"label": "A"}, {"label": "B"}]}]})
    for typed, want in ((b"wrong words\x1b[D\x15\x0bright\r", "right"),
                        (b"helo\x1b[Dl\r", "hello"),
                        (b"\x1b[200~\x1b[31mred text\x1b[0m\r!two\x1b[201~\r", "red text\n!two"),
                        (b"!x\x1b[A\x1b[B\x0c\n", "!x")):
        keys = [(PROMPT, b"go\r"), (b"Choose", later(b"1\x1b[D\x7f\x05\x7f3\r")),
                (b"Your answer", later(typed)), (b"Fine.", b"/quit\r")]
        out, reqs = run_pty_keys([msg([ask], "tool_use"), msg([text("Fine.")])], keys, ui_env(), args=(), size=(40, 80), ctty=True)
        got = reqs[1][1]["messages"][-1]["content"][0]["content"]
        check(got.endswith("-> " + want + "\n"), "%r became %r\n%s" % (typed, got, last_states(out, (40, 80))))
        check("^[" not in out, "no keys in the text:\n" + last_states(out, (40, 80)))


@test
def pty_killed_at_a_question_the_terminal_is_as_before():
    import pty
    import termios
    ask = tool("ask", {"questions": [{"question": "Which?", "header": "Pick", "options": [{"label": "A"}, {"label": "B"}]}]})
    modes = []

    def kill(p, master):
        time.sleep(0.4)
        modes.append(termios.tcgetattr(master))
        os.kill(p.pid, signal.SIGTERM)
        for i in range(50):
            if p.poll() is not None:
                break
            time.sleep(0.1)
        modes.append(termios.tcgetattr(master))
    run_pty_keys([msg([ask], "tool_use")], [(PROMPT, b"go\r"), (b"Choose", kill)], ui_env(), args=(), size=(40, 80), ctty=True)
    fresh = pty.openpty()
    modes.append(termios.tcgetattr(fresh[0]))
    os.close(fresh[0])
    os.close(fresh[1])
    check(not modes[0][3] & termios.ICANON, "keys come one at a time at the question")
    for m in modes:
        m[3] &= ~getattr(termios, "PENDIN", 0x20000000)     # the kernel's own note, gone at the next read
    check(modes[1] == modes[2], "after: %r\nbefore: %r" % (modes[1], modes[2]))


@test
def pty_question_waits_for_the_end_of_a_paste():
    ask = tool("ask", {"questions": [{"question": "Which?", "header": "Pick", "options": [{"label": "A"}, {"label": "B"}]}]})
    first = msg([text("Let me ask."), ask], "tool_use")
    first["delay"] = 0.5
    out, reqs = run_pty_keys(
        [first, msg([text("Fine.")]), msg([text("Good.")])],
        [(PROMPT, b"go\r"), (b"* ", b"\x1b[200~1\r"), (b"Let me ask.", later(b"2\r3\x1b[201~", 1.6)),
         (b"Choose", later(b"2\r")), (b"Fine.", later(b"\r")), (b"Good.", b"/quit\r")],
        ui_env(), args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check(len(reqs) == 3 and "B" in reqs[1][1]["messages"][-1]["content"][0]["content"], "answered with 2:\n" + plain)
    check(reqs[2][1]["messages"][-1]["content"][0]["text"] == "1\n2\n3", "the paste: %r" % reqs[2][1]["messages"][-1])


@test
def pty_question_sets_the_typed_text_aside():
    """It comes when no key was typed for a second; the text is back after it."""
    ask = tool("ask", {"questions": [{"question": "Which?", "header": "Pick", "options": [{"label": "A"}, {"label": "B"}]}]})
    slow = msg([ask], "tool_use")
    slow["delay"] = 0.5
    end = msg([text("B it is.")])
    end["delay"] = 0.5
    when = []

    def answer(p, master):
        when.append(time.time())
        os.write(master, b"2\n")

    def typing(p, master):
        for c in b"later":
            time.sleep(0.2)
            os.write(master, bytes([c]))
        when.append(time.time())
    out, reqs = run_pty_keys([slow, end, msg([text("Later.")])], [(PROMPT, b"go\r"), (b"* ", typing), (b"Choose", answer), (b"> later", b"\r"),
                                           (b"Later.", b"/quit\r")], ui_env(), args=(), size=(40, 80), ctty=True)
    plain = last_states(out, (40, 80))
    check(when[1] - when[0] > 0.8, "not in the middle of a word: %.2f s" % (when[1] - when[0]))
    check(len(reqs) >= 2 and "B" in json.dumps(reqs[1][1]["messages"][-1]), "answered:\n" + plain)
    check(re.search(r"Choose [^\n]*2\n  \| B\n\nB it is\.\n\n> later\n\nLater\.\n", plain), "the text after it:\n" + plain)


@test
def pty_message_the_model_refuses_is_dropped():
    """Sent with tool results: they stay in the conversation, it does not."""
    keys = [(PROMPT, b"go\r"), (b"* ", b"bad\r"), (b"declined", b"good\r"), (b"Fine.", b"/quit\r")]
    out, reqs = run_pty_keys([msg([tool("bash", {"command": "sleep 1; echo hi"})], "tool_use"),
                              msg([], "refusal"), msg([text("Fine.")])], keys, ui_env(), args=(), size=(40, 80), ctty=True)
    check(len(reqs) == 3 and "bad" in json.dumps(reqs[1][1]["messages"][-1]), "sent:\n" + last_states(out))
    last = reqs[2][1]["messages"][-1]["content"]
    check([b["type"] for b in last] == ["tool_result", "text"] and last[1]["text"] == "good", "then gone: %r" % last)


@test
def pty_clear_pushes_screen_up_and_shows_banner():
    """/clear in a terminal: newlines push the screen into the scrollback,
    the cursor goes home, the banner is drawn again; nothing is erased."""
    keys = [(PROMPT, b"hello\r"), (b"first answer", b"/clear\r"),
            (b"Type /help for commands", b"/quit\r")]   # typed during the logo
    out, reqs = run_pty_keys([msg([text("first answer")])], keys,
                             {"TERM": "xterm", "NO_COLOR": "1",
                              "LC_ALL": "en_US.UTF-8"}, args=())
    check(len(reqs) == 1, "one request:\n" + out)
    after = out[out.rfind("/clear"):]
    check("Type /help for commands" in after and "\x1b[H" in after,
          "banner again at the top:\n" + repr(after))
    check("\n" * 20 in after.replace("\r", ""), "screen pushed up:\n" + repr(after))
    check("\x1b[2J" not in out and "\x1b[3J" not in out, "nothing erased")
    check("commands\r\n\r\nNew chat with opus. Type /model to change the model.\r\n\r\n" in after,
          "a line below the banner says so:\n" + repr(after))
    check("first answer\r\n\r\n/clear" not in out, "typed-ahead keys not echoed")


PROMPT = b"\x1b[?25h"     # the input drawn (the cursor shown again)

# A UTF-8 locale that exists there: else bash prints a warning into the output.
UTF8 = "en_US.UTF-8" if sys.platform == "darwin" else "C.UTF-8"
UI_ENV = {"TERM": "xterm", "NO_COLOR": "1", "LC_ALL": UTF8, "LINES": None,
          "COLUMNS": None, "TERM_PROGRAM": None, "TERM_PROGRAM_VERSION": None}


def ui_env(**extra):
    e = dict(UI_ENV)
    e.update(extra)
    return e


@test
def pty_clear_leaves_one_blank_line_in_the_scrollback():
    """/clear and Ctrl-L: the blank line above goes into the scrollback (so
    exactly one blank line separates the old output from the cleared
    screen), the banner is drawn at the top, and Ctrl-L keeps the draft."""
    keys = [(PROMPT, b"hello\r"), (b"first answer", b"/clear\r"),
            (b"Type /help for commands", b"draft"), (b"draft", b"\x0c"),
            (b"Type /help for commands", b"\x15/quit\r")]
    out, reqs = run_pty_keys([msg([text("first answer")])], keys, ui_env(), args=(),
                             size=(24, 80), settle=True)
    flat = out.replace("\r", "").replace("\x1b[?2004h", "").replace("\x1b[?2004l", "")
    clear = flat[flat.rfind("> /clear"):]
    # "> /clear" where it was typed and its newline, then 24 newlines: the
    # blank line below it and the 23 that leave the row after it at the top
    check(clear.startswith("> /clear\x1b[K" + "\n" * 25 + "\x1b[H   ___"),
          "/clear pushes its blank line up too:\n" + repr(clear[:120]))
    ctrl_l = flat[flat.find("draft"):]
    # the draft's row cleared (it is below the blank line), 23 newlines: that
    # row tops the screen, the blank line last in the scrollback
    check(re.search(r"\x1b\[7C\x1b\[\?25h\x1b\[K\n{23}\x1b\[H   ___", ctrl_l) is not None,
          "Ctrl-L pushes the screen up:\n" + repr(ctrl_l[:200]))
    after = flat[flat.rfind("\x1b[H"):]
    check("Type /help for commands\n\n\x1b[?25l> draft" in after,
          "Ctrl-L: banner, a blank line, then the draft:\n" + repr(after[:600]))


@test
def pty_resize_never_moves_above_the_input():
    """Narrower: on a terminal not known to re-wrap old lines, the input
    goes back up only as far as it was drawn (re-wrapped rows are not
    counted, or the output above it would be erased). Terminal.app 10.9+
    re-wraps: a 72-column row is two lines at 50 columns."""
    for env, up in ((ui_env(), ""),
                    (ui_env(TERM_PROGRAM="Apple_Terminal", TERM_PROGRAM_VERSION="470"),
                     "\x1b[1A")):
        keys = [(PROMPT, b"x" * 70), (b"x" * 70, pty_resize(24, 50)),
                (PROMPT, b"\x15/quit\r")]
        out, reqs = run_pty_keys([], keys, env, args=(), size=(24, 80), settle=True)
        redraw = out[out.find("x" * 70) + 70:]
        redraw = redraw[redraw.find("\x1b[?25l"):]
        check(redraw.startswith("\x1b[?25l\r%s\x1b[J> " % up),
              "%s: back up %r:\n%r" % (env.get("TERM_PROGRAM"), up, redraw[:60]))


@test
def pty_resize_during_a_turn_never_moves_above_the_block():
    """The same for the spinner, the messages sent and the prompt: where old
    lines are re-wrapped, a 57-column row takes two lines at 40 columns."""
    resize = pty_resize(24, 40)

    def quiet(p, master):           # (not while the reply comes in)
        time.sleep(0.4)
        resize(p, master)
    for env, up in ((ui_env(), 4), (ui_env(TERM_PROGRAM="Apple_Terminal", TERM_PROGRAM_VERSION="470"), 5)):
        long = "a message " + "y" * 45
        keys = [(PROMPT, b"go\r"), (b"* ", long.encode() + b"\r"), (b"yyy", b"half"), (b"half", b""), (b"* ", quiet),
                (b"Fine.", later(b"\x15/quit\r"))]
        slow = msg([tool("bash", {"command": "echo hi; sleep 1.2"})], "tool_use")
        out, reqs = run_pty_keys([slow, msg([text("Fine.")])], keys, env, args=(), size=(24, 80), ctty=True)
        # (the block has a blank line of its own, or the output above it has made one)
        ups = [int(n) for n in re.findall(r"\r\x1b\[(\d)A\x1b\[J", out)]
        check(ups and ups[0] in (up, up - 1), "%s: back up %r, not %d:\n%r" % (env.get("TERM_PROGRAM"), ups, up, out[-900:]))
        check(len(reqs) == 2, "sent")


@test
def pty_edit_rewrites_the_row_in_place():
    """Each key rewrites the input's rows in place, from its first row
    down; nothing above it is touched and nothing ever erases below
    (ESC[J): Terminal.app before OS X 10.9 often did not show the line
    written right after it. Enter turns the message grey where it was
    typed and goes to the next line (a one-row message: no cursor up)."""
    keys = [(PROMPT, b"x"), (b"x", b"\x7f"), (PROMPT, b"abc"), (b"c", b"\x7f"),
            (PROMPT, b"\x0a"), (PROMPT, b"\x7f"), (PROMPT, b"\x15/quit\r")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(24, 80), settle=True)
    bs = out[out.find("abc"):]
    bs = bs[bs.find("\x1b[?25l"):]
    bs = bs[:bs.find("\x1b[?25h")]
    check(bs == "\x1b[?25l\r> ab\x1b[K\r\x1b[4C", "backspace: the row in place:\n" + repr(bs))
    nl = out[out.find("> ab\x1b[K\r\x1b[4C") + 12:]
    nl = nl[nl.find("\x1b[?25l"):]
    nl = nl[:nl.find("\x1b[?25h")]
    check(nl == "\x1b[?25l\r> ab\x1b[K\r\n  \x1b[K\r\x1b[2C",
          "a new row drawn below the first:\n" + repr(nl))
    join = out[out.find("  \x1b[K\r\x1b[2C") + 12:]
    join = join[join.find("\x1b[?25l"):]
    join = join[:join.find("\x1b[?25h")]
    check(join == "\x1b[?25l\r\x1b[1A> ab\x1b[K\r\n\x1b[K\x1b[1A\r\x1b[4C",
          "one row again: up to the first, the second cleared:\n" + repr(join))
    check("\x1b[J" not in out, "nothing erases below:\n" + repr(out[-400:]))
    check("\x1b[?25h\r> /quit\x1b[K\r\n" in out,
          "Enter: the message where it was typed, then the next line:\n" + repr(out[-200:]))


def last_states(out, size=None, grey=False):
    """What a terminal shows after this output, scrollback included, without
    colours. size: (rows, cols), else as wide as needed. The cursor cannot
    go above the screen, and a character past the last column starts a row.
    grey: rows printed dim get a "~" in front."""
    rows, cols = size or (10 ** 6, 10 ** 6)
    lines = [[]]
    top = y = x = 0
    dim = False
    for esc, seq, ch in re.findall("(\x1b\\[([0-9;?]*[A-Za-z]))|((?s:.))", out):
        if esc:
            n = int(seq[:-1]) if seq[:-1].isdigit() else 0
            if seq[-1] == "A":
                y = max(top, y - max(n, 1))
            elif seq[-1] == "B":
                y = min(len(lines) - 1, y + max(n, 1))
            elif seq[-1] == "C":
                x = min(cols - 1, x + max(n, 1))
            elif seq == "H":
                y, x = max(top, len(lines) - (24 if size is None else rows)), 0
            elif seq in ("K", "J"):
                lines[y] = lines[y][:x]
                if seq == "J":
                    del lines[y + 1:]
            elif seq[-1] == "m":
                dim = n == 2
        elif ch == "\r":
            x = 0
        elif ch == "\n":
            y += 1
            if y == len(lines):
                lines.append([])
                top = max(top, len(lines) - rows)
        elif ch >= " ":
            w = 2 if unicodedata.east_asian_width(ch) in "WF" else 1
            if x + w > cols:
                y, x = y + 1, 0
                if y == len(lines):
                    lines.append([])
                    top = max(top, len(lines) - rows)
            line = lines[y]
            line.extend([" "] * (x + w - len(line)))
            line[x:x + w] = [("~" if grey and dim and x == 0 else "") + ch] + [""] * (w - 1)
            x += w
    return "\n".join("".join(l) for l in lines)


def later(keys, wait=0.4):
    """For run_pty_keys: these keys a moment after the marker."""
    def go(p, master):
        time.sleep(wait)
        os.write(master, keys)
    return go


def once(path, keys):
    """For run_pty_keys: these keys a moment after a command has written this file."""
    def go(p, master):
        end = time.time() + 20
        while time.time() < end and not (os.path.exists(path) and os.path.getsize(path)):
            time.sleep(0.05)
        time.sleep(0.4)
        os.write(master, keys)
    return go


def esc_after(step):
    """For run_pty_keys: Esc, once the mock has the request it answers with step."""
    step["came"] = []

    def go(p, master):
        for i in range(100):
            if step["came"]:
                break
            time.sleep(0.1)
        check(step["came"], "the request never came: the turn stopped by itself")
        time.sleep(0.2)
        os.write(master, b"\x1b")
    return go


def drawn(out, until, size, grey=False):
    """What was on the screen each time the prompt had been drawn, empty, during
    a turn, up to the text until."""
    return [last_states(out[:m.end()], size, grey) for m in re.finditer(r"\r\x1b\[2C(?!\x1b\[\?25h)", out[:out.find(until)])]


def shown_calls(calls, keys=((b"All done.", b"/quit\r"),), size=(60, 100), then=()):
    """The tool calls (name, input) made one after the other in a chat, as
    the terminal shows them: colours removed, a line redrawn in place as its
    last state. keys: typed after the reply, "All done.", to the end; then:
    the replies to them."""
    script = [msg([tool(n, i, "toolu_%d" % k)], "tool_use") for k, (n, i) in enumerate(calls)]
    script += [msg([text(t)]) for t in ("All done.",) + tuple(then)]
    out, reqs = run_pty_keys(script, [(PROMPT, b"go\r")] + list(keys), ui_env(), args=(), size=size, settle=True)
    return last_states(out)


def seq_rows(a, b):
    return "".join("  | %d\n" % i for i in range(a, b + 1))


@test
def pty_edit_shows_a_line_by_line_diff():
    """Only the lines that changed are - and +, also when unchanged ones are
    between them, with three lines of context; an overwritten file is shown
    as a diff too, with a lone … for the lines left out between changes."""
    old = "".join("line %d\n" % i for i in range(1, 31))
    new = old.replace("line 5\n", "line five\n").replace("line 25\n", "line 25\nmore\n")
    out = shown_calls([
        ("write", {"filePath": "a.txt", "content": old}),
        ("edit", {"filePath": "a.txt", "oldString": "line 10\nline 11\nline 12\n",
                       "newString": "line ten\nline 11\nline twelve\n"}),
        ("write", {"filePath": "a.txt", "content": new}),
        ("write", {"filePath": "a.txt", "content": new}),
        ("edit", {"filePath": "a.txt", "oldString": "line 1", "newString": "row 1",
                       "replaceAll": True})])
    check("\u2022 Write a.txt  created, 30 lines\n  |  1 line 1\n" in out
          and "  | 30 line 30\n\n" in out, "a new file, whole:\n" + out)
    check("""\u2022 Edit a.txt  +2 -2
  |  7   line 7
  |  8   line 8
  |  9   line 9
  | 10 - line 10
  | 10 + line ten
  | 11   line 11
  | 12 - line 12
  | 12 + line twelve
  | 13   line 13
  | 14   line 14
  | 15   line 15

""" in out, "line 11 did not change:\n" + out)
    check("""\u2022 Write a.txt  overwrote, 31 lines, +4 -3
  |  2   line 2
  |  3   line 3
  |  4   line 4
  |  5 - line 5
  |  5 + line five
  |  6   line 6
  |  7   line 7
  |  8   line 8
  |  9   line 9
  | 10 - line ten
  | 10 + line 10
  | 11   line 11
  | 12 - line twelve
  | 12 + line 12
  | 13   line 13
  | 14   line 14
  | 15   line 15
  | \u2026
  | 23   line 23
  | 24   line 24
  | 25   line 25
  | 26 + more
  | 27   line 26
  | 28   line 27
  | 29   line 28

""" in out, "an overwrite is a diff:\n" + out)
    check("\u2022 Write a.txt  overwrote, 31 lines\n\n" in out, "nothing changed:\n" + out)
    check("\u2022 Edit a.txt  +11 -11 in 11 places\n" in out, "replaceAll:\n" + out)


@test
def pty_long_blocks_are_cut_in_the_middle():
    """How much is shown: a command 20 lines, or its first 5 and last 15; a
    failure or the user's own !COMMAND 50 (10 and 40); a diff 60 (40 and
    20); a new file its first 40. One line over is shown, not counted."""
    many = "".join("a%d\n" % i for i in range(1, 101))
    out = shown_calls([
        ("bash", {"command": "seq 1 21"}), ("bash", {"command": "seq 1 60"}),
        ("bash", {"command": "seq 1 80; exit 3"}),
        ("write", {"filePath": "b.txt", "content": many}),
        ("write", {"filePath": "b.txt", "content": many.replace("a", "b")})],
        [(b"All done.", b"!seq 1 52\r"), (b"Seen a.", b"!seq 1 51\r"), (b"Seen b.", b"/quit\r")],
        then=("Seen a.", "Seen b."))
    check("Bash seq 1 21\n" + seq_rows(1, 21) + "\n" in out, "21 lines, all:\n" + out)
    check("Bash seq 1 60\n" + seq_rows(1, 5) + "  | \u2026 +40 lines\n" + seq_rows(46, 60)
          + "\n" in out, "first 5, last 15:\n" + out)
    check("exit 3\n" + seq_rows(1, 10) + "  | \u2026 +30 lines\n" + seq_rows(41, 80)
          + "\n" in out, "a failure, first 10, last 40:\n" + out)
    check("Bash seq 1 52\n" + seq_rows(1, 10) + "  | \u2026 +2 lines\n" + seq_rows(13, 52)
          + "\n" in out, "!COMMAND, first 10, last 40:\n" + out)
    check("Bash seq 1 51\n" + seq_rows(1, 51) + "\n" in out, "!COMMAND, all 51:\n" + out)
    check("  | 40 a40\n  | \u2026 +60 lines\n\n" in out, "a new file's first 40:\n" + out)
    check("overwrote, 100 lines, +100 -100\n  |   1 - a1\n" in out
          and "  |  40 - a40\n  | \u2026 +140 lines\n  |  81 + b81\n" in out
          and "  | 100 + b100\n\n" in out, "a long diff, first 40, last 20:\n" + out)


@test
def pty_show_prints_the_last_call_whole():
    """/show: the last call again with nothing left out and no line cut (on
    the way there long lines use the window's whole width); /clear forgets it."""
    cmd = "seq 1 70; printf '%0118d\\n' 7; printf '%0300d\\n' 8"
    out = shown_calls([("read", {"filePath": "/etc/hosts"}), ("bash", {"command": cmd})],
                      [(b"All done.", b"/show\r"), (PROMPT, b"/clear\r"), (PROMPT, b"/show\r"),
                       (PROMPT, b"/quit\r")],
                      size=(60, 124))
    first, rest = out.split("All done.", 1)
    check("  | \u2026 +52 lines\n" in first, "cut at first:\n" + first)
    check("  | " + "0" * 117 + "7\n" in first, "122 columns fit in 124:\n" + first)
    check("  | " + "0" * 118 + "\u2026\n" in first, "300 do not:\n" + first)
    check("\u2022 Bash seq 1 70" in rest and seq_rows(1, 70) in rest
          and "  | " + "0" * 299 + "8\n" in rest.replace("0\n0", "00"), "whole:\n" + rest)
    check("No tool call to show yet." in rest.split("/clear", 1)[1], "forgotten:\n" + rest)


@test
def pty_tool_blocks_with_odd_text():
    """Escape codes other than ESC [ go whole, and rows with nothing else are
    not shown at the end; /show has every line of a long command; a new final
    newline is not a changed line; past 800 changes the diff is still a close one."""
    cmd = "printf 'a\\033(Bb\\n\\033[0m\\n\\033[1m\\033[0m\\n'\n: %s\n: end" % ("long " * 30)
    old = "".join("old %d\n%s" % (i, "same %d\n" % i if i % 9 == 0 else "") for i in range(900))
    out = shown_calls([("write", {"filePath": "f.txt", "content": "one\ntwo"}),
                       ("write", {"filePath": "f.txt", "content": "one\ntwo\n"}),
                       ("write", {"filePath": "g.txt", "content": old}),
                       ("write", {"filePath": "g.txt", "content": old.replace("old", "new")}),
                       ("bash", {"command": cmd})],
                      [(b"All done.", b"/show\r"), (PROMPT, b"/quit\r")])
    first, rest = out.split("All done.", 1)
    check("Write f.txt  overwrote, 2 lines, final newline only\n\n" in first, "newline:\n" + first)
    m = re.search(r"Write g.txt  overwrote, 1000 lines, \+(\d+) -(\d+)\n", first)
    check(m and m.group(1) == m.group(2) and 900 <= int(m.group(1)) <= 910, "counts:\n" + first)
    check("  | ab\n\n" in first, "one row of output:\n" + first)
    check("\n    : %s\n    : end\n  | ab\n" % ("long " * 30) in rest, "whole command:\n" + rest)


@test
def pty_c1_controls_never_reach_the_terminal():
    """U+009B is ESC [ in one character for some terminals: a reply or a
    question cannot use it, with colour or without."""
    c1 = "one\u009b2Jtwo \u0085 end caf\u00e9"
    ask = {"questions": [{"header": "H", "question": c1 + "?", "multiSelect": False, "options": [
        {"label": "Yes", "description": c1}, {"label": "No", "description": "n"}]}]}
    for env in (ui_env(), ui_env(NO_COLOR=None)):
        out, reqs = run_pty_keys([msg([text(c1), tool("ask", ask)], "tool_use"), msg([text("ok")])],
                                 [(b"Choose", b"1\r")], env)
        check(not re.search("[\u0080-\u009f]", out) and "2Jtwo" in out and "caf\u00e9?" in out,
              "dropped or shown as ?:\n" + repr(out))


@test
def pty_wide_table_wraps_inside_its_cells():
    """A table is never wider than prose (90 columns, or the terminal): its
    widest columns get narrower and their text wraps on words, bold and code
    carried over to the next line, a border below every row."""
    md = ("Intro.\n\n| Name | What it does |\n|---|---|\n"
          "| one | **%s** `code` |\n| two | short |\n| url | http://x.test/%s |\n"
          % ("wrap these words " * 9 + "end", "y" * 100))
    for cols in (120, 50, 24):
        out, reqs = run_pty_keys([msg([text(md)])], [], ui_env(NO_COLOR=None), size=(50, cols))
        rows = [l for l in out.replace("\r", "").split("\n") if re.search(r"  \S*[|+]", l)]
        plain = [re.sub(r"\x1b\[[0-9;]*m", "", l) for l in rows]
        check(max(len(l) for l in plain) == min(cols, 90), "%d columns:\n%s" % (cols, out))
        check(len(set(len(l) for l in plain)) == 1, "straight edges:\n" + "\n".join(plain))
        check(sum(l.startswith("  +--") for l in plain) == 5, "borders:\n" + "\n".join(plain))
        cell = " ".join(l.split("|")[2].strip() for l in plain if l.count("|") == 3)
        check(cell.startswith("What it does " + "wrap these words " * 9 + "end code short"),
              "every word, whole and in order:\n" + cell)
        check("http://x.test/" + "y" * 100 in cell.replace(" ", ""), "the URL, broken:\n" + cell)
        check(all("\x1b[1m" in l for l in rows if "these" in l), "bold carried:\n" + repr(rows))


@test
def pty_table_with_many_columns_becomes_blocks():
    """Too many columns to wrap without breaking short words: one block per
    row instead, a "header | cell" line for each column."""
    names = ["Column%02d" % i for i in range(12)]
    md = "Intro.\n\n| %s |\n|%s\n" % (" | ".join(names), "---|" * 12)
    md += "".join("| %s |\n" % " | ".join("r%dc%d" % (r, c) for c in range(12)) for r in (1, 2))
    out, reqs = run_pty_keys([msg([text(md)])], [], ui_env(NO_COLOR=None), size=(50, 80))
    plain = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", out).replace("\r", "")
    edge = "  +----------+-------+\n"
    rows = ["".join("  | %s | %-5s |\n" % (names[c], "r%dc%d" % (r, c)) for c in range(12))
            for r in (1, 2)]
    check(edge + rows[0] + edge + rows[1] + edge in plain, "a block per row:\n" + plain)


@test
def pty_table_in_parts_and_odd_cells():
    """The next part of a table over 100 rows has the header again; an escaped
    | is text, so are stars with spaces around and a row of single dashes;
    without a header, too many columns become one cell a line."""
    md = "Intro.\n\n| N | Sum |\n|---|---|\n| - | - |\n| a \\| b | 2 * 3 * 4 |\n"
    md += "".join("| r%d | x |\n" % i for i in range(110))
    md += "\nNext.\n\n" + ("|" + "wide|" * 20 + "\n") * 3
    out, reqs = run_pty_keys([msg([text(md)])], [], ui_env(NO_COLOR=None), size=(50, 80))
    plain = last_states(out)        # (not every frame of the spinner)
    check(len(re.findall(r"\n\n  \+-+\+-+\+\n  \| N +\| Sum +\|\n  \+-+\+-+\+\n", plain)) == 2,
          "the header above each part:\n" + plain)
    check(re.search(r"\| - +\| - +\|\n  \| a \| b +\| 2 \* 3 \* 4 +\|\n", plain), "cells:\n" + plain)
    check(re.findall(r"\| r(\d+) ", plain) == [str(i) for i in range(110)], "every row:\n" + plain)
    check(max(len(l) for l in plain.split("\n")) <= 80 and plain.count("| wide |") == 60,
          "20 columns fit:\n" + plain)


@test
def pty_table_printed_once_complete():
    """A table is printed when its last row is in (never redrawn in place),
    its columns as wide as their widest cell; the text after it follows."""
    md = ("Intro.\n\n| A | B |\n|---|---|\n| 1 | 2 |\n| a much wider cell | x |\n\n"
          "After the table.")
    step = msg([text(md)])
    step["sse"] = {"delta": 4, "delta_min": 4, "delay": 0.005}   # rows one by one, over SSE
    code, out, d, reqs = run_pty([step], env_extra={"NO_COLOR": None})
    shutil.rmtree(d, ignore_errors=True)
    check(re.search(r"\x1b\[[0-9]*A", out) is None and "\x1b[J" not in out,
          "append-only:\n" + repr(out))
    plain = re.sub(r"\x1b\[[0-9;]*m", "", out).replace("\r", "")
    check("  | A                 | B   |\n" in plain
          and "  | 1                 | 2   |\n" in plain
          and "  | a much wider cell | x   |\n" in plain
          and plain.count("  +-------------------+-----+\n") == 3,
          "widest cell sets the width:\n" + plain)
    check(plain.find("Intro.") < plain.find("| A") < plain.find("After the table."),
          "in order:\n" + plain)


@test
def model_and_effort_pickers_reject_bad_answers():
    r = Run([msg([text("x")])], prompt=None,
            stdin=b"/model\n99\n/model\n/effort\n/model 0\n/effort\n9\n/effort /model\n")
    check("There is no model 99. Type /model" in r.out
          and "There is no model 0. Type /model" in r.out, "numbers out of range", r)
    check(r.out.count("Not a model name") == 1, "a command is not a model name", r)
    check(r.out.count("Effort is one of") == 2, "effort: 9 and a command refused", r)
    check("Model     opus (claude-" in Run([msg([text("x")])], prompt=None,
                                    stdin=b"/model\n/effort\n/status\n").out,
          "the model is unchanged")
    r.cleanup()


@test
def pty_ctrl_c_then_enter_at_the_picker_leaves_one_blank_line():
    keys = [(PROMPT, b"/model\r"), (b"Enter keeps", b"\x03\r"), (PROMPT, b"/quit\r")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(40, 80), ctty=True)
    tail = out[out.find("Enter keeps"):].replace("\x1b[?2004h", "").replace("\x1b[?2004l", "")
    check("^C\r\n\r\n\x1b[?25l\r> " in tail, "one blank line, then \"> \":\n" + repr(tail[:120]))


@test
def pty_bang_first_is_the_shell_prompt():
    """A "!" typed first becomes the prompt ("! "): Backspace at the start
    makes it ">" again, "!" at the start brings it back, Enter runs the
    command, and Up recalls it with its "!" prompt."""
    keys = [(PROMPT, b"!"), (PROMPT, b"echo hi"), (PROMPT, b"\x01"), (PROMPT, b"\x7f"),
            (PROMPT, b"\x01!"), (PROMPT, b"\r"), (b"Seen.", b"\x10"),
            (PROMPT, b"\x15\x7f"), (PROMPT, b"/quit\r")]
    out, reqs = run_pty_keys([msg([text("Seen.")])], keys, ui_env(), args=(), size=(24, 80), settle=True)
    check(len(reqs) == 1, "sent when it had ended")
    steps = ["\r! \x1b[K", "\r! echo hi\x1b[K\r\x1b[9C", "\r! echo hi\x1b[K\r\x1b[2C",
             "\r> echo hi\x1b[K\r\x1b[2C", "\r! echo hi\x1b[K\r\x1b[2C",
             "\r! echo hi\x1b[K\r\n", "Bash echo hi", "| hi", "\r! echo hi\x1b[K\r\x1b[9C",
             "\r> \x1b[K", "\r> /quit\x1b[K\r\n"]
    at = 0
    for step in steps:
        i = out.find(step, at)
        check(i >= 0, "%r after %r:\n%r" % (step, out[at - 60:at], out[at:at + 300]))
        at = i + len(step)


@test
def pty_ctrl_c_after_typing_asks_again():
    """After the hint, keys typed (then cleared) make the next Ctrl-C show
    the hint again instead of exiting; Ctrl-C twice in a row exits."""
    keys = [(PROMPT, b"\x03"), (b"again", b"abc"), (PROMPT, b"\x03"), (PROMPT, b"\x03"),
            (b"again", b"\x03")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(24, 80), ctty=True,
                             settle=True)
    check(out.count("Press Ctrl-C again to exit") == 2, "the hint twice:\n" + repr(out[-300:]))


@test
def pty_spinner_stays_below_the_output():
    """All through a turn, a blank line below what is there, with the prompt
    below it; at the end the prompt alone, a blank line below the reply."""
    script = [msg([tool("bash", {"command": "echo hi; sleep 0.5"})], "tool_use"), msg([text("done")])]
    script[1]["delay"] = 0.5
    keys = [(PROMPT, b"go\r"), (b"done", b"/quit\r")]
    out, reqs = run_pty_keys(script, keys, ui_env(), args=(), size=(24, 80), settle=True)
    for until, above in (("Bash", "> go"), ("done", "  | hi")):
        steps = drawn(out, until, (24, 80))
        check(len(steps) > 4 and re.search(re.escape(above) + r"\n\n\* [A-Z][A-Za-z ]* [-|/\\]\n\n> $", steps[-1]),
              "while it waits:\n" + "\n---\n".join(steps[-2:]))
    check("  | hi\n\ndone\n\n> /quit" in last_states(out, (24, 80)), "at the end:\n" + last_states(out))


@test
def pty_bang_only_when_typed_first():
    """Deleting what is before a "!" does not make a shell command: the
    prompt stays ">" and Enter sends a message, also when it is recalled.
    Nor does a pasted "!" below a blank line, or Backspace after "!!"."""
    keys = [(PROMPT, b"a!touch ran"), (PROMPT, b"\x01\x04"), (PROMPT, b"\r"),
            (b"one", b"\x10"), (PROMPT, b"\r"),
            (b"two", b"\x1b[200~\n!touch ran\x1b[201~"), (PROMPT, b"\r"),
            (b"three", b"!!touch ran"), (PROMPT, b"\x01\x7f"), (PROMPT, b"\r"),
            (b"four", b"/quit\r")]
    script = [msg([text(t)]) for t in ("one", "two", "three", "four")]
    out, reqs = run_pty_keys(script, keys, ui_env(), args=(), size=(24, 80), settle=True)
    check(out.count("\r> !touch ran\x1b[K") >= 4, "shown as a message:\n" + repr(out))
    check(len(reqs) == 4 and "Bash touch" not in out, "nothing ran:\n" + repr(out))
    for h, body in reqs:
        check(body["messages"][-1]["content"][0]["text"] == "!touch ran", "sent as typed")


@test
def pty_bang_alone_says_what_to_type():
    """Enter at an empty "! " prompt (or with only blanks) explains it."""
    hint = "Type a command after !, for example !ls"
    keys = [(PROMPT, b"!"), (PROMPT, b"\r"), (hint.encode(), b"!  \x0a"), (PROMPT, b"\r"),
            (hint.encode(), b"/quit\r")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(24, 80), settle=True)
    check(out.count("! \x1b[K\r\n") == 2 and out.count(hint) == 2, "hint:\n" + repr(out))
    check(len(reqs) == 0 and "Bash" not in out, "nothing sent or run:\n" + repr(out))


@test
def pty_wide_characters_never_fill_the_last_column():
    """A word of wide characters that moved down whole and is still too
    long is cut before the last column (ESC[K there would erase it)."""
    wide = u"\u5bbd"
    keys = [(PROMPT, (" " + wide * 9).encode("utf-8")), (PROMPT, b"\r"), (b"ok", b"/quit\r")]
    out, reqs = run_pty_keys([msg([text("ok")])], keys, ui_env(LC_ALL=UTF8), args=(),
                             size=(14, 20), settle=True)
    check(wide * 9 not in out, "9 of them take all 20 columns:\n" + repr(out))
    check("  " + wide * 8 + "\x1b[K\r\n  " + wide + "\x1b[K\r\n" in out,
          "8, then 1:\n" + repr(out))
    check(reqs[0][1]["messages"][-1]["content"][0]["text"] == " " + wide * 9, "sent whole")


@test
def pty_empty_reply_leaves_one_blank_line():
    """A reply with nothing in it, after a tool or a message: the blank line
    the spinner made is the one above the next prompt, and a !command after
    it gets its own. It leaves no message: the API would refuse an empty one."""
    script = [msg([tool("bash", {"command": "echo hi"})], "tool_use"), msg([]), msg([]), msg([text("Seen.")])]
    keys = [(PROMPT, b"go\r"), (b"| hi", b"again\r"), (b"\r* ", b"!echo x\r"),
            (b"Seen.", b"/quit\r")]
    out, reqs = run_pty_keys(script, keys, ui_env(), args=(), size=(24, 80), settle=True)
    check(len(reqs) == 4, "four requests:\n" + repr(out))
    plain = last_states(out, (24, 80))
    check(re.search(r"  \| hi\n\n> again\n\n! echo x\n\n\S Bash echo x\n  \| x\n\nSeen\.\n\n> /quit", plain) is not None,
          "one blank line each:\n" + plain)


@test
def pty_key_prompt_has_a_blank_line_above_and_below():
    d = tempfile.mkdtemp(prefix="codeosx-key-")
    keys = [(b"API key", b"sk-typed-0123456789abcdef\r"), (PROMPT, b"/quit\r")]
    out, reqs = run_pty_keys([], keys, ui_env(ANTHROPIC_API_KEY=None,
                                              CODEOSX_KEY_FILE=os.path.join(d, "k")),
                             args=(), size=(24, 80), settle=True)
    shutil.rmtree(d, ignore_errors=True)
    flat = out.replace("\x1b[?2004h", "")
    check("commands\r\n\r\nPlease input" in flat, "blank line above:\n" + repr(flat[-600:]))
    check("--logout\r\n\r\n\x1b[?25l\r> " in flat, "blank line below:\n" + repr(flat[-200:]))


@test
def pty_ctrl_c_hint_takes_the_prompts_line():
    """Ctrl-C with nothing typed: the hint is written on the line "> " was
    on, then a blank line and "> " again; a second Ctrl-C exits."""
    keys = [(PROMPT, b"\x03"), (b"again", b"\x03")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(24, 80), ctty=True,
                             settle=True)
    flat = out.replace("\x1b[?2004h", "").replace("\x1b[?2004l", "")
    check("commands\r\n\r\n\x1b[?25l\r> \x1b[K\r\x1b[2C\x1b[?25h\r\x1b[K"
          "Press Ctrl-C again to exit\r\n\r\n\x1b[?25l\r> " in flat,
          "the hint on the prompt's line:\n" + repr(flat[-300:]))


@test
def one_line_answers_have_a_blank_line_above():
    r = Run([], prompt=None, stdin=b"/effort high\n/frob\n!\n/status\n")
    for line in ("Effort: high", "Unknown command. Type /help.", "Type a command after !",
                 "  Model     "):
        i = r.out.find(line)
        check(i > 2 and r.out[i - 2:i] == "\n\n" and r.out[i - 3] != "\n",
              "one blank line above %r" % line, r)
    r.cleanup()


@test
def piped_output_starts_without_a_blank_line():
    r = Run([msg([tool("bash", {"command": "echo hi"})], "tool_use"), msg([text("done")])])
    check(r.out[0] != "\n" and r.out.split("\n")[0].endswith("Bash echo hi"),
          "no blank line first: %r" % r.out[:40], r)
    r.cleanup()


ASK = {"questions": [{"question": "Which \x1b[2Kone?", "header": "Pick",
                      "multiSelect": False,
                      "options": [{"label": "Alpha", "description": "first"},
                                  {"label": "Beta", "description": "second"}]}]}


def ask_user_session(env):
    script = [msg([tool("ask", ASK)], "tool_use"), msg([text("ok")])]
    keys = [(b"Choose", b"x\r"), (b"from 1 to 3", b"1\r")]   # a wrong answer, then 1
    out, reqs = run_pty_keys(script, keys, env)
    check(len(reqs) == 2, "answered:\n" + out)
    res = [b for b in reqs[1][1]["messages"][-1]["content"] if b["type"] == "tool_result"]
    check("-> Alpha" in res[0]["content"], "first option chosen:\n" + repr(res))
    check("\x1b[2K" not in out.replace("\r\x1b[2K", "") and "^[[2K" in out,
          "model text printed safely:\n" + repr(out))
    check("\x1b[A" not in out and "\x1b[1A" not in out, "append-only (no cursor up):\n" + repr(out))
    return out


@test
def pty_ask_user_ascii_without_color():
    for env in ({"TERM": "xterm", "NO_COLOR": "1", "LANG": "C"},
                {"TERM": "dumb", "NO_COLOR": None, "LANG": "en_US.UTF-8"}):
        out = ask_user_session(env)
        check("\x1b[1m" not in out and "\x1b[0m" not in out, "no colour:\n" + repr(out))
        check(all(ord(c) < 128 for c in out), "ASCII only:\n" + repr(out))
        check("Choose >" in out and "1. Alpha" in out, "ASCII glyphs:\n" + repr(out))


@test
def pty_ask_user_unicode_with_color():
    out = ask_user_session({"TERM": "xterm", "NO_COLOR": None, "LC_CTYPE": "en_US.UTF-8"})
    check("\x1b[1m" in out, "colour on:\n" + repr(out))
    check("Choose \x1b[2m\u203a" in out, "Mac Roman glyph:\n" + repr(out))


@test
def pty_ask_user_wraps_like_replies():
    """Questions, labels, descriptions and the answer wrap on words where
    prose does (90 columns, or the terminal), later rows under the first."""
    q = "Where should it keep its settings, " + "and all of the other files " * 5 + "too?"
    label = "In the usual place for them, " + "which is the Library folder " * 3
    desc = "Other tools can read it there, " + "and it is in the backups " * 4
    ask = {"questions": [{"header": "Storage", "question": q, "multiSelect": False, "options": [
        {"label": label.strip(), "description": desc.strip()},
        {"label": "Text", "description": "http://x.test/" + "y" * 100}]}]}
    for cols in (120, 60, 24):
        out, reqs = run_pty_keys([msg([tool("ask", ask)], "tool_use"), msg([text("ok")])],
                                 [(b"Choose", b"1\r")], ui_env(NO_COLOR=None), size=(60, cols))
        rows = last_states(out).split("\n")
        rows = rows[[r.startswith("  Storage: ") for r in rows].index(True):]
        end = [r.startswith("  Choose") for r in rows].index(True)
        lim = min(cols, 90)
        check(lim - 12 <= max(len(r) for r in rows[:end]) <= lim, "%d columns:\n%s" % (cols, out))
        one = [r.startswith("    1. ") for r in rows].index(True)
        two = [r.startswith("    2. ") for r in rows].index(True)
        check(" ".join(r[2:] for r in rows[:one]) == "Storage: " + q, "question:\n" + "\n".join(rows))
        check(" ".join(r[7:] for r in rows[one:two]) == label + desc.strip(),
              "label, description:\n" + "\n".join(rows))
        check(all(r.startswith("       ") for r in rows[one + 1:two]), "indent:\n" + "\n".join(rows))
        check("http://x.test/" + "y" * 100 == "".join(r[7:] for r in rows[two + 1:end - 1]),
              "a long word, broken:\n" + "\n".join(rows))
        rows = rows[end + 1:rows.index("", end)]
        check(all(r.startswith("  | ") and len(r) <= lim for r in rows)
              and " ".join(r[4:] for r in rows) == label.strip(), "answer:\n" + "\n".join(rows))


# --------------------------------------------------------------------------
# API key: environment, saved key, asking once
# --------------------------------------------------------------------------

def key_file(d, content, mode=0o600):
    p = os.path.join(d, "api_key")
    with open(p, "w") as f:
        f.write(content)
    os.chmod(p, mode)
    return p


@test
def no_key_anywhere_without_terminal_fails_clearly():
    d = tempfile.mkdtemp(prefix="codeosx-key-")
    r = Run([msg([text("ok")])], env={"ANTHROPIC_API_KEY": None,
                                       "CODEOSX_KEY_FILE": os.path.join(d, "api_key")})
    check(r.code == 1 and not r.requests, "no request sent", r)
    check("no API key" in r.err, "explains what to do", r)
    shutil.rmtree(d)
    r.cleanup()


@test
def saved_key_file_is_used_when_env_unset():
    d = tempfile.mkdtemp(prefix="codeosx-key-")
    p = key_file(d, "sk-saved-0123456789\n")
    r = Run([msg([text("ok")])], env={"ANTHROPIC_API_KEY": None, "CODEOSX_KEY_FILE": p})
    check(r.code == 0, "exit 0", r)
    check(r.requests[0][0].get("x-api-key") == "sk-saved-0123456789", "saved key sent", r)
    shutil.rmtree(d)
    r.cleanup()


@test
def key_file_readable_by_others_is_ignored():
    d = tempfile.mkdtemp(prefix="codeosx-key-")
    p = key_file(d, "sk-saved-0123456789\n", 0o644)
    r = Run([msg([text("ok")])], env={"ANTHROPIC_API_KEY": None, "CODEOSX_KEY_FILE": p})
    check(r.code == 1 and not r.requests, "not used", r)
    check("chmod 600" in r.err, "says why", r)
    shutil.rmtree(d)
    r.cleanup()


@test
def env_key_wins_and_nothing_is_saved():
    d = tempfile.mkdtemp(prefix="codeosx-key-")
    p = os.path.join(d, "api_key")
    r = Run([msg([text("ok")])], env={"CODEOSX_KEY_FILE": p})
    check(r.requests[0][0].get("x-api-key") == "sk-test-0123456789", "env key sent", r)
    check(not os.path.exists(p), "env key not stored", r)
    p2 = key_file(d, "sk-saved-0123456789\n")
    r2 = Run([msg([text("ok")])], env={"CODEOSX_KEY_FILE": p2})
    check(r2.requests[0][0].get("x-api-key") == "sk-test-0123456789", "env beats saved", r2)
    shutil.rmtree(d)
    r.cleanup()
    r2.cleanup()


@test
def pty_asks_for_key_once_saves_it_and_hides_it():
    d = tempfile.mkdtemp(prefix="codeosx-key-")
    p = os.path.join(d, "api_key")
    secret = "sk-typed-0123456789abcdef"
    code, out, wd, reqs = run_pty([msg([text("ok")])],
                                  env_extra={"ANTHROPIC_API_KEY": None,
                                             "CODEOSX_KEY_FILE": p},
                                  key="  " + secret + " ")
    check(code == 0, "exit 0: " + out)
    check(reqs and reqs[0][0].get("x-api-key") == secret, "typed key used (trimmed)")
    check(secret not in out, "key never echoed")
    check(os.path.exists(p) and (os.stat(p).st_mode & 0o777) == 0o600, "saved 0600")
    with open(p) as f:
        check(f.read().strip() == secret, "saved content")
    # Second start: no prompt, saved key used.
    code, out, wd2, reqs = run_pty([msg([text("ok")])],
                                   env_extra={"ANTHROPIC_API_KEY": None,
                                              "CODEOSX_KEY_FILE": p})
    check("Please input Anthropic API Key" not in out, "not asked again")
    check(reqs and reqs[0][0].get("x-api-key") == secret, "saved key used")
    # --logout removes it.
    e = dict(os.environ, CODEOSX_KEY_FILE=p)
    lo = subprocess.run([BINARY, "--logout"], env=e, stdout=subprocess.PIPE)
    check(lo.returncode == 0 and not os.path.exists(p), "--logout removes the key")
    shutil.rmtree(d)
    shutil.rmtree(wd, ignore_errors=True)
    shutil.rmtree(wd2, ignore_errors=True)


@test
def pty_default_key_file_round_trip():
    """No CODEOSX_KEY_FILE: the key goes in $HOME/.codeosx/api_key (0600),
    never the Keychain, and is read back without asking."""
    home = tempfile.mkdtemp(prefix="codeosx-home-")
    secret = "sk-default-file-0123456789"
    env = {"ANTHROPIC_API_KEY": None, "CODEOSX_KEY_FILE": None, "HOME": home}
    path = os.path.join(home, ".codeosx", "api_key")
    code, out, wd, reqs = run_pty([msg([text("ok")])], env_extra=env, key=secret)
    check(path in out and "Keychain" not in out, "key file is the store: " + out)
    check(os.path.exists(path) and (os.stat(path).st_mode & 0o777) == 0o600,
          "saved 0600 in ~/.codeosx")
    check(reqs and reqs[0][0].get("x-api-key") == secret, "typed key used: " + out)
    code, out, wd2, reqs = run_pty([msg([text("ok")])], env_extra=env)
    check("Please input Anthropic API Key" not in out, "not asked again: " + out)
    check(reqs and reqs[0][0].get("x-api-key") == secret, "key read back from the file")
    lo = subprocess.run([BINARY, "--logout"], env=dict(os.environ, HOME=home),
                        stdout=subprocess.PIPE)
    check(b"Removed" in lo.stdout and not os.path.exists(path), "--logout removes it")
    shutil.rmtree(home, ignore_errors=True)
    shutil.rmtree(wd, ignore_errors=True)
    shutil.rmtree(wd2, ignore_errors=True)


@test
def latest_api_request_shape():
    r = Run([msg([text("ok")])])
    check(r.code == 0, "exit 0", r)
    h, body = r.requests[0]
    check(h.get("anthropic-version") == "2026-10-21", "latest API version", r)
    check(body.get("output_config") == {"effort": "high"}, "effort set explicitly", r)
    check(body["max_tokens"] == 64000, "64K output budget when streaming", r)
    check(all(t.get("eager_input_streaming") is True for t in body["tools"]),
          "tool input streams eagerly", r)
    check(not any(k in body for k in ("temperature", "top_p", "top_k", "thinking")),
          "no sampling params, thinking left to the model", r)
    r.cleanup()


@test
def system_prompt_describes_this_computer():
    """The environment lines are the machine's real values, or "unknown"."""
    for sub in (None, "1"):
        prompt_is_right(sub)


def prompt_is_right(sub):
    r = Run([msg([text("ok")])], env={"CODEOSX_SUB_AGENT": sub})
    s = r.requests[0][1]["system"]
    env = dict(re.findall(r"(?m)^- ([A-Z][A-Za-z ]+?) is (.+)$", s.split("Guidelines")[0]))
    check(list(env) == ["OS", "Computer", "Processor", "RAM", "Disk space", "Working directory",
                        "Date"], "the lines: " + repr(env), r)
    ctl = lambda k: subprocess.run(["sysctl", "-n", k], stdout=subprocess.PIPE,
                                   stderr=subprocess.DEVNULL).stdout.decode().strip()
    if sys.platform == "darwin":
        check(env["Computer"] == ctl("hw.model"), "model: " + repr(env), r)
        cpu = re.match(r"(.+), (\d+) cores?$", env["Processor"])
        check(cpu and cpu.group(2) == (ctl("hw.physicalcpu") or ctl("hw.ncpu"))
              and cpu.group(1).strip() == (ctl("machdep.cpu.brand_string") or cpu.group(1)),
              "processor: " + repr(env), r)
        gb = float(ctl("hw.memsize") or ctl("hw.physmem")) / 2 ** 30
        n, unit = env["RAM"].split()
        check(abs(float(n) / (1 if unit == "GB" else 1024) - gb) <= 0.51, "memory: " + repr(env), r)
    else:
        check(env["Computer"] == env["Processor"] == env["RAM"] == "unknown", repr(env), r)
    v = os.statvfs(r.dir)
    m = re.match(r"([\d.]+) ([MG]B) free of ([\d.]+) ([MG]B)$", env["Disk space"])
    check(m, "disk: " + repr(env), r)
    size = float(m.group(3)) * (1e9 if m.group(4) == "GB" else 1e6)
    check(abs(size - v.f_blocks * v.f_frsize) <= 0.06 * size, "disk size: " + repr(env), r)
    check("%" not in s and s.rstrip().endswith("limit their use.") == bool(sub), "all filled in:\n" + s, r)
    about = s.partition("\nHow CodeOSX works\n")[2]
    check(sub or about.rstrip().split("\n")[-1].startswith("- You can run codeosx --help"), "last line:\n" + about, r)
    check(("codeosx -p" in about) == ("-m with fable, opus, sonnet or haiku" in about)
          == ("run codeosx --help" in about) == bool(about)
          == (not sub), "only the main agent is told how CodeOSX works:\n" + s, r)
    if about:       # the commands and options it names exist
        h = Run([], prompt=None, args=(), stdin=b"/help\n/quit\n")
        cmds = re.findall(r"(?<=[ ,])/[a-z]+", about)
        check(len(cmds) == 8 and not [c for c in cmds if "\n  %s " % c not in h.out], repr(cmds), h)
        h.cleanup()
    texts = [s.replace(env["Working directory"], "")]
    for t in r.requests[0][1]["tools"]:
        texts.append(t["description"])
        texts += re.findall(r'"description": "([^"]*)"', json.dumps(t["input_schema"]))
    check(not [x for x in texts if re.search(u"[:\u2013\u2014]", x)], "no colons or dashes: " + repr(texts), r)
    r.cleanup()


@test
def system_prompt_option_shows_what_is_sent():
    """--system-prompt needs no key and sends nothing; it prints the text of a
    real request, and the schemas are the same JSON."""
    r = Run([msg([text("ok")])], env={"CODEOSX_SUB_AGENT": None})
    body = r.requests[0][1]

    def same(s, run):       # but for the folder, and the free space of that moment
        return re.sub(r"Disk space is .*", "Disk", s.replace(os.path.realpath(run.dir), "DIR"))

    for sub in (None, "1"):     # also from a command: what the main agent gets
        s = Run([], prompt=None, args=("--system-prompt",), env={"ANTHROPIC_API_KEY": None, "CODEOSX_SUB_AGENT": sub})
        check(s.code == 0 and not s.err and not s.requests, "exit 0, nothing sent", s)
        parts = re.split(r"(?m)^=== (.+) ===\n\n", s.out)
        check(parts[1::2] == ["System prompt"] + ["Tool " + t["name"] for t in body["tools"]], repr(parts[1::2]), s)
        check(same(parts[2], s) == same(body["system"], r) + "\n", "the system prompt", s)
        for t, shown in zip(body["tools"], parts[4::2]):
            desc, _, schema = shown.partition("\n\n")
            check(desc == t["description"] and json.loads(schema) == t["input_schema"], t["name"], s)
        s.cleanup()
    r.cleanup()


@test
def effort_and_output_budget_settings():
    r = Run([msg([text("ok")])], env={"CODEOSX_EFFORT": "xhigh"})
    check(r.requests[0][1].get("output_config") == {"effort": "xhigh"}, "xhigh", r)
    r.cleanup()
    r = Run([msg([text("ok")])], env={"CODEOSX_EFFORT": "default"})
    check("output_config" not in r.requests[0][1], "default: left to the API", r)
    r.cleanup()
    r = Run([msg([text("ok")])], env={"CODEOSX_EFFORT": "extreme"})
    check(r.code != 0 and not r.requests and "CODEOSX_EFFORT" in r.err, "bad level refused", r)
    r.cleanup()
    r = Run([msg([text("ok")])], env={"CODEOSX_MODEL": "claude-haiku-4-5"})
    check("output_config" not in r.requests[0][1], "not sent to a model without effort", r)
    r.cleanup()
    r = Run([msg([text("ok")])], env={"CODEOSX_STREAM": "0"})
    body = r.requests[0][1]
    check(body["max_tokens"] == 16000 and "stream" not in body, "16K without streaming", r)
    check(not any("eager_input_streaming" in t for t in body["tools"]), "no eager field", r)
    r.cleanup()


MODELS = {"fable": "claude-fable-5-2", "opus": "claude-opus-5-6",
          "sonnet": "claude-sonnet-5-6", "haiku": "claude-haiku-5-5"}


@test
def model_option_takes_a_name():
    """-m NAME is the newest model of that name, with the features it has; it
    wins over CODEOSX_MODEL, which takes the names too, and model ids."""
    for name, id_ in MODELS.items():
        r = Run([msg([text("ok")], model=id_)], args=("-m", name), env={"CODEOSX_MODEL": "claude-opus-4-8"})
        h, body = r.requests[0]
        check(r.code == 0 and body["model"] == id_, "%s: %s" % (name, body["model"]), r)
        check(body["output_config"] == {"effort": "high"} and "context_management" in body, name, r)
        check(("fallbacks" in body) == ("fallback" in h["anthropic-beta"]) == (name != "haiku"),
              name + ": fallback", r)
        check("answered by" not in r.out, name + ": no notice", r)
        r.cleanup()
    for args, value, want in ((("--model", "Haiku"), None, MODELS["haiku"]), ((), "sonnet", MODELS["sonnet"]),
                              ((), "claude-opus-4-8", "claude-opus-4-8")):
        r = Run([msg([text("ok")])], args=args, env={"CODEOSX_MODEL": value})
        check(r.requests[0][1]["model"] == want, want, r)
        r.cleanup()


@test
def model_option_refuses_other_names():
    for bad in ("claude-opus-5-6", "opus-5", "opu", "", "-p"):
        r = Run([msg([text("ok")])], args=("-m", bad))
        check(r.code == 2 and not r.requests, "refused: " + repr(bad), r)
        check(r.err == "Unknown model: %s. Use fable, opus, sonnet or haiku.\n" % bad, "says why", r)
        r.cleanup()
    r = Run([msg([text("ok")])], args=("-m",))
    check(r.code == 2 and not r.requests and r.err.startswith("Unknown option: -m\n"), "no name", r)
    r.cleanup()


@test
def model_command_lists_the_four():
    r = Run([msg([text("ok")], model=MODELS["haiku"])], prompt=None, args=(), env={"CODEOSX_MODEL": None},
            stdin=b"/model\n4\n/model Fable\n/model 5\n/model opus-5\n/model\nsonnet\n/status\n/model haiku\n/status\nhi\n/quit\n")
    rows = re.findall(r"(?m)^  (\d)\. (\S+) +(\S+) +(\S+)(  \(current\))?$", r.out)
    check(rows[:4] == [("1", "fable", "$8.00", "$40.00", ""), ("2", "opus", "$4.00", "$20.00", "  (current)"),
                       ("3", "sonnet", "$2.00", "$10.00", ""), ("4", "haiku", "$0.10", "$0.50", "")], repr(rows), r)
    check(len(rows) == 8, "two lists of four", r)
    full = {name: "%s (%s)" % (name, id_) for name, id_ in MODELS.items()}
    check(re.findall(r"Model: (.+)", r.out) == [full["haiku"], full["fable"], "opus-5", full["sonnet"], full["haiku"]], "chosen", r)
    check(re.findall(r"Enter keeps (\S+)\): ", r.out) == ["opus", "opus-5"], "what Enter keeps", r)
    check("There is no model 5." in r.out and "opus-5\nIt is not in the list." in r.out, "others", r)
    check(re.findall(r"(?m)^  Model     (.+)$", r.out) == [full["sonnet"], full["haiku"]], "/status", r)
    check(r.requests[0][1]["model"] == MODELS["haiku"], "sent", r)
    r.cleanup()


def used(m, in_=0, write=0, read=0, out=0, passes=None):
    """The reply m, with this usage. passes: usage.iterations."""
    m["json"]["usage"] = dict({"input_tokens": in_, "cache_creation_input_tokens": write,
                               "cache_read_input_tokens": read, "output_tokens": out},
                              **({"iterations": passes} if passes else {}))
    return m


def one_pass(kind, model=None, **n):
    e = dict(used(msg([]), **n)["json"]["usage"], type=kind)
    return dict(e, model=model) if model else e


def cost_rows(replies, lines=None, env=None):
    """/cost at the end of a chat with these replies: {row: (tokens, cost)}, and the run."""
    r = Run(replies, prompt=None, args=(), env=dict({"CODEOSX_MODEL": None}, **(env or {})),
            stdin=lines or b"go\n" * len(replies) + b"/cost\n/status\n")
    rows = re.findall(r"(?m)^  (Input|Cache writes|Cache reads|Output|Total) +([\d,]+) +(\S+)$", r.out)
    check(len(rows) == 5, "five rows: %r" % rows, r)
    return {name: (int(n.replace(",", "")), cost) for name, n, cost in rows}, r


def costs(rows):
    return [rows[k][1] for k in ("Input", "Cache writes", "Cache reads", "Output", "Total")]


@test
def cost_uses_each_models_prices():
    """List prices per million tokens; haiku's depend on the size of each
    prompt, cache reads and writes included: 100,000 tokens, then one more."""
    mil = 1000000
    for name, want in (("fable", ["$8.00", "$10.00", "$0.20", "$40.00", "$58.20"]),
                       ("opus", ["$4.00", "$5.00", "$0.20", "$20.00", "$29.20"]),
                       ("sonnet", ["$2.00", "$2.50", "$0.10", "$10.00", "$14.60"])):
        rows, r = cost_rows([used(msg([text("ok")], model=MODELS[name]), mil, mil, mil, mil)],
                            env={"CODEOSX_MODEL": name})
        check(costs(rows) == want, "%s: %r" % (name, rows), r)
        check(rows["Total"][0] == 4 * mil and "  Total            4,000,000" in r.out, "tokens", r)
        check("  Cost      %s (see /cost)\n" % want[4] in r.out, "/status", r)
        r.cleanup()
    for more, want in ((0, ["$0.10", "$0.25", "$0.02", "$0.25", "$0.62"]),
                       (1, ["$0.50", "$1.25", "$0.10", "$1.25", "$3.10"])):
        rows, r = cost_rows([used(msg([text("ok")], model=MODELS["haiku"]), 20000 + more, 40000, 40000, 10000)
                             for i in range(50)], env={"CODEOSX_MODEL": "haiku"})
        check(costs(rows) == want, "haiku, %d more: %r" % (more, rows), r)
        r.cleanup()


@test
def cost_goes_on_after_clear():
    """Each request at the price of its model, added up for the session."""
    rows, r = cost_rows([used(msg([text("ok")]), 1000000, out=1000),
                         used(msg([text("ok")], model=MODELS["sonnet"]), 1000000, out=1000)],
                        b"/cost\none\n/clear\n/model sonnet\ntwo\n/usage\n")
    check(r.out.count("Nothing used yet. Send a message first.") == 1, "at the start", r)
    check(rows["Input"] == (2000000, "$6.00") and rows["Output"] == (2000, "$0.03")
          and rows["Total"] == (2002000, "$6.03"), repr(rows), r)
    check("/clear does not reset it" in r.out and "Sub agents" in r.out, "says what it counts", r)
    r.cleanup()
    rows, r = cost_rows([used(msg([text("ok")]), 2000, out=1)])
    check(costs(rows) == ["<$0.01", "$0.00", "$0.00", "<$0.01", "<$0.01"], "under a cent: %r" % rows, r)
    r.cleanup()


@test
def cost_of_a_fallback_answer():
    """The model that answered sets the price, and an attempt that was
    declined counts if it had begun to answer."""
    old = "claude-opus-4-8"
    rows, r = cost_rows([used(msg([text("ok")], model=old), 1000000, out=100000)])
    check(costs(rows) == ["$5.00", "$0.00", "$0.00", "$2.50", "$7.50"], "no list of passes: %r" % rows, r)
    r.cleanup()
    for out, want in ((0, (1000000, "$5.00")), (10, (2000000, "$13.00"))):
        rows, r = cost_rows([used(msg([text("ok")], model=old), 1000000, out=100000, passes=[
            one_pass("message", MODELS["fable"], in_=1000000, out=out),
            one_pass("fallback_message", old, in_=1000000, out=100000)])], env={"CODEOSX_MODEL": "fable"})
        check(rows["Input"] == want, "declined after %d tokens: %r" % (out, rows), r)
        check("answered by " + old in r.out, "notice", r)
        r.cleanup()


@test
def cost_includes_the_compaction():
    """Its pass is priced by itself, at the asked model's price and with its own
    cache reads; the top-level counts, which leave it out, are not added."""
    m = used(msg([COMPACT, text("ok")], model=MODELS["haiku"]), 20000, out=1000000, passes=[
        one_pass("compaction", in_=200000, read=1000000, out=400000),
        one_pass("message", MODELS["haiku"], in_=20000, out=1000000)])
    rows, r = cost_rows([m], env={"CODEOSX_MODEL": "haiku"})
    check(rows == {"Input": (220000, "$0.10"), "Cache writes": (0, "$0.00"), "Cache reads": (1000000, "$0.05"),
                   "Output": (1400000, "$1.50"), "Total": (2620000, "$1.65")}, repr(rows), r)
    check("[context compacted: 200000 input tokens summarised]" in r.out, "the note", r)
    r.cleanup()


@test
def cost_of_an_unknown_model():
    """No price: the tokens, no amount, and why; what has a price still counts."""
    note = "The price of claude-next-9 is not known, so what it used is not in the cost.\n"
    new = used(msg([text("ok")], model="claude-next-9"), 1000000, out=10)
    rows, r = cost_rows([new], env={"CODEOSX_MODEL": "claude-next-9"})
    check(rows["Input"] == (1000000, "?") and costs(rows) == ["?"] * 5 and "$" not in r.out, repr(rows), r)
    check(note in r.out and "  Cost      not known (see /cost)\n" in r.out, "says so", r)
    r.cleanup()
    rows, r = cost_rows([used(msg([text("ok")]), 1000000, out=10), new])
    check(rows["Input"] == (2000000, "$4.00") and note in r.out, repr(rows), r)
    r.cleanup()
    dated = used(msg([text("ok")], model="claude-haiku-4-5-20251001"), 1000000, out=10)
    rows, r = cost_rows([dated], env={"CODEOSX_MODEL": "claude-haiku-4-5"})
    check(rows["Input"] == (1000000, "$1.00"), "an id with its date: %r" % rows, r)
    r.cleanup()


def screens(cols, keys, script=(), **env):
    """What each command in keys shows in a terminal of that width, as a list."""
    keys = [k if isinstance(k, tuple) else (PROMPT, k) for k in keys] + [(PROMPT, b"/quit\r")]
    out, reqs = run_pty_keys(list(script), keys, ui_env(**env), args=(), size=(60, cols), settle=True)
    out = last_states(out)
    for l in out[out.index("for commands"):].split("\n"):
        check(len(l) <= cols or "codeosx-pty-" in l, "wider than %d: %r" % (cols, l))
    return [s.split("\n", 1)[1] for s in out.split("\n\n> ")[1:-1]]


@test
def pty_screens_of_commands():
    """/model, /cost and /status at 80 and 40 columns: the columns line up in
    both, and one blank line is above and below each screen."""
    reply = used(msg([text("Fixed.")]), 7000, 12200, 118400, 2740)
    models = ("\n             Input   Output\n  1. fable   $8.00   $40.00\n"
              "  2. opus    $4.00   $20.00  (current)\n  3. sonnet  $2.00   $10.00\n"
              "  4. haiku   $0.10    $0.50\n\n")
    table = ("\n                      Tokens      Cost\n"
             "  Input                7,000     $0.03\n  Cache writes        12,200     $0.06\n"
             "  Cache reads        118,400     $0.02\n  Output               2,740     $0.05\n"
             "  Total              140,340     $0.17\n\n")
    version = subprocess.check_output([BINARY, "-v"]).decode().split()[1]
    status = "\n  Model     opus (claude-opus-5-6)\n  Effort    high\n  Cost      $0.17 (see /cost)\n  Folder    /"
    keys = [b"/model\r", (b"Enter keeps opus): ", b"\r"), b"hi\r", b"/cost\r", b"/status\r", b"/model\r", b"/frob\r"]
    for cols, notes in ((80, [
            "Dollars per million tokens. fable is the most capable, haiku the fastest.\n"
            "haiku costs 5 times as much once a chat is over 100,000 tokens.\n\n"
            "Number or name (Enter keeps opus): ",
            "An estimate from list prices, since CodeOSX started (/clear does not reset it).\n"
            "Sub agents are not in it, nor what a reply you stopped had written.",
            "The model is chosen at the start of a chat. Type /clear to start a new chat,\nthen /model.",
            "Unknown command. Type /help. To send it as a message, put a space before it."]), (40, [
            "Dollars per million tokens. fable is the\nmost capable, haiku the fastest.\n"
            "haiku costs 5 times as much once a chat\nis over 100,000 tokens.\n\n"
            "Number or name (Enter keeps opus): ",
            "An estimate from list prices, since\nCodeOSX started (/clear does not reset\n"
            "it). Sub agents are not in it, nor what\na reply you stopped had written.",
            "The model is chosen at the start of a\nchat. Type /clear to start a new chat,\nthen /model.",
            "Unknown command. Type /help. To send it\nas a message, put a space before it."])):
        s = screens(cols, keys, [reply])
        check(s[0] == models + notes[0], "/model at %d:\n%s" % (cols, s[0]))
        check(s[2] == table + notes[1], "/cost at %d:\n%s" % (cols, s[2]))
        check(s[3].startswith(status) and s[3].endswith("\n  Version   " + version), "/status at %d:\n%s" % (cols, s[3]))
        check(s[4] == "\nModel: opus (claude-opus-5-6)\n" + notes[2], "/model in a chat at %d:\n%s" % (cols, s[4]))
        check(s[5] == "\n" + notes[3], "unknown at %d:\n%s" % (cols, s[5]))


@test
def pty_help_and_effort_screens():
    """One column for commands and keys, at any width; notes wrap where
    replies do on a wide terminal."""
    for cols in (200, 80, 40):
        help_, effort = screens(cols, [b"/help\r", b"/effort\r", (b"Enter keeps high): ", b"2\r")])
        rows = help_.strip("\n").split("\n")
        check(rows[0] == "Commands:" and "Keys:" in rows, "two parts:\n" + help_)
        for l in rows:
            check(l == "" or not l.startswith(" ") or (l[18:20] == "  " and l[20] != " "), "column 20: %r" % l)
        for c in ("/model", "/effort", "/cost", "/status", "/show", "/clear", "/help", "/quit", "!COMMAND"):
            check(sum(l.startswith("  " + c) for l in rows) == 1, c + " listed:\n" + help_)
        check(effort.startswith("\n  1. low\n  2. medium\n  3. high  (current)\n  4. xhigh\n  5. max\n\nHigher levels")
              and effort.endswith(": 2\nEffort: medium"), "/effort:\n" + effort)
    s = screens(200, [b"hi\r", b"/cost\r"], [msg([text("ok")])])
    check(s[1].endswith("\n\nAn estimate from list prices, since CodeOSX started (/clear does not reset it). Sub agents\n"
                        "are not in it, nor what a reply you stopped had written."), "90 columns at most:\n" + s[1])


@test
def slash_message_after_a_space():
    r = Run([msg([text("ok")])], prompt=None, stdin=b"/etc/hosts is odd\n /etc/hosts is odd\n")
    check(len(r.requests) == 1 and r.out.count("put a space before it") == 1, "the second is sent", r)
    check(r.requests[0][1]["messages"][0]["content"][0]["text"] == " /etc/hosts is odd", "as typed", r)
    r.cleanup()


@test
def fallbacks_and_compaction_for_mythos():
    r = Run([msg([text("ok")], model="claude-mythos-5-2")],
            env={"CODEOSX_MODEL": "claude-mythos-5-2"})
    h, body = r.requests[0]
    check(body.get("fallbacks") == "default" and "context_management" in body, "both on", r)
    r.cleanup()


@test
def refusal_names_its_category():
    m = msg([], "refusal")
    m["json"]["stop_details"] = {"type": "refusal", "category": "cyber"}
    r = Run([m])
    check(r.code != 0 and "cyber" in r.err + r.out, "category shown", r)
    r.cleanup()


# --------------------------------------------------------------------------
# HTTPS providers (CODEOSX_TLS). A stand-in for pqpipe: it prints pqpipe's
# -v handshake lines and relays stdin/stdout to host:port over plain TCP,
# so the helper plumbing is tested offline on every platform.
# --------------------------------------------------------------------------

FAKE_PQPIPE = r"""
import os, select, socket, sys
fail = os.environ.get("FAKE_PQPIPE_FAIL")
log = os.environ.get("FAKE_PQPIPE_LOG")
if log:
    open(log, "a").write(" ".join(sys.argv[1:]) + "\n")
if sys.argv[1:2] != ["-v"] or len(sys.argv) != 3:
    sys.stderr.write("pqpipe: usage\n"); sys.exit(2)
host, _, port = sys.argv[2].rpartition(":")
if fail:
    sys.stderr.write("pqpipe: %s:%s: %s\n" % (host, port, fail)); sys.exit(1)
s = socket.create_connection((host, int(port)))
sys.stderr.write("pqpipe: connected to %s:%s (127.0.0.1), name %s\n" % (host, port, host))
sys.stderr.write("pqpipe: TLS 1.3, TLS_CHACHA20_POLY1305_SHA256, group X25519MLKEM768 (0x11ec)\n")
sys.stderr.write("pqpipe: chain: 3 certificates sent, 2 verified up to anchor \"Test\"\n")
sys.stderr.flush()
open_in = True
while True:
    r, _, _ = select.select([s] + ([0] if open_in else []), [], [])
    if s in r:
        b = s.recv(65536)
        if not b:
            sys.exit(0)
        os.write(1, b)
    if 0 in r:
        b = os.read(0, 65536)
        if b:
            s.sendall(b)
        else:
            open_in = False
            s.shutdown(socket.SHUT_WR)
"""


def fake_pqpipe(d):
    path = os.path.join(d, "pqpipe")
    with open(path, "w") as f:
        f.write("#!" + sys.executable + "\n" + FAKE_PQPIPE)
    os.chmod(path, 0o755)
    return path


def pq_env(d, **extra):
    e = {"CODEOSX_USE_HTTPS": "1", "CODEOSX_TLS": "pqpipe",
         "CODEOSX_PQPIPE": fake_pqpipe(d), "CODEOSX_API_HOST": "localhost"}
    e.update(extra)
    return e


@test
def keepalive_through_the_pqpipe_helper():
    d = tempfile.mkdtemp(prefix="codeosx-pq-")
    log = os.path.join(d, "calls")
    r = Run([msg([tool("bash", {"command": "true"}, "t1")], "tool_use"),
             msg([text("done")]), msg([text("again")])], prompt=None,
            stdin=b"go\nmore\n/status\n", keepalive=True,
            env=pq_env(d, FAKE_PQPIPE_LOG=log))
    check(r.code == 0 and "done" in r.out and "again" in r.out, "replies arrive", r)
    check(len(r.requests) == 3 and r.connections == 1,
          "one helper, one connection (got %d)" % r.connections, r)
    calls = open(log).read().split("\n")
    check(calls[0] == "-v localhost:%d" % r.mock.port and len(calls) == 2,
          "argv as given, no shell: %r" % calls, r)
    check("TLS       pqpipe, TLS 1.3, X25519MLKEM768 (" in r.out, "/status names it", r)
    r.cleanup()
    shutil.rmtree(d, ignore_errors=True)


@test
def pqpipe_failure_line_is_shown_and_not_retried():
    d = tempfile.mkdtemp(prefix="codeosx-pq-")
    r = Run([msg([text("never")])],
            env=pq_env(d, FAKE_PQPIPE_FAIL="certificate not trusted (no path to a trust anchor)"))
    check(r.code != 0 and "certificate not trusted (no path to a trust anchor)" in r.err,
          "pqpipe's own message", r)
    check("Retrying" not in r.err and r.connections == 0, "not retried", r)
    r.cleanup()
    shutil.rmtree(d, ignore_errors=True)


@test
def pqpipe_error_mentioning_tls_is_not_a_handshake():
    # Only a line starting "pqpipe: TLS 1." means the handshake is done.
    d = tempfile.mkdtemp(prefix="codeosx-pq-")
    m = "the server only speaks TLS 1.2 (alert 70, protocol_version)"
    r = Run([msg([text("never")])], env=pq_env(d, FAKE_PQPIPE_FAIL=m))
    check(r.code != 0 and m in r.err, "pqpipe's error, not a connection", r)
    check(r.connections == 0, "no request sent", r)
    r.cleanup()
    shutil.rmtree(d, ignore_errors=True)


@test
def pqpipe_missing_or_bad_path_is_explained():
    r = Run([], env={"CODEOSX_USE_HTTPS": "1", "CODEOSX_TLS": "pqpipe",
                     "CODEOSX_PQPIPE": "/nonexistent/pqpipe"})
    check(r.code != 0 and "CODEOSX_PQPIPE=/nonexistent/pqpipe is not an executable file"
          in r.err and len(r.requests) == 0, "bad path", r)
    r.cleanup()
    if any(os.access(os.path.join(p, "pqpipe"), os.X_OK)
           for p in ("/usr/local/bin", "/opt/homebrew/bin")):
        return          # installed here: the search would find it
    r = Run([], env={"CODEOSX_USE_HTTPS": "1", "CODEOSX_TLS": "pqpipe",
                     "CODEOSX_PQPIPE": None, "PATH": "/nonexistent"})
    check(r.code != 0 and "pqpipe was not found" in r.err
          and "https://github.com/ClayGendron/pqpipe" in r.err
          and "make && sudo make install" in r.err, "install instructions", r)
    r.cleanup()


@test
def tls_setting_is_checked():
    r = Run([], env={"CODEOSX_TLS": "bearssl"})
    check(r.code != 0 and "CODEOSX_TLS must be auto, system or pqpipe" in r.err, "rejected", r)
    r.cleanup()
    r = Run([msg([text("x")])], prompt=None, stdin=b"/status\n")
    check("TLS       off (CODEOSX_USE_HTTPS=0)" in r.out, "plain HTTP shown", r)
    r.cleanup()


def main():
    global BINARY
    args = sys.argv[1:]
    only = None
    if "-k" in args:
        i = args.index("-k")
        only = args[i + 1]
        del args[i:i + 2]
    if args:
        BINARY = os.path.abspath(args[0])
    failed = 0
    ran = 0
    for t in TESTS:
        if only and only not in t.__name__:
            continue
        ran += 1
        t0 = time.time()
        try:
            t()
            print("ok    %-40s %.1fs" % (t.__name__, time.time() - t0))
        except Exception as e:
            failed += 1
            print("FAIL  %s\n%s" % (t.__name__, e))
    print("\n%d/%d passed" % (ran - failed, ran))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

