"""A pretend Google (and weather, news, Wikipedia) for tests on this computer. It answers the way the real one did on 29 December 2026."""
import socket, ssl, threading, json, base64, struct, hashlib, time, sys, os
SC = json.load(open(sys.argv[1])); LOCK = threading.Lock(); VOICE = open("sounds/answer.pcm", "rb").read()
def log(*a): print("%8.2f G" % (time.time() % 1000), *a, flush=True)
def frame(op, d): n = len(d); return bytes([0x80 | op]) + (bytes([n]) if n < 126 else bytes([126]) + struct.pack(">H", n) if n < 65536 else bytes([127]) + struct.pack(">Q", n)) + d
class C:
    def __init__(s, c): s.c = c; s.b = b""; s.l = threading.Lock()
    def need(s, n):
        while len(s.b) < n:
            d = s.c.recv(65536)
            if not d: raise EOFError
            s.b += d
        r, s.b = s.b[:n], s.b[n:]; return r
    def head(s):
        while b"\r\n\r\n" not in s.b:
            d = s.c.recv(65536)
            if not d: raise EOFError
            s.b += d
        h, s.b = s.b.split(b"\r\n\r\n", 1); return h.decode()
    def send(s, m, op=2):
        with s.l: s.c.sendall(frame(op, json.dumps(m).encode() if not isinstance(m, bytes) else m))
def nxt(kind):
    with LOCK:
        for i, x in enumerate(SC):
            if x.get("kind", "turn") == kind: return SC.pop(i)
    return {}
def turn(k, x, st):
    gen = st["gen"]
    if x.get("deaf"): log("   (deaf this time)"); return
    if x.get("close"): k.send(struct.pack(">H", x["close"][0]) + x["close"][1].encode(), 8); return
    time.sleep(x.get("wait", .3))
    if st["gen"] != gen: return
    if x.get("heard"): 
        w = x["heard"].split(" ", 2); k.send({"serverContent": {"inputTranscription": {"text": " ".join(w[:2])}}}); k.send({"serverContent": {"inputTranscription": {"text": " " + w[2] if len(w) > 2 else ""}}})
    if x.get("before"): speak(k, x["before"], "One moment.", st, gen)
    for t in x.get("tools", []):
        st["reply"] = None; k.send({"toolCall": {"functionCalls": [{"id": "fc-%d" % int(time.time() * 1000), "name": t[0], "args": t[1]}]}}); a = time.time()
        while st["reply"] is None and time.time() - a < 30 and st["open"]: time.sleep(.01)
        log("   answer of", t[0], "after %.2f s:" % (time.time() - a), json.dumps(st["reply"], ensure_ascii=False)[:420])
        if not st["open"]: return
    if x.get("tools"): k.send({"serverContent": {"generationComplete": True}}); k.send({"serverContent": {"turnComplete": True}, "usageMetadata": {"totalTokenCount": 5}}); time.sleep(x.get("after", .3))
    if x.get("say"): speak(k, x["say"], x.get("text", "Here you are."), st, gen)
    if st["gen"] == gen and (x.get("say") or not x.get("tools")): k.send({"serverContent": {"generationComplete": True}}); k.send({"serverContent": {"turnComplete": True}})
def speak(k, sec, text, st, gen):
    d = VOICE[:int(sec * 48000)]; t = time.time(); n = 4800; ws = text.split(" ")
    for i in range(0, len(d), n):
        if st["gen"] != gen: k.send({"serverContent": {"interrupted": True}}); k.send({"serverContent": {"turnComplete": True}}); log("   interrupted"); return
        k.send({"serverContent": {"modelTurn": {"parts": [{"inlineData": {"mimeType": "audio/pcm;rate=24000", "data": base64.b64encode(d[i:i + n]).decode()}}]}}})
        q = i // n
        if q < len(ws): k.send({"serverContent": {"outputTranscription": {"text": (" " if q else "") + ws[q]}}})
        if q == len(ws): pass
        z = t + (i / 48000) - .25 - time.time()
        if z > 0: time.sleep(z)
    if len(ws) > len(d) // n + 1: k.send({"serverContent": {"outputTranscription": {"text": " " + " ".join(ws[len(d) // n + 1:])}}})
def ws(k, h):
    key = [l.split(": ")[1] for l in h.split("\r\n") if l.lower().startswith("sec-websocket-key")][0]; ok = "x-goog-api-key: TEST-KEY" in h; k.c.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()) + b"\r\n\r\n"); st = dict(gen=0, reply=None, open=True, audio=0, t=0)
    if not ok: k.send(struct.pack(">H", 1008) + b"API key not valid", 8); return
    try:
        while True:
            a, b = k.need(2); n = b & 127; 
            if n == 126: n = struct.unpack(">H", k.need(2))[0]
            elif n == 127: n = struct.unpack(">Q", k.need(8))[0]
            m = k.need(4); d = k.need(n); d = bytes(c ^ m[i & 3] for i, c in enumerate(d)) if n < 100000 else d; op = a & 15
            if op == 8: break
            if op in (9, 10): continue
            j = json.loads(d)
            if "setup" in j:
                s = j["setup"]; x = nxt("setup"); log("setup", s["model"], "voice", s["generationConfig"]["speechConfig"]["voiceConfig"]["prebuiltVoiceConfig"]["voiceName"], "actions", len(s["tools"][0]["functionDeclarations"]), "|", s["systemInstruction"]["parts"][0]["text"].split("RIGHT NOW")[1].replace("\n", " ")[:600])
                if x.get("refuse"): k.send(struct.pack(">H", x["refuse"][0]) + x["refuse"][1].encode(), 8); break
                open("out/told.txt","a").write("\n========== "+time.strftime("%H:%M:%S")+" "+s["model"]+"\n"+"RIGHT NOW"+s["systemInstruction"]["parts"][0]["text"].split("RIGHT NOW\n")[-1])
                time.sleep(.35); k.send({"setupComplete": {}}); time.sleep(.07); k.send({"sessionResumptionUpdate": {"newHandle": "HS", "resumable": True}})
            elif "toolResponse" in j: st["reply"] = j["toolResponse"]["functionResponses"]
            elif "realtimeInput" in j:
                r = j["realtimeInput"]
                if "activityStart" in r: st["gen"] += 1; st["audio"] = 0; st["t"] = time.time(); st["pcm"] = b""
                elif "audio" in r: p = base64.b64decode(r["audio"]["data"]); st["audio"] += len(p); st["pcm"] += p
                elif "activityEnd" in r or "text" in r:
                    if "text" in r: st["gen"] += 1; log("text:", r["text"])
                    else: log("got %.2f s of sound in %.2f s" % (st["audio"] / 32000, time.time() - st["t"])); open("last_said.pcm", "wb").write(st["pcm"])
                    k.send({"sessionResumptionUpdate": {"newHandle": "H%d" % st["gen"], "resumable": True}}); threading.Thread(target=turn, args=(k, nxt("turn"), st), daemon=True).start()
    except (EOFError, ConnectionError, ssl.SSLError, OSError) as e: pass
    st["open"] = False; st["gen"] += 1000; log("line ended")
def web(k, h):
    host = [l.split(": ")[1] for l in h.split("\r\n") if l.lower().startswith("host")][0]; path = h.split(" ")[1]; ln = [int(l.split(": ")[1]) for l in h.split("\r\n") if l.lower().startswith("content-length")]; body = k.need(ln[0]) if ln else b""; log("web", host, path[:150], len(body)); code = "200 OK"; ch = False
    if host.startswith("geocoding"): b = json.dumps({"results": [{"name": "Jaipur", "latitude": 26.92, "longitude": 75.82, "country": "India"}]})
    elif host.startswith("api.open-meteo"): b = json.dumps({"current": {"temperature_2m": 21.4, "apparent_temperature": 22.0, "relative_humidity_2m": 71, "weather_code": 1, "wind_speed_10m": 7.2}, "daily": {"time": ["2026-12-29", "2026-12-30", "2026-12-31", "2027-01-01"], "weather_code": [1, 2, 3, 61], "temperature_2m_max": [31.2, 30.8, 30.1, 29], "temperature_2m_min": [19, 18.4, 18, 19], "precipitation_probability_max": [0, 0, 5, 60]}}); ch = True
    elif "wikipedia" in host: b = json.dumps({"query": {"pages": [{"title": "Rowlet", "extract": "A small \"owl\" of the genus Glaucidium.\nIt lives in Asia."}]}}); ch = True
    elif "news.google" in host: b = "<rss><channel><title>x</title>" + "".join(f"<item><title>News {i} &amp; more - Paper</title></item>" for i in range(9)) + "</channel></rss>"
    else:
        x = nxt("think"); time.sleep(x.get("wait", 1)); code = x.get("code", "200 OK"); b = json.dumps({"candidates": [{"content": {"parts": [{"thought": True, "text": "hm"}, {"text": "The five star AC costs less."}]}}]}) if code[:3] == "200" else json.dumps({"error": {"status": "RESOURCE_EXHAUSTED"}}); ch = True
    b = b.encode()
    if ch: z = b"HTTP/1.1 " + code.encode() + b"\r\nContent-Type: a\r\nTransfer-Encoding: chunked\r\n\r\n"; z += b"".join(b"%x\r\n" % len(b[i:i + 300]) + b[i:i + 300] + b"\r\n" for i in range(0, len(b), 300)) + b"0\r\n\r\n"
    else: z = b"HTTP/1.1 " + code.encode() + b"\r\nContent-Length: %d\r\n\r\n" % len(b) + b
    k.c.sendall(z[:200]); time.sleep(.05); k.c.sendall(z[200:]); time.sleep(.2)
import fakebase; fakebase.start()
def base(k, h):
    while True:
        ln = [int(l.split(": ")[1]) for l in h.split("\r\n") if l.lower().startswith("content-length")]; body = k.need(ln[0]) if ln else b""
        if "securetoken" in h: return fakebase.token(k, body)
        if not fakebase.handle(k, h, body): return
        h = k.head()
def go(c):
    try:
        k = C(CX.wrap_socket(c, server_side=True)); h = k.head(); (base if "firebasedatabase.app" in h or "securetoken" in h else ws if "Upgrade: websocket" in h else web)(k, h)
    except Exception as e: log("!", type(e).__name__, e)
    finally:
        try: k.c.close()
        except Exception: pass
CX = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); CX.load_cert_chain("cert.pem", "key.pem"); s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("127.0.0.1", 9443)); s.listen(20)
while True: c, _ = s.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); threading.Thread(target=go, args=(c,), daemon=True).start()
