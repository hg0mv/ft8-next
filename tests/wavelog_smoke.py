#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs the built program headless against a stand-in Wavelog server: what is
waiting in the queue goes out, and the queue shows what happened to it."""
import json
import os
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(ROOT, "build", "src", "app", "ft8next")
KEY = "wl-test-key"
failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    failures += not ok


def record(call):
    return f"<CALL:{len(call)}>{call}<BAND:3>20m<MODE:3>FT8<QSO_DATE:8>20261226<TIME_ON:6>100000<EOR>"


class Wavelog(BaseHTTPRequestHandler):
    answer = (201, {"status": "created", "adif_count": 1, "messages": [""]})
    seen = []

    def log_message(self, *args):
        pass

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        sent = json.loads(body)
        Wavelog.seen.append((self.path, sent))
        answer = Wavelog.answer(sent) if callable(Wavelog.answer) else Wavelog.answer
        status, answer = answer
        data = json.dumps(answer).encode()
        self.send_response(status)
        if status == 301:
            self.send_header("Location", "/elsewhere")
        self.send_header("Content-Type", "application/json")
        # "truncated": the line drops in the middle of the answer.
        self.send_header("Content-Length", str(len(data) + (100 if answer.get("truncated") else 0)))
        self.end_headers()
        self.wfile.write(data)


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def run(server_url, answer, calls, station="7"):
    """Starts the program with the calls waiting; returns (queue, failed, requests, output)."""
    Wavelog.answer, Wavelog.seen = answer, []
    with tempfile.TemporaryDirectory() as home:
        conf = os.path.join(home, ".config", "ft8next")
        data = os.path.join(home, "data", "ft8next", "FT-8 Next")
        for d in (conf, data):
            os.makedirs(d)
        os.makedirs(os.path.join(home, "run"), mode=0o700)
        with open(os.path.join(conf, "FT-8 Next.conf"), "w") as f:
            f.write("[station]\ncall=HA5XYZ\ngrid=JN97\n[udp]\nenabled=false\n[psk]\nenabled=false\n"
                    "[clock]\nntpCheck=false\n[alerts]\nlotwMark=false\nnotify=false\n[rig]\nmodel=0\n"
                    f"[qsl]\nwavelog=true\nwavelogUrl={server_url}\nwavelogKey={KEY}\nwavelogStation={station}\n")
        env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=os.path.join(home, ".config"),
                   XDG_DATA_HOME=os.path.join(home, "data"), XDG_CACHE_HOME=os.path.join(home, "cache"),
                   XDG_RUNTIME_DIR=os.path.join(home, "run"), PULSE_SERVER="unix:/nonexistent",
                   DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent", LANG="C.UTF-8")
        for name in ("DISPLAY", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM", "http_proxy", "HTTP_PROXY"):
            env.pop(name, None)

        def lines(name):
            try:
                with open(os.path.join(data, name)) as f:
                    return [x for x in f.read().splitlines() if x]
            except FileNotFoundError:
                return []

        with open(os.path.join(data, "wavelog_pending.adi"), "w") as f:
            f.write("".join(record(c) + "\n" for c in calls))
        p = subprocess.Popen([APP, "--headless", "--web-port", str(free_port())], env=env,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(4)
        p.send_signal(signal.SIGINT)
        try:
            out, _ = p.communicate(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
            out, _ = p.communicate()
        return lines("wavelog_pending.adi"), lines("upload_failed.adi"), list(Wavelog.seen), out


server = ThreadingHTTPServer(("127.0.0.1", 0), Wavelog)
threading.Thread(target=server.serve_forever, daemon=True).start()
URL = f"http://127.0.0.1:{server.server_address[1]}"

queue, failed, seen, out = run(URL, Wavelog.answer, ["K1ABC", "G4ABC"])
check(len(seen) == 2 and not queue and not failed, f"waiting QSOs go out ({len(seen)} requests, {len(queue)} left)")
if seen:
    path, body = seen[0]
    check(path == "/index.php/api/qso" and body == {"key": KEY, "station_profile_id": "7", "type": "adif",
                                                   "string": record("K1ABC")}, "the request is what Wavelog reads")

dupe = (400, {"status": "abort", "messages": ["", "Date/Time: x Callsign: K1ABC Band: 20m  Duplicate<br>"]})
queue, failed, seen, out = run(URL, dupe, ["K1ABC"])
check(not queue and not failed, "a duplicate is done with")

refused = (400, {"status": "abort", "messages": ["", "Differing station callsign <b>X</b>: SKIPPED<br>"]})
queue, failed, seen, out = run(URL, refused, ["K1ABC"])
check(not queue and len(failed) == 1, "a refused QSO is put aside")

wrong = (401, {"status": "failed", "reason": "missing or wrong api key"})
queue, failed, seen, out = run(URL, wrong, ["K1ABC", "G4ABC"])
check(len(queue) == 2 and not failed and len(seen) == 1, "a wrong key keeps everything, asked once")

queue, failed, seen, out = run(URL, (500, {}), ["K1ABC"])
check(len(queue) == 1 and not failed, "a server error keeps the QSO")

queue, failed, seen, out = run(URL, (301, {}), ["K1ABC"])
check(len(queue) == 1 and len(seen) == 1, f"a redirect is not followed ({len(seen)} requests)")

queue, failed, seen, out = run(f"http://127.0.0.1:{free_port()}", Wavelog.answer, ["K1ABC"])
check(len(queue) == 1 and not failed, "no server: the QSO waits")

queue, failed, seen, out = run(URL, Wavelog.answer, ["K1ABC"], station="")
check(len(queue) == 1 and not seen, "without a station nothing is sent")
check(KEY not in out, "the key is not written to the terminal")

ok = (201, {"status": "created", "adif_count": 1})
queue, failed, seen, out = run(URL, lambda q: (500, {}) if "K1ABC" in q["string"] else ok, ["K1ABC", "G4ABC", "W1AW"])
check(queue == [record("K1ABC")], f"one QSO the server chokes on does not hold up the rest ({len(queue)} left)")

queue, failed, seen, out = run(URL, (502, {}), ["K1ABC", "G4ABC", "W1AW", "DL1AA", "F5AA"])
check(len(queue) == 5 and len(seen) == 3, f"a broken server is given a rest after three tries ({len(seen)} requests)")

queue, failed, seen, out = run(URL, (201, {"status": "created", "truncated": True}), ["K1ABC"])
check(len(queue) == 1 and "HTTP 201" not in out, "a cut-off answer is a lost connection, not a wrong address")

server.shutdown()
print(f"{failures} failures")
sys.exit(1 if failures else 0)
