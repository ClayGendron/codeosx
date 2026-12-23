#!/usr/bin/env python3
"""
SSE extension of the offline mock in tests/e2e.py.

A step (one scripted response) may carry an "sse" dict. The JSON message in
step["json"] is then turned into a Messages API event stream the way the API
streams it: message_start (empty content, stop_reason null), per block a
content_block_start with the empty shell (text "", thinking "" + signature
"", tool_use input {}), deltas (text_delta, thinking_delta, signature_delta,
input_json_delta with the JSON text cut at random places, first one empty),
content_block_stop, message_delta (stop_reason, usage), message_stop.

Options in step["sse"] (all optional):
  delta      max characters per text/thinking delta        (default 16)
  delta_min  min characters per text delta (= delta: fixed size) (default 1)
  json_delta max characters per partial_json delta         (default 10)
  seed       RNG seed for delta and split sizes
  delay      seconds to sleep after each event             (default 0)
  ping_every send a ping event every N events              (default 0)
  ping_wait  with delay: also send pings while waiting      (unused)
  crlf       use CRLF line endings                         (default False)
  comments   add ": keepalive" comment lines               (default False)
  chunked    True / False (False: no framing, close ends)  (default True)
  chunk      max transfer-encoding chunk size, random 1..n (default 4096)
  split      max bytes per send() call, random 1..n        (default 4096)
  error_at   replace event k (0-based) with an error event and stop
  error_type error type for error_at                       (overloaded_error)
  cut_at     close the connection before event k (truncated stream)
  head_delay seconds before the first event (after headers)
  stall_at   with stall: sleep `stall` seconds before event k
  stall_ping during the stall, send a ping every second
  json_cut   drop the last n characters of each tool input JSON

When AUTO is True, every 200 JSON step answering a request with
"stream": true is converted with default options (random seed per step),
so the whole tests/e2e.py suite can run over SSE.
"""

import json
import os
import random
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tests"))

import e2e  # noqa: E402

AUTO = False
AUTO_SEED = [1]


def pieces(s, rng, maxlen, minlen=1):
    out = []
    i = 0
    while i < len(s):
        n = rng.randint(minlen, max(minlen, maxlen))
        out.append(s[i:i + n])
        i += n
    return out


def message_events(msg, opt):
    """List of (event name, data dict) for a full message dict."""
    rng = random.Random(opt.get("seed", 0))
    dmax = opt.get("delta", 16)
    dmin = opt.get("delta_min", 1)
    jmax = opt.get("json_delta", 10)
    head = {k: v for k, v in msg.items() if k not in ("content", "stop_reason",
                                                       "stop_sequence", "stop_details",
                                                       "usage")}
    head["content"] = []
    head["stop_reason"] = None
    head["stop_sequence"] = None
    usage = dict(msg.get("usage", {}))
    out_tokens = usage.pop("output_tokens", 0)
    head["usage"] = dict(usage, output_tokens=1)
    ev = [("message_start", {"type": "message_start", "message": head})]
    for i, b in enumerate(msg["content"]):
        t = b.get("type")
        if t == "text":
            ev.append(("content_block_start", {"type": "content_block_start", "index": i,
                                               "content_block": {"type": "text", "text": ""}}))
            for p in pieces(b["text"], rng, dmax, dmin):
                ev.append(("content_block_delta", {"type": "content_block_delta", "index": i,
                                                   "delta": {"type": "text_delta", "text": p}}))
        elif t == "thinking":
            ev.append(("content_block_start", {"type": "content_block_start", "index": i,
                                               "content_block": {"type": "thinking",
                                                                 "thinking": "",
                                                                 "signature": ""}}))
            for p in pieces(b["thinking"], rng, dmax):
                ev.append(("content_block_delta", {"type": "content_block_delta", "index": i,
                                                   "delta": {"type": "thinking_delta",
                                                             "thinking": p}}))
            ev.append(("content_block_delta", {"type": "content_block_delta", "index": i,
                                               "delta": {"type": "signature_delta",
                                                         "signature": b["signature"]}}))
        elif t == "tool_use":
            ev.append(("content_block_start", {"type": "content_block_start", "index": i,
                                               "content_block": {"type": "tool_use",
                                                                 "id": b["id"],
                                                                 "name": b["name"],
                                                                 "input": {}}}))
            js = json.dumps(b["input"], ensure_ascii=False)
            if opt.get("json_cut"):
                js = js[:-opt["json_cut"]]      # input cut short (max_tokens)
            for p in [""] + pieces(js, rng, jmax):
                ev.append(("content_block_delta", {"type": "content_block_delta", "index": i,
                                                   "delta": {"type": "input_json_delta",
                                                             "partial_json": p}}))
        elif t == "compaction":     # the whole summary in a single delta
            ev.append(("content_block_start", {"type": "content_block_start", "index": i,
                                               "content_block": {"type": "compaction",
                                                                 "content": None}}))
            ev.append(("content_block_delta", {"type": "content_block_delta", "index": i,
                                               "delta": {"type": "compaction_delta",
                                                         "content": b.get("content")}}))
        else:   # redacted_thinking, server tool blocks: whole in the start event
            ev.append(("content_block_start", {"type": "content_block_start", "index": i,
                                               "content_block": b}))
        ev.append(("content_block_stop", {"type": "content_block_stop", "index": i}))
    delta = {"stop_reason": msg.get("stop_reason"),
             "stop_sequence": msg.get("stop_sequence")}
    if "stop_details" in msg:
        delta["stop_details"] = msg["stop_details"]
    ev.append(("message_delta", {"type": "message_delta",
                                 "delta": delta,
                                 "usage": {"output_tokens": out_tokens}}))
    ev.append(("message_stop", {"type": "message_stop"}))
    every = opt.get("ping_every", 0)
    if every:
        withp = []
        for k, e in enumerate(ev):
            withp.append(e)
            if k % every == every - 1:
                withp.append(("ping", {"type": "ping"}))
        ev = withp
    return ev


def encode_event(name, data, opt):
    nl = "\r\n" if opt.get("crlf") else "\n"
    s = ""
    if opt.get("comments"):
        s += ": keepalive" + nl
    s += "event: " + name + nl
    s += "data: " + json.dumps(data, ensure_ascii=False, separators=(",", ":")) + nl + nl
    return s.encode("utf-8")


class SSEMock(e2e.Mock):
    def __init__(self, script, keepalive=False):
        self.raw_requests = []
        self.times = []             # (request received, first byte sent, last byte sent)
        super().__init__(script, False)     # one request per connection

    def handle(self, conn, f):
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
        t_req = time.time()
        req = json.loads(body.decode("utf-8"))
        self.note(headers, req)
        self.raw_requests.append(body)

        step = self.script.pop(0) if self.script else {"status": 500, "json": {}}
        step.get("came", []).append(1)
        opt = step.get("sse")
        if opt is None and AUTO and req.get("stream") and step.get("status", 200) == 200 \
                and "json" in step and "raw" not in step:
            AUTO_SEED[0] += 1
            opt = {"seed": AUTO_SEED[0],
                   "delta": random.Random(AUTO_SEED[0]).choice([1, 3, 16, 64]),
                   "chunk": random.Random(AUTO_SEED[0] + 7).choice([1, 5, 64, 4096]),
                   "split": random.Random(AUTO_SEED[0] + 9).choice([1, 7, 100, 4096]),
                   "ping_every": 3, "crlf": AUTO_SEED[0] % 2 == 0,
                   "comments": AUTO_SEED[0] % 3 == 0}
            if step.get("truncate"):
                opt["cut_at"] = 1       # after message_start: nothing shown yet
        if opt is None:
            # Plain JSON response: base behaviour (records timing too).
            self._reply_json(conn, step, t_req)
            return False
        self._reply_sse(conn, step, opt, t_req)
        return False

    def _reply_json(self, conn, step, t_req):
        if step.get("delay") and e2e.pause(conn, step["delay"]):
            return
        status = step.get("status", 200)
        payload = step.get("raw")
        if payload is None:
            payload = json.dumps(step.get("json", {})).encode("utf-8")
        head = "HTTP/1.1 %d X\r\nContent-Type: application/json\r\nConnection: close\r\n" % status
        for k, v in step.get("headers", {}).items():
            head += "%s: %s\r\n" % (k, v)
        head += "Content-Length: %d\r\n\r\n" % len(payload)
        out = head.encode() + payload
        if step.get("truncate"):
            out = out[:len(out) - step["truncate"]]
        t1 = time.time()
        split = step.get("split", 65536)
        for i in range(0, len(out), split):
            conn.sendall(out[i:i + split])
        self.times.append((t_req, t1, time.time()))

    def _reply_sse(self, conn, step, opt, t_req):
        rng = random.Random(opt.get("seed", 0) + 1000)
        if step.get("delay") and e2e.pause(conn, step["delay"]):
            return
        chunked = opt.get("chunked", True)
        head = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\n" \
               "Cache-Control: no-cache\r\nrequest-id: req_sse\r\nConnection: close\r\n"
        head += "Transfer-Encoding: chunked\r\n\r\n" if chunked else "\r\n"
        conn.sendall(head.encode())
        t_first = None
        if opt.get("head_delay"):
            time.sleep(opt["head_delay"])
        events = message_events(step["json"], opt)
        cmax = opt.get("chunk", 4096)
        smax = opt.get("split", 4096)
        delay = opt.get("delay", 0)
        for k, (name, data) in enumerate(events):
            if opt.get("cut_at") is not None and k >= opt["cut_at"]:
                return self._done(t_req, t_first)
            if opt.get("stall_at") is not None and k == opt["stall_at"]:
                STALLS[0] += 1
                if opt.get("stall_ping"):
                    # Silence except a ping every second (long thinking).
                    end = time.time() + opt.get("stall", 0)
                    while time.time() < end:
                        time.sleep(1)
                        p = encode_event("ping", {"type": "ping"}, opt)
                        conn.sendall(b"%x\r\n" % len(p) + p + b"\r\n" if chunked else p)
                elif e2e.pause(conn, opt.get("stall", 0)):
                    return
            if opt.get("error_at") is not None and k == opt["error_at"]:
                name, data = "error", {"type": "error", "error": {
                    "type": opt.get("error_type", "overloaded_error"),
                    "message": "Overloaded"}}
            raw = encode_event(name, data, opt)
            if chunked:
                framed = b""
                for p in pieces(raw, rng, cmax):
                    framed += b"%x\r\n" % len(p) + p + b"\r\n"
                raw = framed
            for p in pieces(raw, rng, smax):
                conn.sendall(p)
            if t_first is None:
                t_first = time.time()
            if name == "error":
                break
            if delay:
                time.sleep(delay)
        if chunked and opt.get("cut_at") is None:
            conn.sendall(b"0\r\n\r\n")
        self._done(t_req, t_first)

    def _done(self, t_req, t_first):
        self.times.append((t_req, t_first, time.time()))


STALLS = [0]        # replies that have come to their stall_at


def stalled(n, keys):
    """For run_pty_keys: these keys once the n-th reply from now has come to its
    stall, and CodeOSX has had time to read it: the longer the reply took, the
    slower the machine."""
    n += STALLS[0]

    def go(p, master):
        t0 = time.time()
        while time.time() < t0 + 20 and STALLS[0] < n:
            time.sleep(0.02)
        time.sleep(0.3 + 2 * (time.time() - t0))
        os.write(master, keys)
    return go


def install():
    """Make e2e.Run use the SSE mock."""
    e2e.Mock = SSEMock
