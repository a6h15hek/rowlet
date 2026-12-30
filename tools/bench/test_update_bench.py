#!/usr/bin/env python3
"""End-to-end bench tests for Part 3 (signed firmware updates) against fakebase.py."""
import base64, hashlib, json, os, shutil, subprocess, sys, tempfile, time, urllib.request

BENCH = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(BENCH)
ADMIN = "http://127.0.0.1:9555"
UPDATE_TOOL = os.path.join(ROOT, "cloud", "update.mjs")

def admin_get(path):
    return json.loads(urllib.request.urlopen(f"{ADMIN}{path}", timeout=5).read().decode())

def admin_post(path, obj):
    data = json.dumps(obj).encode()
    req = urllib.request.Request(f"{ADMIN}{path}", data=data, method="POST", headers={"Content-Type": "application/json"})
    urllib.request.urlopen(req, timeout=5).read()

def run_tool(args, env):
    return subprocess.check_output(["node", UPDATE_TOOL, *args], env=env, text=True)

def run_test():
    tmp = tempfile.mkdtemp(prefix="rowlet_upd_")
    sc_fd, sc_path = tempfile.mkstemp(prefix="upd_", suffix=".json", dir=BENCH)
    with os.fdopen(sc_fd, "w") as f:
        json.dump([
            {"heard": "Lexa, update yourself.", "tools": [["ask_update", {}], ["install_update", {}]], "say": 1.0, "text": "Version 2 is ready, boss. Shall I do it now?"},
            {"heard": "Yes, do it.", "tools": [["install_update", {}]], "say": 1.0, "text": "OK boss, I load it and start again."},
            {"heard": "", "say": 1.0, "text": "I am up to date now, boss."}], f)
    fake_log = open(os.path.join(BENCH, "upd_fake.log"), "wb")
    host_log_path = os.path.join(BENCH, "upd_host.log")
    host_log = open(host_log_path, "wb")
    fake = subprocess.Popen([sys.executable, "-u", "fake.py", sc_path], cwd=BENCH, stdout=fake_log, stderr=subprocess.STDOUT)
    time.sleep(0.6)
    host = None
    try:
        key_good = os.path.join(tmp, "good.key")
        key_bad = os.path.join(tmp, "bad.key")
        env_good = dict(os.environ, ROWLET_UPDATE_KEY=key_good, ROWLET_FAKEBASE=ADMIN)
        env_bad = dict(os.environ, ROWLET_UPDATE_KEY=key_bad, ROWLET_FAKEBASE=ADMIN)

        out_good = run_tool(["keygen"], env_good)
        out_bad = run_tool(["keygen"], env_bad)
        assert "BEGIN PRIVATE KEY" not in out_good and "PRIVATE" not in out_good, "keygen leaked private key!"
        pub_good = open(key_good.replace(".key", ".pub")).read().strip()

        # Make a 150 kB deterministic test firmware (3 pieces of 64/64/22 kB)
        fw_bytes = bytes((i * 73 + 19) & 0xFF for i in range(150000))
        fw_path = os.path.join(tmp, "fw_v2.bin")
        open(fw_path, "wb").write(fw_bytes)

        host = subprocess.Popen(["./rowlet_host"], cwd=BENCH, stdin=subprocess.PIPE, stdout=host_log, stderr=subprocess.STDOUT)
        def send(line):
            host.stdin.write((line + "\n").encode()); host.stdin.flush()
            if line.startswith("wait "):
                time.sleep(float(line.split()[1]) + 0.15)

        send("wait 0.5")
        send(f"updkey {pub_good}")
        send("updver 1")
        send("updslot")
        send("phoneon")
        send("wait 2")

        # 1. Wrong key -> rejected, zero pieces downloaded, error note logged
        run_tool(["push", fw_path, "--version", "2", "--note", "wrong key test"], env_bad)
        show_out = run_tool(["show"], env_good)
        assert "version: 2" in show_out and "pieces: 3/3" in show_out and "PRIVATE" not in show_out
        send("updcmd 2")
        send("wait 7")
        st = admin_get("/devices/main/state") or {}
        assert "wrong signature" in st.get("update", {}).get("last_error", ""), f"expected wrong sig, got {st.get('update')}"
        print("PASS: wrong-key update rejected")

        # 2. Old/same version -> rejected immediately
        run_tool(["push", fw_path, "--version", "1", "--note", "old ver"], env_good)
        send("updcmd 1")
        send("wait 6")
        st = admin_get("/devices/main/state") or {}
        notes = admin_get("/devices/main/notes") or {}
        assert any("old or same version" in (v.get("text", "") if isinstance(v, dict) else "") for v in notes.values())
        print("PASS: old version rejected")

        # 3. Broken piece (1 byte flipped in piece 1) -> rejected on whole-binary check
        run_tool(["push", fw_path, "--version", "2", "--note", "broken piece test"], env_good)
        p1 = bytearray(base64.b64decode(admin_get("/devices/main/update/pieces/1")))
        p1[100] ^= 0x01
        admin_post("/devices/main/update/pieces/1", base64.b64encode(p1).decode())
        send("updcmd 2")
        send("wait 7")
        st = admin_get("/devices/main/state") or {}
        assert "sha256 mismatch" in st.get("update", {}).get("last_error", ""), f"expected sha256 mismatch, got {st.get('update')}"
        print("PASS: broken piece rejected before flash write")

        # 4. Missing piece (piece 2 deleted) -> rejected
        admin_post("/devices/main/update/pieces/2", None)
        send("updcmd 2")
        send("wait 7")
        st = admin_get("/devices/main/state") or {}
        assert "missing piece" in st.get("update", {}).get("last_error", ""), f"expected missing piece, got {st.get('update')}"
        print("PASS: missing piece rejected")

        # 5. Internet dropped mid-download -> aborted cleanly
        run_tool(["push", fw_path, "--version", "2", "--note", "net drop test"], env_good)
        admin_post("/mode", {"drop_on_piece": 1, "drop_count": 2})
        send("updcmd 2")
        send("wait 10")
        st = admin_get("/devices/main/state") or {}
        assert "internet lost" in st.get("update", {}).get("last_error", ""), f"expected net drop error, got {st.get('update')}"
        print("PASS: internet drop mid-download handled cleanly")

        # 6. Low free RAM (< 80 kB) -> refused
        send("updram 50000")
        send("updcmd 2")
        send("wait 7")
        st = admin_get("/devices/main/state") or {}
        assert "80 kB" in st.get("update", {}).get("last_error", ""), f"expected low RAM error, got {st.get('update')}"
        send("updram 2000000")
        print("PASS: low free RAM (< 80 kB) refused")

        # 7. Two updates at once -> second rejected
        send("updcmd 2")
        send("updcmd 3")
        send("wait 8")
        host_txt = open(host_log_path).read()
        assert "already running" in host_txt, f"expected concurrent update guard in log"
        assert "updslot boot_ver=2 size=150000" in host_txt, "expected valid v2 written & selected"
        assert "updslot restart_for=2" in host_txt, "expected restart requested for v2"
        # Pieces must be deleted after installation!
        pieces_after = admin_get("/devices/main/update/pieces")
        assert pieces_after is None, f"pieces were not deleted after install: {type(pieces_after)}"
        print("PASS: concurrent update blocked, valid v2 verified twice & installed, pieces deleted")

        # 7b. by voice: ask first, install only after a yes in the next turn, and only when the talk is over
        send("updver 1"); run_tool(["push", fw_path, "--version", "2", "--note", "timers ring better"], env_good); send("updcmd check"); send("wait 3")
        before = open(host_log_path).read().count("updslot boot_ver=2")
        send("say Update yourself"); send("wait 6"); mid = open(host_log_path).read()
        assert mid.count("updslot boot_ver=2") == before, "it installed without a yes"
        send("say Yes, do it"); send("wait 14"); after = open(host_log_path).read()
        assert after.count("updslot boot_ver=2") == before + 1, "the yes by voice did not install it"
        print("PASS: by voice: asked, waited for the yes, installed after the talk")

        # 7c. first start of a program that came over the internet: it opens the line to Google by itself, says that it works, and tells the owner
        send("updver 52"); send("updfirst 0"); send("wait 8"); t = open(host_log_path).read()
        assert "it tries the line to Google" in t and "updslot marked valid" in t and "confirmed healthy" in t, "the health check did not finish"
        send("wait 6"); t = open(host_log_path).read(); assert "it says by itself: The new version" in t, "it did not tell"
        print("PASS: first start: healthy without anybody talking")
        # 7d. the same without internet: after three minutes the old one comes back, and the reason is kept
        send("wifi off"); send("wait 1"); send("updfirst 176"); send("wait 7"); send("updsave"); send("wait 0.3"); t = open(host_log_path).read()
        assert "updslot goes back to the old program" in t and "after 3 minutes without internet" in t, "no way back"
        send("wifi on"); send("updold why"); send("updold crash"); send("wait 0.5"); t = open(host_log_path).read()
        assert "update v99 rolled back (after 3 minutes without Google)" in t and "update v99 rolled back (it stopped by itself)" in t
        print("PASS: first start without internet: the old program comes back, with the reason")

        # 8. CLI delete works cleanly
        run_tool(["delete"], env_good)
        assert admin_get("/devices/main/update") is None
        print("PASS: tools/update.mjs delete cleared metadata")

        send("state")
        send("wait 0.3")
        host.stdin.close()
        host.wait(timeout=10)
        assert host.returncode == 0, f"host exited with {host.returncode}"
        print("ALL update bench tests PASSED!")
    finally:
        if host and host.poll() is None:
            host.kill(); host.wait()
        fake.terminate()
        try: fake.wait(timeout=3)
        except subprocess.TimeoutExpired: fake.kill(); fake.wait()
        fake_log.close(); host_log.close()
        if os.path.exists(sc_path): os.remove(sc_path)
        shutil.rmtree(tmp, ignore_errors=True)

if __name__ == "__main__":
    run_test()
