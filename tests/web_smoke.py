#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Smoke test of "ft8next --headless": starts the built program with its own HOME,
# without sound, rig or network services, and talks to it over the loopback.
# Usage: python3 tests/web_smoke.py [path/to/ft8next]
import base64
import http.client
import json
import os
import re
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

APP = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/src/app/ft8next")
PASSWORD = "tesztjelszo-123"
failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what, flush=True)
    failures += 0 if ok else 1


def environment(home, call="HA5XYZ"):
    conf = os.path.join(home, ".config", "ft8next")
    os.makedirs(conf)
    os.makedirs(os.path.join(home, "run"), mode=0o700)
    with open(os.path.join(conf, "FT-8 Next.conf"), "w") as f:
        f.write(f"[station]\ncall={call}\ngrid=JN97\n[udp]\nenabled=false\n[psk]\nenabled=false\n"
                "[clock]\nntpCheck=false\n[alerts]\nlotwMark=false\nnotify=false\n[rig]\nmodel=0\n")
    env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=os.path.join(home, ".config"),
               XDG_DATA_HOME=os.path.join(home, "data"), XDG_CACHE_HOME=os.path.join(home, "cache"),
               XDG_RUNTIME_DIR=os.path.join(home, "run"), PULSE_SERVER="unix:/nonexistent",
               DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent", LANG="C.UTF-8")
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM"):
        env.pop(name, None)
    return env


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def stop(process, sig=signal.SIGINT):
    process.send_signal(sig)
    try:
        out, _ = process.communicate(timeout=20)
    except subprocess.TimeoutExpired:
        process.kill()
        out, _ = process.communicate()
    return process.returncode, out


def startup():
    with tempfile.TemporaryDirectory() as home:
        p = subprocess.Popen([APP, "--headless", "--web-port", str(free_port())], env=environment(home),
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(4)
        check(p.poll() is None, "headless keeps running without a display")
        code, out = stop(p)
        check(code == 0, f"SIGINT ends it cleanly (exit {code})")
    # A dropped SSH session: the program must still run its shutdown (PTT off).
    with tempfile.TemporaryDirectory() as home:
        p = subprocess.Popen([APP, "--headless", "--web-port", str(free_port())], env=environment(home),
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(4)
        code, out = stop(p, signal.SIGHUP)
        check(code == 0, f"SIGHUP ends it cleanly (exit {code})")
    with tempfile.TemporaryDirectory() as home:
        p = subprocess.run([APP, "--headless"], env=environment(home, call=""), capture_output=True,
                           text=True, timeout=30)
        check(p.returncode == 1, f"without a callsign it refuses to start (exit {p.returncode})")


CLI = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(APP))), "ft8next-cli")


class Web:
    def __init__(self, port):
        self.port, self.cookie = port, ""

    def call(self, method, path, body=None, host=None, header=True):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        h = {"Host": host or f"127.0.0.1:{self.port}"}
        if header:
            h["X-FT8Next"] = "1"
        if self.cookie:
            h["Cookie"] = self.cookie
        c.request(method, path, json.dumps(body) if body is not None else None, h)
        r = c.getresponse()
        data = r.read()
        if r.getheader("Set-Cookie"):
            self.cookie = r.getheader("Set-Cookie").split(";")[0]
            self.set_cookie = r.getheader("Set-Cookie")
        c.close()
        return r.status, data

    def state(self):
        return json.loads(self.call("GET", "/api/state")[1])

    def command(self, cmd, /, **args):
        return self.call("POST", "/api/command", {"name": cmd, "args": args})


def wait_for(port):
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", port), 0.2).close()
            return True
        except OSError:
            time.sleep(0.1)
    return False


def raw(port, data):
    with socket.create_connection(("127.0.0.1", port), 5) as s:
        s.sendall(data)
        s.settimeout(15)
        try:
            return s.recv(200)
        except OSError:
            return b""


def server():
    with tempfile.TemporaryDirectory() as home:
        env = environment(home)
        r = subprocess.run([APP, "--set-web-password"], env=env, input="rovid\n", capture_output=True, text=True,
                           timeout=30)
        check(r.returncode == 1, "a short password is refused")
        r = subprocess.run([APP, "--set-web-password"], env=env, input=PASSWORD + "\n", capture_output=True,
                           text=True, timeout=30)
        check(r.returncode == 0, "the password can be set from standard input")
        stored = open(os.path.join(home, ".config", "ft8next", "FT-8 Next.conf")).read()
        check("passwordHash=" in stored and PASSWORD not in stored, "only a hash is stored")
        wav = os.path.join(home, "cq.wav")
        subprocess.run([CLI, "encode", wav, "1500", "-5", "CQ K1ABC FN42"], check=True, capture_output=True)
        port = free_port()
        p = subprocess.Popen([APP, "--headless", "--web-port", str(port), wav], env=env, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, text=True)
        try:
            check(wait_for(port), "the web server listens")
            talk(Web(port), port)
        finally:
            code, out = stop(p)
        check(code == 0 and PASSWORD not in out, "it ends cleanly and never prints the password")
    with tempfile.TemporaryDirectory() as home:
        port = free_port()
        p = subprocess.Popen([APP, "--headless", "--web-port", str(port)], env=environment(home),
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        wait_for(port)
        code, out = stop(p)
        found = re.search(r"Web password: (\S{12,})", out)
        check(bool(found), "the first start makes a password and prints it once")


# The running program must not write back an old password or old settings.
def settings_survive():
    with tempfile.TemporaryDirectory() as home:
        env = environment(home)
        conf = os.path.join(home, ".config", "ft8next", "FT-8 Next.conf")
        def password(text):
            subprocess.run([APP, "--set-web-password"], env=env, input=text + "\n", text=True, check=True, timeout=30)
        password(PASSWORD)
        port = free_port()
        start = lambda: subprocess.Popen([APP, "--headless", "--web-port", str(port)], env=env,
                                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        p = start()
        wait_for(port)
        w = Web(port)
        w.call("POST", "/api/login", {"password": PASSWORD})
        password("uj-jelszo-456")
        text = open(conf).read().replace("grid=JN97", "grid=KN07")
        open(conf, "w").write(text)
        w.command("mode", name="FT4")   # makes the program save
        stop(p)
        p = start()
        wait_for(port)
        codes = [Web(port).call("POST", "/api/login", {"password": x})[0] for x in (PASSWORD, "uj-jelszo-456")]
        check(codes == [401, 200], f"the new password stays after a restart {codes}")
        stop(p)
        text = open(conf).read()
        check("grid=KN07" in text and "mode=FT4" in text, "settings changed meanwhile stay, the mode is kept")


def talk(w, port):
    check(w.call("GET", "/")[0] == 200, "the page is served")
    check(w.call("GET", "/api/state")[0] == 401, "no state without logging in")
    check(w.command("cq")[0] == 401, "no command without logging in")
    check(w.call("POST", "/api/login", {"password": "nem ez az"})[0] == 401, "wrong password")
    check(w.call("GET", "/", host="evil.example.com")[0] == 403, "a foreign Host is refused")
    check(w.call("POST", "/api/login", {"password": PASSWORD}, header=False)[0] == 403,
          "a POST without the X-FT8Next header is refused")
    check(w.call("POST", "/api/login", {"password": PASSWORD})[0] == 200, "login")
    check("HttpOnly" in w.set_cookie and "SameSite=Strict" in w.set_cookie, "the cookie is protected")
    st = w.state()
    check(st["call"] == "HA5XYZ" and "20 m" in st["bands"] and st["txEnabled"] is False, "state")

    rows = [r for r in st["rows"] if r["text"] == "CQ K1ABC FN42"]
    check(len(rows) == 1, "the decoded message is listed")
    if rows:
        check(w.command("pick", id=rows[0]["id"], text="CQ W9XYZ EN37")[0] == 400,
              "a row that no longer matches is not called")
        check(w.state()["txEnabled"] is False, "... and nothing is enabled")
        check(w.command("pick", id=rows[0]["id"], text=rows[0]["text"])[0] == 200, "answering a station")
        st = w.state()
        check(st["txEnabled"] and st["dxCall"] == "K1ABC" and "HA5XYZ" in st["nextMessage"], "QSO started")
    check(w.command("halt")[0] == 200 and w.state()["txEnabled"] is False, "halt")
    check(w.command("band", name="40 m")[0] == 200 and w.state()["band"] == "40 m", "band change")
    check(w.command("mode", name="FT4")[0] == 200 and w.state()["mode"] == "FT4", "mode change")
    check(w.command("mode", name="SSB")[0] == 400, "unknown mode")
    check(w.command("tune", on=True)[0] == 400, "no tune carrier from the web")

    c = http.client.HTTPConnection("127.0.0.1", port, timeout=12)
    c.request("GET", "/api/events", headers={"Host": "localhost", "Cookie": w.cookie})
    r = c.getresponse()
    first = r.fp.readline() + r.fp.readline()
    check(first.startswith(b"event: state\ndata: {"), "events start with the state")
    seen = b""
    while b"event: ping" not in seen:
        line = r.fp.readline()
        if not line:
            break
        seen += line
    check(b"event: ping" in seen, "pings arrive")
    line = b""
    end = time.time() + 8
    while time.time() < end:
        if r.fp.readline() == b"event: wf\n":
            line = r.fp.readline()
            break
    bins = base64.b64decode(json.loads(line[6:])) if line.startswith(b"data: ") else b""
    check(len(bins) == 600, f"waterfall lines arrive ({len(bins)} bins)")
    c.close()

    check(w.command("cq")[0] == 200 and w.state()["txEnabled"], "CQ")
    for _ in range(5):
        time.sleep(4)
        w.call("POST", "/api/alive", {})
    check(w.state()["txEnabled"], "transmit stays on while the browser answers")
    time.sleep(18)
    check(w.state()["txEnabled"] is False, "transmit stops when the browser is gone")

    w.command("cq")
    for _ in range(40):
        w.call("POST", "/api/alive", {})
        if w.state()["transmitting"]:
            break
        time.sleep(0.5)
    check(w.state()["transmitting"], "a transmission starts")
    w.command("tx", on=False)
    for _ in range(4):
        time.sleep(3)
        w.call("POST", "/api/alive", {})
    check(w.state()["transmitting"] is False, "a transmission never outlasts its period")

    raw(port, b"nonsense\r\n\r\n")
    raw(port, b"GET / HTTP/1.1\r\nX: " + b"a" * 20000)
    raw(port, b"POST /api/login HTTP/1.1\r\nContent-Length: 999999\r\n\r\n")
    check(w.call("GET", "/api/state")[0] == 200, "still answering after rubbish")

    # Passwords are checked one at a time, away from the thread that keys the rig.
    codes, threads = [], [threading.Thread(target=lambda: codes.append(
        Web(port).call("POST", "/api/login", {"password": "rossz"})[0])) for _ in range(12)]
    for t in threads:
        t.start()
    started = time.time()
    status = w.command("halt")[0]
    took = time.time() - started
    for t in threads:
        t.join()
    check(status == 200 and took < 0.5, f"halt is not held up by logins ({took:.2f} s)")
    check(codes.count(401) <= 3 and codes.count(429) >= 9, f"one password check at a time {sorted(codes)}")
    check(w.call("POST", "/api/login", {"password": PASSWORD})[0] == 200, "a good login still works")

    codes = [w.call("POST", "/api/login", {"password": "rossz"})[0] for _ in range(6)]
    check(codes[-1] == 429, f"guessing is slowed down {codes}")


startup()
server()
settings_survive()
print(f"{failures} failures")
sys.exit(1 if failures else 0)
