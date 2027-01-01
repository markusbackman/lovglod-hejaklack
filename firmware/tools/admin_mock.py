#!/usr/bin/env python3
"""
Serves the admin page with a fake device behind it, for working on the UI
without a board:

    python3 tools/admin_mock.py            → http://localhost:8766/

Same files and the same JSON API as lovglod-core's portal.cpp plus src/admin.cpp. Settings, events and the
test-mode push change the fake state, so the preview reacts like the device.
Standard library only.
"""
import json
import os
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# The page itself comes with lovglod-core: what PlatformIO fetched, or a checkout of your own.
CORE = Path(os.environ["LOVGLOD_CORE"]) if "LOVGLOD_CORE" in os.environ else next(
    iter(sorted((ROOT / ".pio/libdeps").glob("*/lovglod-core"))), None)
if not CORE:
    sys.exit("lovglod-core saknas: kör pio pkg install, eller sätt LOVGLOD_CORE=<utcheckning>")
FILES = {
    "/": (CORE / "web/index.html", "text/html; charset=utf-8"),
    "/admin.css": (CORE / "web/admin.css", "text/css; charset=utf-8"),
    "/admin.js": (CORE / "web/admin.js", "text/javascript; charset=utf-8"),
    "/product.js": (ROOT / "web/product.js", "text/javascript; charset=utf-8"),
    "/life.js": (ROOT.parent / "face/js/life.js", "text/javascript; charset=utf-8"),
    "/face.js": (ROOT.parent / "face/js/face.js", "text/javascript; charset=utf-8"),
}
T0 = time.time()
THEMES = ["klassisk", "guld", "gront", "vitt", "visir"]
STATE = {
    "settings": {
        "theme": "klassisk", "customColors": False,
        "colors": {"bg": "#000000", "eye": "#FFFFFF", "mouth": "#FFD000", "mouthInside": "#124734",
                   "tongue": "#2E9E6B", "blush": "#2E9E6B", "star": "#FFD000", "heart": "#2E9E6B",
                   "accent": "#FFD000", "label": "#2E9E6B", "text": "#FFFFFF", "dim": "#7A7A7A",
                   "confetti1": "#2E9E6B", "confetti2": "#FFD000", "confetti3": "#FFFFFF"},
        "brightness": 70, "nightBrightness": 15, "sleepFrom": 23, "sleepTo": 7, "rotated": True,
        "scoreStrip": True, "goalDelayS": 35, "otaSource": "markusbackman/bjorkloven-hejaklack", "otaBeta": False,
        "debugPush": False, "name": "", "statsLevel": 2,
    },
    "eventSeq": 0, "lastEvent": "", "push": None,
}


def match():
    now = int(time.time())
    w = {
        "last": {"opp": "LHC", "home": False, "us": 3, "them": 2, "when": now - 4 * 86400,
                 "won": True, "ot": False, "so": False},
        "next": {"opp": "FHC", "home": True, "start": now + 26 * 3600},
        "table": {"pos": 3, "teams": 14, "points": 17, "played": 7, "zone": "Playoff"},
        "live": None,
    }
    if STATE["push"]:
        w["live"] = {"opp": "FHC", "home": True, **STATE["push"]}
    return w


def state():
    return {
        "title": "Hejaklack", "host": "hejaklack.local", "boots": 42, "badBoots": 0, "goalDelayMax": 180,
        "fw": "0.1.0-dev", "board": "ESP32-S3-Touch-LCD-1.46 (mock)", "name": STATE["settings"]["name"],
        "ip": "127.0.0.1", "rssi": -58, "uptime": int(time.time() - T0), "heap": 182000, "psram": 8100000,
        "time": int(time.time()), "timeSynced": True, "state": "Testläge" if STATE["push"] else "Mellan matcherna",
        "push": bool(STATE["push"]), "resetReason": "strömpåslag",
        "sensors": "touch ok · imu ok · g (0.01 -0.99 0.05) · rörelse 0.004 g · lutning 0.00 · står",
        "fps": 30, "renderUs": 2100, "pushUs": 14300, "bands": 6,
        "eventSeq": STATE["eventSeq"], "lastEvent": STATE["lastEvent"],
        "mood": "live" if STATE["push"] else "proud",
        "face": {"net": "ok", "held": False, "tilt": 0}, "match": match(), "settings": STATE["settings"],
        "ota": {"result": "Senaste versionen körs", "checkedAt": int(time.time()) - 3600, "nextInMin": 660, "onTrial": False},
        "stats": {"available": True, "code": "4821-3907", "result": "Ingen rapport skickad än"},
        "shl": {"sse": bool(STATE["push"]), "frames": 0, "reconnects": 0, "httpErrors": 0, "error": ""},
    }


class H(BaseHTTPRequestHandler):
    def _send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else body.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path in FILES:
            path, ctype = FILES[self.path]
            return self._send(200, path.read_bytes(), ctype)
        if self.path == "/api/state":
            return self._send(200, json.dumps(state()))
        if self.path == "/api/debug":
            return self._send(200, "Hejaklack mock\nInga riktiga mätvärden här.", "text/plain; charset=utf-8")
        self._send(404, "404", "text/plain")

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        body = json.loads(self.rfile.read(n) or b"{}")
        s = STATE["settings"]
        if self.path == "/api/settings":
            for k, v in body.items():
                if k == "colors":
                    s["colors"].update(v)
                elif k in s:
                    s[k] = v
            return self._send(200, json.dumps({"ok": True, "msg": "Sparat"}))
        if self.path == "/api/event":
            STATE["eventSeq"] += 1
            STATE["lastEvent"] = body.get("name", "")
            return self._send(200, json.dumps({"ok": True}))
        if self.path == "/api/push":
            if not s["debugPush"]:
                return self._send(404, "Testläget är av", "text/plain; charset=utf-8")
            STATE["push"] = None if body.get("end") else body.get("live")
            return self._send(200, json.dumps({"ok": True}))
        if self.path in ("/api/refresh", "/api/ota/check", "/api/restart", "/api/forget", "/api/stats/send", "/api/netcheck"):
            return self._send(200, json.dumps({"ok": True, "msg": "Klart (mock)"}))
        self._send(404, "404", "text/plain")

    def log_message(self, fmt, *args):
        sys.stderr.write("[mock] " + fmt % args + "\n")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8766
    print(f"admin mock on http://localhost:{port}/")
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
