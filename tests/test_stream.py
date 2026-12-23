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
import re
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
    STREAM_TESTS.append(e2e.and_valid(fn))
    return fn


def sse(step, **opt):
    s = dict(step)
    s["sse"] = opt
    return s


UNI = "naïve café ✓ 日本語 😀 \"quotes\" \\backslash\\ \t tab\nnew line </script>  "


def rich(n):
    """Every kind of block; n: how often the long values repeat."""
    return [
        {"type": "thinking", "thinking": "Let me think.\n" + UNI * min(n, 3),
         "signature": "EqQBCkgIARABGAIiQL" + "x9Zk/+=" * (3 * n)},
        {"type": "redacted_thinking", "data": "EmwKAhgBEgy3va3pzix/LafPsn4aDFIT" * min(n, 4)},
        text("First paragraph with **bold** and `code`.\n\n" + UNI + "\n"),
        tool("nope_a", {"path": "a/b.txt", "content": UNI * n, "n": 3, "f": 1.5,
                        "nested": {"list": [1, "two", None, True, {"k": "v"}]}}, "toolu_A"),
        text("Between tools."),
        tool("nope_b", {}, "toolu_B"),
        tool("nope_c", {"q": "x" * (150 * n), "esc": "\\u0041 \\n"}, "toolu_C"),
    ]


RICH = rich(20)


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
    """However the stream is cut up, the history equals the one from a whole
    response. The finest cuts (a network write per byte or two) get a short
    message with the same blocks: a long one takes the mock over 30 s."""
    script = lambda s: [s, msg([text("ok")])]
    configs = [(1, dict(delta=1, json_delta=1, chunk=1, split=1)),
               (1, dict(delta=2, json_delta=3, chunk=3, split=5, crlf=True)),
               (20, dict(delta=1, json_delta=1, chunk=64, split=4096, crlf=True)),
               (20, dict(delta=16, json_delta=10, chunk=13, split=7, ping_every=2, comments=True)),
               (20, dict(delta=64, json_delta=64, chunked=False, split=4096)),
               (20, dict(delta=500, json_delta=1000, chunk=4096, split=1))]
    refs = {}
    for n in (1, 20):
        base = run(script(msg(rich(n), "tool_use")), env={"CODEOSX_STREAM": "0"})
        check(len(base.requests) == 2, "buffered run made 2 requests", base)
        refs[n] = assistant_raw(base)
        check(json.loads(refs[n])["content"] == rich(n), "buffered history equals the response",
              base)
        base.cleanup()
    for i, (n, c) in enumerate(configs):
        c["seed"] = i
        r = run(script(sse(msg(rich(n), "tool_use"), **c)), timeout=120)     # (an old Mac, busy)
        check(len(r.requests) == 2, "config %r: 2 requests" % c, r)
        got = assistant_raw(r)
        check(got == refs[n], "config %r: history bytes differ\n%r\n%r"
              % (c, got[:300], refs[n][:300]), r)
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
    r = run([sse(msg([tool("write", {"filePath": "big.txt", "content": content})],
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
    out = b""
    sent = False
    t_sig = None
    deadline = time.time() + 20
    while time.time() < deadline:
        data = e2e.pty_read(p, master)
        if data == b"":
            break
        out += data or b""
        if not sent and out.count(b"word") >= 20:
            p.send_signal(signal.SIGINT)
            t_sig = time.time()
            sent = True
    p.wait(timeout=10)
    os.close(slave)
    os.close(master)
    mock.close()
    txt = out.decode("utf-8", "replace")
    check(sent, "signal sent:\n" + txt)
    check(time.time() - t_sig < 5, "exited promptly after Ctrl-C")
    check("nterrupted" in txt, "interruption reported:\n" + txt[-400:])
    check(not os.path.exists(os.path.join(d, "ran")), "tool from cut stream never ran")
    check(len(mock.requests) == 1, "no retry after Ctrl-C")


def came(events):
    """What of a reply cut after these events can stay in the conversation."""
    blocks = []
    whole = True
    for name, d in events:
        if name == "content_block_start":
            blocks.append(dict(d["content_block"]))
            js = ""
            whole = False
        elif name == "content_block_delta":
            for k in ("text", "thinking", "signature"):
                if k in d["delta"]:
                    blocks[-1][k] += d["delta"][k]
            js += d["delta"].get("partial_json", "")
        elif name == "content_block_stop":
            whole = True
            if blocks[-1]["type"] == "tool_use":
                blocks[-1]["input"] = json.loads(js)
    if not whole and blocks[-1]["type"] != "text":
        blocks.pop()
    while blocks and (blocks[-1]["type"] == "thinking" or blocks[-1].get("text") == ""):
        blocks.pop()
    return blocks


@stest
def pty_esc_at_any_point_of_a_reply():
    """The text so far stays, with finished thinking before it and finished
    calls (not run); half a call or half a thought is dropped. One session, so
    each request also shows that the ones before left a valid conversation."""
    reply = [e2e.THINK, text("Now this and that."), tool("bash", {"command": "touch ran"}, "%s"), tool("bash", {"command": "touch ran"}, "%s")]
    opt = dict(delta=9, delta_min=9, json_delta=9, seed=1)
    points = range(len(sse_mock.message_events({"content": reply}, opt)) + 1)
    script = []
    want = []
    keys = [(e2e.PROMPT, b"m0\r")]
    for k in points:
        m = json.loads(json.dumps(msg(reply, "tool_use")))
        for i in (2, 3):
            m["json"]["content"][i]["id"] = "t%d_%d" % (k, i)
        want.append(came(sse_mock.message_events(m["json"], opt)[:k]))
        script.append(sse(m, stall_at=k, stall=20, **opt) if k < points[-1] else msg([text("Fine.")]))
        if k < points[-1]:
            keys += [(b"* ", sse_mock.stalled(k + 1, b"\x1b")), (b"interrupted", b"m%d\r" % (k + 1))]
    out, reqs = e2e.run_pty_keys(script, keys + [(b"Fine.", b"/quit\r")], e2e.ui_env(), args=(), size=(40, 80),
                                 ctty=True, limit=150)
    plain = e2e.last_states(out, (40, 80))
    check(len(reqs) == len(points), "%d requests, not %d:\n%s" % (len(points), len(reqs), plain[-1500:]))
    expect = [{"role": "user", "content": [text("m0")]}]
    for k in points[:-1]:
        if want[k]:
            expect.append({"role": "assistant", "content": want[k]})
            expect.append({"role": "user", "content": [
                {"type": "tool_result", "tool_use_id": b["id"], "content": e2e.NOT_RUN, "is_error": True}
                for b in want[k] if b["type"] == "tool_use"]})
        expect[-1]["content"] += [text(e2e.STOPPED), text("m%d" % (k + 1))]
        check(reqs[k + 1][1]["messages"] == expect, "stopped before event %d:\n%s\nnot\n%s" % (
            k, json.dumps(reqs[k + 1][1]["messages"][-3:]), json.dumps(expect[-3:])))
    check(plain.count("[interrupted]") == len(points) - 1 and "Bash" not in plain, "no call shown:\n" + plain[-1500:])


@stest
def pty_esc_while_compacting():
    """The summary is dropped, and the conversation is what it was. The next
    message does not start it again at once; one that is finished sets that back."""
    first = msg([e2e.COMPACT, text("Never seen.")])
    again = msg([e2e.COMPACT, text("Short now.")])
    keys = [(e2e.PROMPT, b"one\r"), (b"First.", b"two\r"), (b"Compacting", e2e.later(b"\x1b")), (b"interrupted", b"three\r"),
            (b"Short now.", b"four\r"), (b"Last.", b"/quit\r")]
    out, reqs = e2e.run_pty_keys([msg([text("First.")]), sse(first, stall_at=2, stall=20), again, msg([text("Last.")])],
                                 keys, e2e.ui_env(), args=(), size=(40, 80), ctty=True)
    plain = e2e.last_states(out, (40, 80))
    check(len(reqs) == 4, "four requests, not %d:\n%s" % (len(reqs), plain))
    sent = [r[1]["messages"] for r in reqs]
    check(sent[2] == sent[1][:-1] + [{"role": "user", "content": [text("two"), text(e2e.STOPPED), text("three")]}],
          "all of it: %r" % sent[2])
    check([e2e.compact_edit(r[1])["trigger"]["value"] for r in reqs] == [500000, 500000, 600000, 500000], "when: %r" % [
        e2e.compact_edit(r[1]) for r in reqs])
    check(sent[3][0]["content"][0] == e2e.COMPACT and len(sent[3]) == 2, "then from the summary: %r" % sent[3])
    check("Never seen." not in plain and "Summary:" not in plain, "screen:\n" + plain)


@stest
def pty_esc_while_compacting_near_the_window():
    """The next summary is put off to 900,000 tokens at most."""
    first = msg([e2e.COMPACT, text("Never seen.")])
    keys = [(e2e.PROMPT, b"one\r"), (b"Compacting", e2e.later(b"\x1b")), (b"interrupted", b"two\r"), (b"Fine.", b"/quit\r")]
    out, reqs = e2e.run_pty_keys([sse(first, stall_at=2, stall=20), msg([text("Fine.")])], keys,
                                 e2e.ui_env(CODEOSX_COMPACT_AT="850000"), args=(), size=(40, 80), ctty=True)
    check([e2e.compact_edit(r[1])["trigger"]["value"] for r in reqs] == [850000, 900000], "when: %r" % [
        e2e.compact_edit(r[1]) for r in reqs])


def three_calls():
    return [tool("bash", {"command": "echo out%d" % i}, "toolu_%d" % i) for i in (1, 2, 3)]


@stest
def calls_are_shown_once_when_they_run():
    """While the model writes its calls there is only the spinner's phrase: no
    call, no other label, no seconds. Then each is shown once, with its output, in
    the order they end (which is any, here)."""
    m = msg([text("Three things.")] + three_calls(), "tool_use")
    opt = {"seed": 7, "stall": 2.3}
    ev = [e[0] for e in sse_mock.message_events(m["json"], opt)]
    opt["stall_at"] = [i for i, e in enumerate(ev) if e == "content_block_start"][3] + 2
    out, reqs = e2e.run_pty_keys([sse(m, **opt), msg([text("All done.")])], [], e2e.ui_env())
    plain = e2e.last_states(out)
    waiting = re.sub(r"\x1b\[0?m", "", out.split("Three things.")[1].split("Bash")[0])
    frames = re.findall(r"\r(\* [A-Z][^\r\x1b]*)", waiting)
    check(len(frames) >= 10 and all(re.match(r"\* [A-Z][A-Za-z ]+ [-|/\\]$", f) for f in frames),
          "waiting, two calls written, phrase only:\n" + repr(frames))
    shown = plain.split("Three things.\n\n")[1].split("\n\nAll done.")[0].split("\n\n")
    shown = [re.sub(r"  \d+\.\ds\n", "\n", s) for s in shown]     # (a slow computer: over a second)
    check(sorted(shown) == ["\u2022 Bash echo out%d\n  | out%d" % (i, i) for i in (1, 2, 3)], "once each:\n" + plain)
    check(plain.count("Bash") == 3, "nothing twice:\n" + plain)


@stest
def calls_of_a_broken_reply_are_not_shown():
    """The connection drops after two whole calls: they do not run and are not
    shown. With no text shown the request is sent again."""
    whole = msg(three_calls(), "tool_use")
    texted = msg([text("First.")] + three_calls(), "tool_use")
    for m, tries in ((texted, 1), (whole, 2)):
        ev = [e[0] for e in sse_mock.message_events(m["json"], {"seed": 7})]
        end = [i for i, e in enumerate(ev) if e == "content_block_stop"][-1]
        out, reqs = e2e.run_pty_keys([sse(m, seed=7, cut_at=end), whole, msg([text("All done.")])],
                                     [], e2e.ui_env())
        plain = e2e.last_states(out)
        if tries == 1:
            check("First.\n\nError: " in plain and "nothing was" in plain, "one blank line:\n" + plain)
            check("Bash" not in out and len(reqs) == 1, "not shown, not sent again:\n" + plain)
        else:
            check("Bash" not in plain.split("Retrying")[0] and len(re.findall(r"Bash echo out1(  [\d.]+s)?\n", plain)) == 1
                  and plain.count("Bash") == 3 and len(reqs) == 3, "sent again, shown once:\n" + plain)


@stest
def an_error_after_calls_has_one_blank_line_above():
    """Also when text came between the calls, and after a retry."""
    fail = {"status": 500, "json": {"type": "error", "error": {"type": "api_error", "message": "boom"}}}
    a, b, c = three_calls()
    ev = lambda m, name, k: [i for i, e in enumerate(sse_mock.message_events(m["json"], {"seed": 7}))
                             if e[0] == name][k]
    m = msg([a, text("Some words."), b, c], "tool_use")
    out, reqs = e2e.run_pty_keys([sse(m, seed=7, cut_at=ev(m, "content_block_stop", 2))], [], e2e.ui_env())
    plain = e2e.last_states(out)
    check("Some words.\n\nError: " in plain and "Bash" not in out, "one blank line:\n" + plain)
    m = msg([a, b], "tool_use")
    out, reqs = e2e.run_pty_keys([sse(m, seed=7, error_at=ev(m, "content_block_stop", 1) + 1), fail],
                                 [], e2e.ui_env(CODEOSX_MAX_RETRIES="1"))
    plain = e2e.last_states(out)
    check(re.search(r"overloaded_error[^\u2022]*Retrying in \d+s \(attempt 2 of 2\)\.\.\.\n\nError: ", plain)
          and "Bash" not in out and len(reqs) == 2, "after a retry:\n" + plain)


@stest
def the_prompt_stays_below_a_long_reply():
    """Lines that scroll by, a message of several rows sent meanwhile, a small
    window: every row of the reply is there once, whole, and nothing of the
    spinner or the prompt is left between them."""
    rows = ["line %d %s" % (i, "x" * (i * 7 % 40)) for i in range(60)]
    prose = " ".join("word%d" % i for i in range(60))
    for size, color in (((24, 60), None), ((7, 30), "1"), ((4, 40), None)):
        m = msg([text(prose + "\n\n```\n" + "\n".join(rows) + "\n```\n\nEnd.")])
        keys = [(e2e.PROMPT, b"go\r"), (b"line 5", b"a message that is longer than one row of the window is\r"),
                (b"line 20", b"half"), (b"line 40", b" typed"), (b"Bye.", e2e.later(b"\x15/quit\r"))]
        out, reqs = e2e.run_pty_keys([sse(m, delta=40, delta_min=9, delay=0.01), msg([text("Bye.")])], keys,
                                     e2e.ui_env(NO_COLOR=color), args=(), size=size, ctty=True)
        plain = e2e.last_states(out, size)
        reply, rest = plain.split("> go\n\n")[1].split("\n\n> a message that")
        got = re.sub(r"[\s*]|```", "", reply)
        check(got == re.sub(r"\s", "", prose + "".join(rows) + "End."), "%r: the reply:\n%s" % (size, plain))
        lines = reply.split("\n\n")[0].split("\n")
        check(len(lines) > 7 and all(len(l) + 1 + len(n.split()[0]) > size[1] - 2 for l, n in zip(lines, lines[1:])),
              "%r: rows as full as they can be:\n%s" % (size, "\n".join(lines)))
        check(len(reqs) == 2 and re.search(r"window[\s]*is\n\n(\* )?Bye\.\n\n> /quit\n*$", rest)
              and max(len(l) for l in reply.split("\n")) <= size[1], "%r: the end:\n%s" % (size, plain))
        check(out.count(" half") > 5 or size[0] < 6, "%r: the text typed was below it" % (size,))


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
