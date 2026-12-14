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
import re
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
def tools_run_without_asking():
    r = Run([msg([tool("bash", {"command": "touch ran"})], "tool_use"),
             msg([text("ok")])], args=())
    check(os.path.exists(r.path("ran")), "command ran with no prompt and no --yes", r)
    check(len(r.requests) == 2, "result sent back", r)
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

def run_pty(script, prompt="hi", args=(), env_extra=None, key=None):
    """Run under a pty; send key when the API key prompt appears."""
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
            if key is not None and b"Key will be saved at" in out and out.endswith(b"API key: "):
                os.write(master, key.encode() + b"\n")
                key = None
        elif p.poll() is not None:
            break
    p.wait(timeout=10)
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


def run_pty_keys(script, keys, env_extra, args=("-p", "hi"), size=None, ctty=False,
                 settle=False):
    """Run under a pty; keys is a list of (marker, bytes): send the bytes
    (or call them: pty_resize) once the marker has appeared in the output
    since the last send. size: (rows, cols) of the terminal. ctty: the pty
    is the controlling terminal (Ctrl-C typed sends SIGINT). settle: after
    the marker, wait until the output has been quiet for 0.15 s (2 s at
    most), so a redraw in progress ends before the next key (slow machines,
    sanitizers); without it keys may arrive while CodeOSX is drawing."""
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
    if size is not None:
        import fcntl
        import struct
        import termios
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", size[0], size[1], 0, 0))
    p = subprocess.Popen([BINARY] + list(args), cwd=d, env=env,
                         stdin=slave, stdout=slave, stderr=slave, close_fds=True,
                         preexec_fn=_ctty if ctty else None)
    os.close(slave)
    out = b""
    pos = 0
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
            if keys and keys[0][0] in out[pos:]:
                k = keys.pop(0)[1]
                quiet_by = time.time() + 2
                while settle and time.time() < quiet_by:
                    if not select.select([master], [], [], 0.15)[0]:
                        break
                    try:
                        data = os.read(master, 65536)
                    except OSError:
                        data = b""
                    if not data:
                        break
                    out += data
                if callable(k):
                    k(p, master)
                else:
                    os.write(master, k)
                pos = len(out)
        elif p.poll() is not None:
            break
    p.wait(timeout=10)
    os.close(master)
    mock.close()
    shutil.rmtree(d, ignore_errors=True)
    return out.decode("utf-8", "replace"), mock.requests


@test
def effort_status_and_shell_commands():
    r = Run([msg([text("one")]), msg([text("two")])], prompt=None,
            stdin=b"/effort low\n/status\n!echo hi; exit 2\nfirst\n/effort 5\n"
                  b"/effort nope\nsecond\n")
    check(len(r.requests) == 2, "two messages", r)
    check(r.requests[0][1]["output_config"]["effort"] == "low", "low sent", r)
    check(r.requests[1][1]["output_config"]["effort"] == "max", "5 is max", r)
    first = json.dumps(r.requests[0][1]["messages"][-1]["content"])
    check("<user-shell-command>\\n$ echo hi; exit 2\\nhi\\n" in first
          and first.rstrip('"]}').endswith("first"), "shell output goes first: " + first)
    second = json.dumps(r.requests[1][1]["messages"][-1]["content"])
    check("user-shell-command" not in second, "only with the next message: " + second)
    check("Effort    low" in r.out and "Tokens    0 in" in r.out, "status", r)
    check("x Run echo hi; exit 2  exit 2" in r.out and "| hi" in r.out, "shown as a tool", r)
    check("costs more" in r.out and "Effort is one of" in r.out, "notes", r)
    r.cleanup()


@test
def pty_lines_typed_ahead_are_sent_one_by_one():
    """Two lines typed while a command runs: each Enter sends, and the
    second line, a !command, runs in its turn."""
    rule = "\u2014\u2014\u2014".encode()
    keys = [(rule, b"!sleep 1\r"), (b"Run sleep", b"one\r!echo two\r"),
            (b"| two", b"/quit\r")]
    out, reqs = run_pty_keys([msg([text("ok one")])], keys,
                             {"TERM": "xterm", "NO_COLOR": "1",
                              "LC_ALL": "en_US.UTF-8"}, args=())
    check(len(reqs) == 1, "one message:\n" + out)
    sent = json.dumps(reqs[0][1]["messages"][-1]["content"])
    check(sent.rstrip('"]}').endswith("one") and "echo two" not in sent, "just one: " + sent)
    check("ok one" in out and "| two" in out, "both handled:\n" + out)


@test
def pty_clear_pushes_screen_up_and_shows_banner():
    """/clear in a terminal: newlines push the screen into the scrollback,
    the cursor goes home, the banner is drawn again; nothing is erased."""
    rule = "\u2014\u2014\u2014".encode()
    keys = [(rule, b"hello\r"), (b"first answer", b"/clear\r"),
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
    check("Conversation cleared" not in out, "no note in a terminal")
    check("first answer\r\n\r\n/clear" not in out, "typed-ahead keys not echoed")


UI_ENV = {"TERM": "xterm", "NO_COLOR": "1", "LC_ALL": "en_US.UTF-8", "LINES": None,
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
    rule = "\u2014\u2014\u2014".encode()
    keys = [(rule, b"hello\r"), (b"first answer", b"/clear\r"),
            (b"Type /help for commands", b"draft"), (b"draft", b"\x0c"),
            (b"Type /help for commands", b"\x15/quit\r")]
    out, reqs = run_pty_keys([msg([text("first answer")])], keys, ui_env(), args=(),
                             size=(24, 80), settle=True)
    flat = out.replace("\r", "").replace("\x1b[?2004h", "").replace("\x1b[?2004l", "")
    clear = flat[flat.rfind("> /clear"):]
    # "> /clear", its newline, then 24 newlines: the blank line below it and the
    # 23 that leave the row after it at the top of the screen
    check(clear.startswith("> /clear" + "\n" * 25 + "\x1b[H   ___"),
          "/clear pushes its blank line up too:\n" + repr(clear[:120]))
    ctrl_l = flat[flat.find("draft"):]
    # the box erased (its row is below the blank line), 23 newlines: that row
    # tops the screen, and the blank line is the last one in the scrollback
    check(re.search(r"\x1b\[1A\x1b\[J\n{23}\x1b\[H   ___", ctrl_l) is not None,
          "Ctrl-L pushes the screen up:\n" + repr(ctrl_l[:200]))
    after = flat[flat.rfind("\x1b[H"):]
    check("Type /help for commands" in after and "> draft" in after,
          "Ctrl-L: banner, then the box with the draft:\n" + repr(after[:600]))


@test
def pty_resize_never_moves_above_the_box():
    """Narrower: on a terminal not known to re-wrap old lines, the box goes
    back up only as far as it was drawn (re-wrapped rows are not counted,
    or the output above it would be erased). Terminal.app 10.9+ re-wraps."""
    rule = "\u2014\u2014\u2014".encode()
    for env, up in ((ui_env(), "1"),
                    (ui_env(TERM_PROGRAM="Apple_Terminal", TERM_PROGRAM_VERSION="470"), "2")):
        keys = [(rule, b"short"), (b"short", pty_resize(24, 50)),
                (b"\x1b[?25h", b"\x15/quit\r")]
        out, reqs = run_pty_keys([], keys, env, args=(), size=(24, 80), settle=True)
        redraw = out[out.find("short") + 5:]
        redraw = redraw[redraw.find("\x1b[?25l"):]
        check(redraw.startswith("\x1b[?25l\r\x1b[%sA\x1b[J" % up),
              "%s: back up %s row(s):\n%r" % (env.get("TERM_PROGRAM"), up, redraw[:60]))
        check(redraw.count("\u2014") >= 100, "the box drawn again at 50 columns")


@test
def pty_edit_rewrites_the_row_and_leaves_the_rules():
    """A key that keeps the box's shape rewrites only the text row, in
    place (Terminal.app before OS X 10.9 lost the top rule when each key
    erased the box and drew it again); a new row redraws the box whole."""
    rule = "\u2014\u2014\u2014".encode()
    keys = [(rule, b"x"), (b"x", b"\x7f"), (b"\x1b[?25h", b"abc"), (b"c", b"\x7f"),
            (b"\x1b[?25h", b"\x0a"), (b"\x1b[?25h", b"\x03/quit\r")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(24, 80), settle=True)
    bs = out[out.find("abc"):]
    bs = bs[bs.find("\x1b[?25l"):]
    bs = bs[:bs.find("\x1b[?25h")]
    check("\x1b[J" not in bs and "\u2014" not in bs, "backspace leaves the rules:\n" + repr(bs))
    check(bs.startswith("\x1b[?25l\r") and "> ab\x1b[K" in bs, "the row in place:\n" + repr(bs))
    nl = out[out.find("> ab\x1b[K") + 8:]
    nl = nl[nl.find("\x1b[?25l"):]
    nl = nl[:nl.find("\x1b[?25h")]
    check("\x1b[J" in nl and nl.count("\u2014") >= 160, "a new row: the box drawn whole:\n" + repr(nl[:80]))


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
    check("There is no model 99 in the list." in r.out
          and "There is no model 0 in the list." in r.out, "numbers out of range", r)
    check(r.out.count("Not a model name") == 1, "a command is not a model name", r)
    check(r.out.count("Effort is one of") == 2, "effort: 9 and a command refused", r)
    check("Model     claude-" in Run([msg([text("x")])], prompt=None,
                                    stdin=b"/model\n/effort\n/status\n").out,
          "the model is unchanged")
    r.cleanup()


@test
def pty_ctrl_c_then_enter_at_the_picker_leaves_one_blank_line():
    rule = "\u2014\u2014\u2014".encode()
    keys = [(rule, b"/model\r"), (b"Enter keeps", b"\x03\r"), (rule, b"/quit\r")]
    out, reqs = run_pty_keys([], keys, ui_env(), args=(), size=(40, 80), ctty=True)
    tail = out[out.find("Enter keeps"):].replace("\x1b[?2004h", "").replace("\x1b[?2004l", "")
    check("^C\r\n\r\n\x1b[?25l" in tail, "one blank line, then the box:\n" + repr(tail[:120]))


@test
def one_line_answers_have_a_blank_line_above():
    r = Run([], prompt=None, stdin=b"/effort high\n/frob\n!\n/status\n")
    for line in ("Effort: high", "Unknown command. Type /help.", "Type a command after !",
                 "  Version   "):
        i = r.out.find(line)
        check(i > 2 and r.out[i - 2:i] == "\n\n" and r.out[i - 3] != "\n",
              "one blank line above %r" % line, r)
    r.cleanup()


@test
def piped_output_starts_without_a_blank_line():
    r = Run([msg([tool("bash", {"command": "echo hi"})], "tool_use"), msg([text("done")])])
    check(r.out[0] != "\n" and r.out.split("\n")[0].endswith("Run echo hi"),
          "no blank line first: %r" % r.out[:40], r)
    r.cleanup()


ASK = {"questions": [{"question": "Which \x1b[2Kone?", "header": "Pick",
                      "multiSelect": False,
                      "options": [{"label": "Alpha", "description": "first"},
                                  {"label": "Beta", "description": "second"}]}]}


def ask_user_session(env):
    script = [msg([tool("ask_user", ASK)], "tool_use"), msg([text("ok")])]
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

