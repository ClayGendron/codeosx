#!/usr/bin/env python3
"""
Streaming (SSE) tests for codeosx.

  python3 tests/test_stream.py [build/codeosx] [-k name]

1. Re-runs the whole tests/e2e.py suite with every 200 response converted
   to an event stream (random delta sizes, chunk sizes, send() splits, CRLF,
   pings, comments).
2. Stream-specific tests: byte-exact reconstruction against the
   non-streaming client, mid-stream errors, truncation, keep-alive pings.
"""

import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import sse_mock  # noqa: E402
import e2e  # noqa: E402
from e2e import Run, check, msg, text, tool  # noqa: E402

sse_mock.install()

STREAM_TESTS = []


def stest(fn):
    STREAM_TESTS.append(fn)
    return fn


def sse(step, **opt):
    s = dict(step)
    s["sse"] = opt
    return s


UNI = "naïve café ✓ 日本語 😀 \"quotes\" \\backslash\\ \t tab\nnew line </script>  "

RICH = [
    {"type": "thinking", "thinking": "Let me think.\n" + UNI * 3,
     "signature": "EqQBCkgIARABGAIiQL" + "x9Zk/+=" * 60},
    {"type": "redacted_thinking", "data": "EmwKAhgBEgy3va3pzix/LafPsn4aDFIT" * 4},
    text("First paragraph with **bold** and `code`.\n\n" + UNI + "\n"),
    tool("nope_a", {"path": "a/b.txt", "content": UNI * 20, "n": 3, "f": 1.5,
                    "nested": {"list": [1, "two", None, True, {"k": "v"}]}}, "toolu_A"),
    text("Between tools."),
    tool("nope_b", {}, "toolu_B"),
    tool("nope_c", {"q": "x" * 3000, "esc": "\\u0041 \\n"}, "toolu_C"),
]


def assistant_raw(run, i=1):
    """Raw bytes of the assistant message as the client re-sent it."""
    body = run.mock_raw[i]
    start = body.index(b'{"role":"assistant"')
    depth = 0
    instr = False
    esc = False
    for j in range(start, len(body)):
        c = body[j:j + 1]
        if instr:
            if esc:
                esc = False
            elif c == b"\\":
                esc = True
            elif c == b'"':
                instr = False
        elif c == b'"':
            instr = True
        elif c == b"{":
            depth += 1
        elif c == b"}":
            depth -= 1
            if depth == 0:
                return body[start:j + 1]
    raise AssertionError("no assistant message")


# Run keeps only .requests; capture the raw bodies by wrapping Mock.close.
_orig_close = sse_mock.SSEMock.close


def _close(self):
    _LAST[0] = self
    _orig_close(self)


sse_mock.SSEMock.close = _close
_LAST = [None]


def run(script, **kw):
    r = Run(script, **kw)
    r.mock_raw = _LAST[0].raw_requests
    r.times = _LAST[0].times
    return r


@stest
def reconstruct_byte_exact_vs_buffered():
    script = lambda s: [s, msg([text("ok")])]
    base = run(script(msg(RICH, "tool_use")), env={"CODEOSX_STREAM": "0"})
    check(len(base.requests) == 2, "buffered run made 2 requests", base)
    ref = assistant_raw(base)
    check(json.loads(ref)["content"] == RICH, "buffered history equals the response", base)
    base.cleanup()
    configs = [dict(delta=1, json_delta=1, chunk=1, split=1),
               dict(delta=2, json_delta=3, chunk=3, split=5, crlf=True),
               dict(delta=16, json_delta=10, chunk=13, split=7, ping_every=2, comments=True),
               dict(delta=64, json_delta=64, chunked=False, split=4096),
               dict(delta=500, json_delta=1000, chunk=4096, split=1)]
    for i, c in enumerate(configs):
        c["seed"] = i
        r = run(script(sse(msg(RICH, "tool_use"), **c)))
        check(len(r.requests) == 2, "config %r: 2 requests" % c, r)
        got = assistant_raw(r)
        check(got == ref, "config %r: history bytes differ\n%r\n%r" % (c, got[:300], ref[:300]), r)
        check("First paragraph" in r.out and "Between tools." in r.out, "text shown", r)
        r.cleanup()


@stest
def large_text_200k():
    big = ("The quick brown fox jumps over the lazy dog. " * 40 + "\n\n") * 110
    r = run([sse(msg([text(big)]), delta=16, chunk=4096, split=4096)])
    check(r.code == 0, "exit 0", r)
    check(r.out.count("lazy dog") == big.count("lazy dog"), "all text printed", r)
    r.cleanup()


@stest
def large_tool_input_200k():
    content = "line of file content é\n" * 8000
    r = run([sse(msg([tool("write_file", {"filePath": "big.txt", "content": content})],
                     "tool_use"), json_delta=40),
             msg([text("ok")])])
    check(r.code == 0, "exit 0", r)
    with open(r.path("big.txt"), encoding="utf-8") as f:
        check(f.read() == content, "file written byte-exact", r)
    r.cleanup()


@stest
def error_event_before_text_is_retried():
    r = run([sse(msg([text("never")]), error_at=1, delta=4),
             sse(msg([text("second try")]))])
    check(r.code == 0 and "second try" in r.out, "recovered", r)
    check("never" not in r.out, "first attempt not shown", r)
    check(len(r.requests) == 2, "retried once", r)
    check("overloaded_error" in r.err, "retry reason shown", r)
    r.cleanup()


@stest
def error_event_after_text_is_surfaced():
    s = msg([text("partial answer that is long enough"),
             tool("bash", {"command": "touch ran"})], "tool_use")
    r = run([sse(s, error_at=4, delta=4), msg([text("unused")])])
    check(r.code != 0, "fails", r)
    check(len(r.requests) == 1, "no retry after output", r)
    check("partial" in r.out, "partial text was shown", r)
    check("overloaded_error" in r.err and "nothing was run" in r.err, "error surfaced", r)
    check(not os.path.exists(r.path("ran")), "no tool ran", r)
    r.cleanup()


@stest
def non_retryable_error_event():
    r = run([sse(msg([text("x")]), error_at=1, error_type="invalid_request_error"),
             msg([text("unused")])])
    check(r.code != 0 and len(r.requests) == 1, "not retried", r)
    r.cleanup()


@stest
def truncated_before_text_is_retried():
    r = run([sse(msg([text("lost")]), cut_at=2), sse(msg([text("complete")]))])
    check(r.code == 0 and "complete" in r.out and len(r.requests) == 2, "retried", r)
    r.cleanup()


@stest
def truncated_after_text_is_surfaced():
    s = msg([text("abcdefghijklmnopqrstuvwxyz " * 4), tool("bash", {"command": "touch ran"})],
            "tool_use")
    r = run([sse(s, cut_at=8, delta=8), msg([text("unused")])])
    check(r.code != 0 and len(r.requests) == 1, "not retried", r)
    check("cut off after partial output" in r.err, "truncation reported", r)
    check(not os.path.exists(r.path("ran")), "tool never runs from a cut stream", r)
    r.cleanup()


@stest
def truncated_tool_json_at_max_tokens_not_run():
    s = msg([tool("bash", {"command": "touch ran"})], "max_tokens")
    r = run([sse(s, json_cut=5), msg([text("ok")])])
    check(not os.path.exists(r.path("ran")), "not run", r)
    res = r.results(1)
    check(res and res[0].get("is_error"), "error tool_result sent instead", r)
    asst = r.requests[1][1]["messages"][1]["content"][0]
    check(asst["input"] == {}, "unparseable input replaced by {} in history", r)
    r.cleanup()


@stest
def truncated_tool_json_without_max_tokens_not_run():
    s = msg([tool("bash", {"command": "touch ran"})], "tool_use")
    r = run([sse(s, json_cut=3), msg([text("ok")])])
    check(not os.path.exists(r.path("ran")), "not run", r)
    r.cleanup()


@stest
def pings_keep_slow_stream_alive():
    # 12 s with no content, only a ping each second; idle timeout 5 s.
    s = sse(msg([text("before pings "), text("after pings")]), delta=50,
            stall_at=4, stall=12, stall_ping=True)
    r = run([s], env={"CODEOSX_TIMEOUT": "5", "CODEOSX_MAX_RETRIES": "0"}, timeout=60)
    check(r.code == 0 and "after pings" in r.out and r.elapsed > 11, "completed", r)
    r.cleanup()


@stest
def stall_mid_stream_times_out():
    s = sse(msg([text("before stall"), text("after")]), delta=50, stall_at=4, stall=9)
    r = run([s], env={"CODEOSX_TIMEOUT": "5", "CODEOSX_MAX_RETRIES": "0"}, timeout=60)
    check(r.code != 0 and "before stall" in r.out, "timed out after partial output", r)
    check("timed out" in r.err and r.elapsed < 8, "timeout reported", r)
    r.cleanup()


@stest
def ctrl_c_mid_stream():
    import pty
    import select
    import signal
    s = sse(msg([text("word " * 400), tool("bash", {"command": "touch ran"})], "tool_use"),
            delta=5, delta_min=5, delay=0.02)
    mock = sse_mock.SSEMock([s, msg([text("unused")])])
    d = __import__("tempfile").mkdtemp(prefix="codeosx-sig-")
    env = dict(os.environ, ANTHROPIC_API_KEY="sk-test-0123456789", CODEOSX_USE_HTTPS="0",
               CODEOSX_API_HOST="127.0.0.1", CODEOSX_API_PORT=str(mock.port),
               TERM="xterm", CODEOSX_MAX_RETRIES="0")
    env.pop("NO_COLOR", None)
    master, slave = pty.openpty()
    p = __import__("subprocess").Popen([e2e.BINARY, "-p", "hi", "--yes"], cwd=d, env=env,
                                       stdin=slave, stdout=slave, stderr=slave)
    os.close(slave)
    out = b""
    sent = False
    t_sig = None
    deadline = time.time() + 20
    while time.time() < deadline:
        r, _, _ = select.select([master], [], [], 0.1)
        if r:
            try:
                data = os.read(master, 65536)
            except OSError:
                break
            if not data:
                break
            out += data
        if not sent and out.count(b"word") >= 20:
            p.send_signal(signal.SIGINT)
            t_sig = time.time()
            sent = True
        if p.poll() is not None and not r:
            break
    p.wait(timeout=10)
    os.close(master)
    mock.close()
    txt = out.decode("utf-8", "replace")
    check(sent, "signal sent:\n" + txt)
    check(time.time() - t_sig < 5, "exited promptly after Ctrl-C")
    check("nterrupted" in txt, "interruption reported:\n" + txt[-400:])
    check(not os.path.exists(os.path.join(d, "ran")), "tool from cut stream never ran")
    check(len(mock.requests) == 1, "no retry after Ctrl-C")


def main():
    args = sys.argv[1:]
    only = None
    if "-k" in args:
        i = args.index("-k")
        only = args[i + 1]
        del args[i:i + 2]
    if args:
        e2e.BINARY = os.path.abspath(args[0])
    failed = ran = 0
    sse_mock.AUTO = True
    # The SSE mock serves one request per connection, so keep-alive tests
    # only run in the plain suite.
    over_sse = [t for t in e2e.TESTS if not t.__name__.startswith("keepalive")]
    suites = [("e2e-over-sse", over_sse), ("stream", STREAM_TESTS)]
    for label, tests in suites:
        for t in tests:
            if only and only not in t.__name__:
                continue
            ran += 1
            t0 = time.time()
            try:
                t()
                print("ok    %-14s %-44s %.1fs" % (label, t.__name__, time.time() - t0))
            except Exception as ex:
                failed += 1
                print("FAIL  %s %s\n%s" % (label, t.__name__, ex))
    print("\n%d/%d passed" % (ran - failed, ran))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
