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

import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.join(ROOT, "build", "codeosx")


# --------------------------------------------------------------------------
# Mock server (raw sockets, so chunking and truncation are fully controlled)
# --------------------------------------------------------------------------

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
        self.requests.append((headers, json.loads(body.decode("utf-8"))))

        step = self.script.pop(0) if self.script else {"status": 500, "json": {}}
        if step.get("delay"):
            time.sleep(step["delay"])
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

    def close(self):
        self.sock.close()


def msg(content, stop="end_turn", model="claude-opus-5-5"):
    return {"json": {"id": "msg_1", "type": "message", "role": "assistant",
                     "model": model, "content": content, "stop_reason": stop,
                     "usage": {"input_tokens": 10, "output_tokens": 5}}}


def text(t):
    return {"type": "text", "text": t}


def tool(name, inp, id_="toolu_1"):
    return {"type": "tool_use", "id": id_, "name": name, "input": inp}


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


def test(fn):
    TESTS.append(fn)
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
    check(body["model"] == "claude-opus-5-5", "default model")
    check(body["cache_control"] == {"type": "ephemeral"}, "top-level cache_control")
    check(body["messages"] == [{"role": "user", "content": [text("hi")]}], "messages")
    check(sorted(t["name"] for t in body["tools"]) ==
          ["ask_user", "bash", "edit_file", "read_file", "write_file"], "five tools")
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
def empty_compaction_block_is_not_a_cut_point():
    empty = {"type": "compaction", "content": None}
    r = Run([msg([empty, text("running"), tool("bash", {"command": "true"})], "tool_use"),
             msg([text("done")])])
    msgs = r.requests[1][1]["messages"]
    check(len(msgs) == 3 and msgs[0]["role"] == "user", "full history still sent", r)
    r.cleanup()


@test
def fallback_model_is_reported():
    r = Run([msg([text("ok")], model="claude-sonnet-5-5")])
    check("answered by claude-sonnet-5-5" in r.out, "fallback notice", r)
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
def approval_denied_without_tty():
    r = Run([msg([tool("bash", {"command": "touch pwned"})], "tool_use"),
             msg([text("ok")])], args=())
    check(not os.path.exists(r.path("pwned")), "command must not run", r)
    check(len(r.requests) == 1, "stops after denial (no second request)", r)
    r.cleanup()


@test
def read_only_tool_runs_without_approval():
    r = Run([msg([tool("read_file", {"filePath": "/etc/hostname"})], "tool_use"),
             msg([text("ok")])], args=())
    check(len(r.requests) == 2, "read_file ran without approval", r)
    r.cleanup()


@test
def write_then_edit():
    r = Run([msg([tool("write_file", {"filePath": "a.txt", "content": "one\ntwo\n"})],
                 "tool_use"),
             msg([tool("edit_file", {"filePath": "a.txt", "oldString": "two",
                                     "newString": "TWO"})], "tool_use"),
             msg([text("ok")])])
    with open(r.path("a.txt")) as f:
        check(f.read() == "one\nTWO\n", "file edited", r)
    check(not r.results(2)[0].get("is_error"), "edit ok", r)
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
        r = Run([msg([tool("write_file", {"filePath": "a.txt", "content": "one\n"})],
                     "tool_use"),
                 msg([tool("edit_file", {"filePath": "a.txt", "oldString": "one",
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
             msg([tool("read_file", {"filePath": "big.txt"})], "tool_use"),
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
    r = Run([msg([tool("edit_file", {"filePath": "x", "oldString": "a", "newString": "b"})],
                 "tool_use"), msg([text("ok")])])
    res = r.results(1)[0]
    check(res.get("is_error"), "edit of unread file is an error", r)
    r.cleanup()
    shutil.rmtree(d)


@test
def stale_file_refused():
    script = [msg([tool("read_file", {"filePath": "s.txt"})], "tool_use"),
              msg([tool("bash", {"command": "sleep 1; echo changed > s.txt"})], "tool_use"),
              msg([tool("edit_file", {"filePath": "s.txt", "oldString": "orig",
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
def bash_timeout_kills_group():
    r = Run([msg([tool("bash", {"command": "sleep 30 & sleep 30", "timeout": 1})],
                 "tool_use"), msg([text("ok")])])
    res = r.results(1)[0]
    check("timed out" in res["content"], "timeout reported", r)
    check(r.elapsed < 10, "did not wait for sleep", r)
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
def pause_turn_resends():
    r = Run([msg([text("part one")], "pause_turn"), msg([text("part two")])])
    check(len(r.requests) == 2, "resent", r)
    check(r.requests[1][1]["messages"][-1]["role"] == "assistant", "ends with assistant", r)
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
    r = Run([{"delay": 8, **msg([text("late")])}],
            env={"CODEOSX_TIMEOUT": "5", "CODEOSX_MAX_RETRIES": "0"}, timeout=30)
    check(r.code != 0 and r.elapsed < 8, "idle timeout (%.1fs)" % r.elapsed, r)
    r.cleanup()


@test
def iteration_limit():
    loop = [msg([tool("bash", {"command": "true"}, "t%d" % i)], "tool_use") for i in range(5)]
    r = Run(loop, env={"CODEOSX_MAX_ITERATIONS": "3"})
    check(len(r.requests) == 3 and r.code != 0, "stops at limit", r)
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
                    msg([tool("read_file", {"filePath": "c.txt"})], "tool_use"),
                    msg([text("read it")]),
                    msg([tool("edit_file", {"filePath": "c.txt", "oldString": "orig",
                                            "newString": "new"})], "tool_use"),
                    msg([text("ok")])], prompt=None, stdin=lines)
    r = session(b"first\nsecond\n")
    check(not r.results(4)[0].get("is_error"), "same conversation: edit allowed", r)
    r.cleanup()
    r = session(b"first\n/clear\nsecond\n")
    check("Conversation cleared" in r.out, "cleared", r)
    check(len(r.requests[3][1]["messages"]) == 1, "new conversation starts empty", r)
    res = r.results(4)[0]
    check(res.get("is_error") and "not been read" in res["content"],
          "after /clear the file must be read again", r)
    r.cleanup()


# --------------------------------------------------------------------------
# Interactive (pseudo-terminal) tests
# --------------------------------------------------------------------------

def run_pty(script, answers, prompt="hi", args=(), env_extra=None, key=None):
    """Run under a pty; send each answer when the approval prompt appears,
    and key when the API key prompt appears."""
    import pty
    import select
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
    os.close(slave)
    out = b""
    answers = list(answers)
    answered = 0
    deadline = time.time() + 20
    while time.time() < deadline:
        r, _, _ = select.select([master], [], [], 0.2)
        if r:
            try:
                data = os.read(master, 65536)
            except OSError:
                break
            if not data:
                break
            out += data
            if key is not None and b"Enter to quit): " in out:
                os.write(master, key.encode() + b"\n")
                key = None
            # Answer each new "Allow? ..." prompt once.
            if answers and out.count(b"Allow?") > answered \
                    and out.rstrip().endswith(b"session"):
                os.write(master, answers.pop(0).encode() + b"\n")
                answered += 1
        elif p.poll() is not None:
            break
    p.wait(timeout=10)
    os.close(master)
    mock.close()
    return p.returncode, out.decode("utf-8", "replace"), d, mock.requests


@test
def pty_approval_shows_full_command_and_runs_on_yes():
    long_cmd = "echo " + "A" * 150 + " && touch approved"
    code, out, d, reqs = run_pty([msg([tool("bash", {"command": long_cmd})], "tool_use"),
                                  msg([text("ok")])], ["y"])
    check(long_cmd in out.replace("\r\n", "\n").replace("$ ", ""), "full command shown:\n" + out)
    check(os.path.exists(os.path.join(d, "approved")), "ran after yes:\n" + out)
    shutil.rmtree(d, ignore_errors=True)


@test
def pty_approval_no_does_not_run_and_escapes_control_chars():
    cmd = "touch denied # \x1b[2K\x1b[1Ahidden"
    code, out, d, reqs = run_pty([msg([tool("bash", {"command": cmd})], "tool_use"),
                                  msg([text("ok")])], ["n"])
    check(not os.path.exists(os.path.join(d, "denied")), "not run after no:\n" + out)
    check("\x1b[2K" not in out and "^[[2K" in out, "ESC shown as ^[:\n" + repr(out))
    check(len(reqs) == 1, "stopped after denial")
    shutil.rmtree(d, ignore_errors=True)


def run_pty_keys(script, keys, env_extra):
    """Run under a pty; keys is a list of (marker, bytes): send the bytes
    once the marker has appeared in the output (in order)."""
    import pty
    import select
    mock = Mock(script)
    d = tempfile.mkdtemp(prefix="codeosx-pty-")
    env = dict(os.environ, ANTHROPIC_API_KEY="sk-test-0123456789",
               CODEOSX_USE_HTTPS="0", CODEOSX_API_HOST="127.0.0.1",
               CODEOSX_API_PORT=str(mock.port), LC_ALL=None, LC_CTYPE=None, LANG=None)
    env.update(env_extra)
    env = {k: v for k, v in env.items() if v is not None}
    master, slave = pty.openpty()
    p = subprocess.Popen([BINARY, "-p", "hi"], cwd=d, env=env,
                         stdin=slave, stdout=slave, stderr=slave, close_fds=True)
    os.close(slave)
    out = b""
    keys = list(keys)
    deadline = time.time() + 20
    while time.time() < deadline:
        r, _, _ = select.select([master], [], [], 0.2)
        if r:
            try:
                data = os.read(master, 65536)
            except OSError:
                break
            if not data:
                break
            out += data
            if keys and keys[0][0] in out:
                os.write(master, keys.pop(0)[1])
        elif p.poll() is not None:
            break
    p.wait(timeout=10)
    os.close(master)
    mock.close()
    shutil.rmtree(d, ignore_errors=True)
    return out.decode("utf-8", "replace"), mock.requests


ASK = {"questions": [{"question": "Which \x1b[2Kone?", "header": "Pick",
                      "multiSelect": False,
                      "options": [{"label": "Alpha", "description": "first"},
                                  {"label": "Beta", "description": "second"}]}]}


def ask_user_session(env):
    script = [msg([tool("ask_user", ASK)], "tool_use"), msg([text("ok")])]
    keys = [(b"Esc: Cancel", b"\r"), (b"Review Your Answers", b"\r")]
    out, reqs = run_pty_keys(script, keys, env)
    check(len(reqs) == 2, "answered:\n" + out)
    res = [b for b in reqs[1][1]["messages"][-1]["content"] if b["type"] == "tool_result"]
    check("-> Alpha" in res[0]["content"], "first option chosen:\n" + repr(res))
    check("\x1b[2K" not in out.replace("\r\x1b[2K", "") and "^[[2K" in out,
          "model text printed safely:\n" + repr(out))
    return out


@test
def pty_ask_user_ascii_without_color():
    for env in ({"TERM": "xterm", "NO_COLOR": "1", "LANG": "C"},
                {"TERM": "dumb", "NO_COLOR": None, "LANG": "en_US.UTF-8"}):
        out = ask_user_session(env)
        check("\x1b[1m" not in out and "\x1b[0m" not in out, "no colour:\n" + repr(out))
        check(all(ord(c) < 128 for c in out), "ASCII only:\n" + repr(out))
        check("> " in out and "Up/Down: Navigate" in out, "ASCII glyphs:\n" + repr(out))


@test
def pty_ask_user_unicode_with_color():
    out = ask_user_session({"TERM": "xterm", "NO_COLOR": None, "LC_CTYPE": "en_US.UTF-8"})
    check("\x1b[1m" in out, "colour on:\n" + repr(out))
    check("\u276f" in out and "\u2191\u2193" in out, "Unicode glyphs:\n" + repr(out))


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
    code, out, wd, reqs = run_pty([msg([text("ok")])], [],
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
    code, out, wd2, reqs = run_pty([msg([text("ok")])], [],
                                   env_extra={"ANTHROPIC_API_KEY": None,
                                              "CODEOSX_KEY_FILE": p})
    check("API key (input hidden" not in out, "not asked again")
    check(reqs and reqs[0][0].get("x-api-key") == secret, "saved key used")
    # --logout removes it.
    e = dict(os.environ, CODEOSX_KEY_FILE=p)
    lo = subprocess.run([BINARY, "--logout"], env=e, stdout=subprocess.PIPE)
    check(lo.returncode == 0 and not os.path.exists(p), "--logout removes the key")
    shutil.rmtree(d)
    shutil.rmtree(wd, ignore_errors=True)
    shutil.rmtree(wd2, ignore_errors=True)


@test
def pty_keychain_round_trip_on_macos():
    """Real macOS Keychain; runs only with CODEOSX_TEST_KEYCHAIN=1 (CI)."""
    if os.environ.get("CODEOSX_TEST_KEYCHAIN") != "1":
        return
    secret = "sk-keychain-test-0123456789"
    env = {"ANTHROPIC_API_KEY": None, "CODEOSX_KEY_FILE": None}
    subprocess.run([BINARY, "--logout"], stdout=subprocess.PIPE)
    code, out, wd, reqs = run_pty([msg([text("ok")])], [], env_extra=env, key=secret)
    check("macOS Keychain" in out, "Keychain is the store: " + out)
    check(reqs and reqs[0][0].get("x-api-key") == secret, "typed key used: " + out)
    code, out, wd2, reqs = run_pty([msg([text("ok")])], [], env_extra=env)
    check("API key (input hidden" not in out, "not asked again: " + out)
    check(reqs and reqs[0][0].get("x-api-key") == secret, "key read back from Keychain")
    lo = subprocess.run([BINARY, "--logout"], stdout=subprocess.PIPE)
    check(b"Removed" in lo.stdout, "--logout removes it")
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

