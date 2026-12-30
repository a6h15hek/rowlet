"""A pretend meeting point (Firebase Realtime Database) for tests on this computer: rules like the real ones, news by themselves, several questions on one line."""
import json, threading, time, queue, http.server, urllib.parse
DB = {"devices": {"main": {"rowlet_uid": "UID-ROWLET-000000", "phone_uid": "UID-PHONE-0000000"}}}; L = threading.RLock(); EARS = []; TOK = {}; LOG = []; MODE = {"chunk": False, "move": False, "fail": 0, "deaf": False}; COUNT = {"patch": 0, "token": 0, "listen": 0}
def note(*a): LOG.append(" ".join(str(x) for x in a)); print("%8.2f B" % (time.time() % 1000), *a, flush=True)
def get(p):
    d = DB
    for k in [x for x in p.split("/") if x]:
        if not isinstance(d, dict) or k not in d: return None
        d = d[k]
    return d
def put(p, v):
    ks = [x for x in p.split("/") if x]; d = DB
    p = "/".join(ks)
    with L:
        for k in ks[:-1]: d = d.setdefault(k, {}) if isinstance(d.get(k, {}), dict) else d.__setitem__(k, {}) or d[k]
        if v is None: d.pop(ks[-1], None)
        else: d[ks[-1]] = v
        for (base, q) in EARS:
            if p.startswith(base + "/"): q.put(("put", {"path": p[len(base):], "data": v}))
def handle(k, h, body):
    """one question to the database. False: the line is over"""
    way, path = h.split(" ")[:2]; u = urllib.parse.urlparse(path); a = urllib.parse.parse_qs(u.query); p = u.path[1:-5]; who = TOK.get(a.get("auth", [""])[0])
    def say(code, b, more=b""): k.c.sendall(b"HTTP/1.1 " + code.encode() + b"\r\nContent-Type: application/json\r\n" + more + b"Content-Length: %d\r\n\r\n" % len(b) + b)
    if MODE["fail"]: MODE["fail"] -= 1; say("503 Unavailable", b'{"error":"sleeping"}'); return True
    if who is None: note("no token", way, p); say("401 Unauthorized", b'{"error":"Auth token is expired"}'); return True
    if way == "GET" and "text/event-stream" in h:
        if MODE["move"] and "moved." not in h: say("307 Temporary Redirect", b"", b"Location: https://moved.test-db.asia-southeast1.firebasedatabase.app" + path.encode() + b"\r\n"); return False
        COUNT["listen"] += 1; q = queue.Queue(); ch = MODE["chunk"]; k.c.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\nCache-Control: no-cache\r\n" + (b"Transfer-Encoding: chunked\r\n" if ch else b"") + b"\r\n")
        def out(e, d):
            b = ("event: %s\ndata: %s\n\n" % (e, json.dumps(d, separators=(",", ":")))).encode()
            for i in range(0, len(b), 37 if ch else 100000): x = b[i:i + (37 if ch else 100000)]; k.c.sendall(b"%x\r\n" % len(x) + x + b"\r\n" if ch else x)
        with L: EARS.append((p, q)); first = json.loads(json.dumps(get(p)))
        out("put", {"path": "/", "data": first}); note("somebody listens at", p)
        try:
            while True:
                try: e, d = q.get(timeout=6)
                except queue.Empty: out("keep-alive", None); continue
                if e == "drop": return False
                out(e, d)
                if e == "auth_revoked": return False
        finally:
            with L: EARS.remove((p, q))
    if way == "PATCH":
        COUNT["patch"] += 1; j = json.loads(body); bad = [x for x in j if who != "UID-ROWLET-000000" or x.split("/")[0] not in ("state", "presence", "talks", "acks", "cmds", "phone_uid", "gemini_limit", "phone_cmds")]
        if bad: note("NOT ALLOWED", who, bad); say("401 Unauthorized", b'{"error":"Permission denied"}'); return True
        for x, v in j.items(): put(p + "/" + x, v)
        note("PATCH", len(body), "bytes", [x for x in j]); k.c.sendall(b"HTTP/1.1 204 No Content\r\nConnection: keep-alive\r\n\r\n"); return True
    say("400 Bad Request", b'{"error":"?"}'); return True
def token(k, body):
    j = json.loads(body); COUNT["token"] += 1
    if j.get("refresh_token") != "PASS-000000000000000000000000": k.c.sendall(b"HTTP/1.1 400 Bad Request\r\nContent-Length: 40\r\n\r\n" + b'{"error":{"message":"TOKEN_EXPIRED  "}}\n'); return
    t = "T%d." % COUNT["token"] + "x" * 900; TOK[t] = "UID-ROWLET-000000"; b = json.dumps({"id_token": t, "refresh_token": j["refresh_token"], "user_id": "UID-ROWLET-000000", "expires_in": "3600"}).encode(); k.c.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nTransfer-Encoding: chunked\r\n\r\n%x\r\n" % len(b) + b + b"\r\n0\r\n\r\n")
class Admin(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s): b = json.dumps(get(s.path) if s.path != "/log" else {"log": LOG, "count": COUNT}).encode(); s.send_response(200); s.end_headers(); s.wfile.write(b)
    def do_POST(s):
        b = s.rfile.read(int(s.headers.get("Content-Length", 0)))
        if s.path == "/drop": [q.put(("drop", None)) for _, q in list(EARS)]
        elif s.path == "/revoke": TOK.clear(); [q.put(("auth_revoked", "credential is no longer valid")) for _, q in list(EARS)]
        elif s.path == "/mode": MODE.update(json.loads(b))
        else: put(s.path, json.loads(b))
        s.send_response(200); s.end_headers()
def start(): threading.Thread(target=http.server.ThreadingHTTPServer(("127.0.0.1", 9555), Admin).serve_forever, daemon=True).start()
