#!/usr/bin/env python3
"""Thumpsten - test of the mobile page in Firefox, without a window nor a sound (test tool, not shipped).
    web/browser_test.py [DIR]     from the root of the repository, after web/build.sh; DIR: screenshots
Fingers simulated through Marionette (the remote control of Firefox).
Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later"""
import base64
import json
import os
import socket
import subprocess
import sys
import tempfile
import time

PAGE = "file://" + os.path.abspath("bin/web/thumpsten.html")
PORT = 2829
PREFS = {"marionette.port": PORT, "media.volume_scale": "0.0", "media.autoplay.default": 5,   # sound blocked before a touch
         "media.autoplay.blocking_policy": 0, "dom.w3c_touch_events.enabled": 1}


class Firefox:
    def __init__(self, profile):
        with open(os.path.join(profile, "user.js"), "w") as f:
            f.writelines("user_pref(%s, %s);\n" % (json.dumps(k), json.dumps(v)) for k, v in PREFS.items())
        self.process = subprocess.Popen(["firefox", "--headless", "--marionette", "--no-remote", "--profile", profile],
                                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.count = 0
        for _ in range(60):
            try:
                self.socket = socket.create_connection(("127.0.0.1", PORT))
                break
            except OSError:
                time.sleep(0.5)
        self.receive()
        self.command("WebDriver:NewSession")
        self.command("WebDriver:Navigate", url=PAGE)

    def receive(self):
        head = b""
        while not head.endswith(b":"):
            head += self.socket.recv(1)
        data = b""
        while len(data) < int(head[:-1]):
            data += self.socket.recv(int(head[:-1]) - len(data))
        return json.loads(data)

    def command(self, name, **args):
        self.count += 1
        message = json.dumps([0, self.count, name, args]).encode()
        self.socket.sendall(b"%d:%s" % (len(message), message))
        _, _, error, result = self.receive()
        if error:
            raise RuntimeError(error["message"])
        return result

    def js(self, script):
        return self.command("WebDriver:ExecuteScript", script=script, args=[])["value"]

    def size(self, w, h):   # of the page; Firefox goes no narrower than 500
        self.command("WebDriver:SetWindowRect", width=w, height=h)
        iw, ih = self.js("return [innerWidth, innerHeight]")
        self.command("WebDriver:SetWindowRect", width=2 * w - iw, height=2 * h - ih)
        time.sleep(0.5)

    def touch(self, selector, drag=0, at=0.5):   # the place: a fraction of the width
        x, y = self.js("const r = document.querySelector(%s).getBoundingClientRect();"
                       "return [r.x + r.width * %f, r.y + r.height / 2]" % (json.dumps(selector), at))
        moves = [{"type": "pointerMove", "x": int(x + d), "y": int(y), "duration": 50} for d in ((0, drag / 5, drag) if drag else (0,))]
        self.command("WebDriver:PerformActions", actions=[{
            "type": "pointer", "id": "finger", "parameters": {"pointerType": "touch"},
            "actions": [moves[0], {"type": "pointerDown", "button": 0}, *moves[1:], {"type": "pause", "duration": 60},
                        {"type": "pointerUp", "button": 0}]}])

    def heard(self):   # the level moves
        levels = set()
        for _ in range(20):
            levels.add(self.js("return document.getElementById('level').style.transform"))
            time.sleep(0.02)
        return len(levels) > 3

    def screenshot(self, path):
        with open(path, "wb") as f:
            f.write(base64.b64decode(self.command("WebDriver:TakeScreenshot", full=False)["value"]))

    def close(self):
        self.process.terminate()
        self.process.wait(20)


def main():
    failures = 0

    def check(ok, what):
        nonlocal failures
        failures += not ok
        print("%s  %s" % ("ok  " if ok else "FAIL", what))

    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        f = Firefox(profile)
        try:
            f.size(500, 844)
            time.sleep(1.5)
            text = lambda s: f.js("return document.querySelector(%s).textContent" % json.dumps(s))
            check("450 ms" in text("#info"), "the kick is drawn")
            f.touch("#pad")
            check(f.heard(), "first touch: a kick")
            f.touch("#play")
            time.sleep(1)
            check(text("#play") == "Stop" and f.heard(), "PLAY: the loop")
            f.touch("#play")
            length = "#panel > :nth-child(8)"
            f.touch(length, drag=80, at=0.3)
            check(text(length + " output") not in ("450 ms", "off"), "a bar dragged")
            f.touch(length, at=0.95)
            f.js("document.activeElement.value = '333'; document.activeElement.blur()")
            check(text(length + " output") == "333 ms", "a value typed")
            f.js("document.getElementById('random').click(); document.getElementById('undo').click()")
            check(text(length + " output") == "333 ms", "RANDOM, then undo")
            f.touch("#tempo .bar", drag=50)
            tempo = text("#tempo output")
            time.sleep(0.6)
            f.command("WebDriver:Navigate", url=PAGE)
            time.sleep(1.5)
            check(tempo != "150" and text("#tempo output") == tempo and text(length + " output") == "333 ms", "kept after a reload")
            if len(sys.argv) > 1:
                f.screenshot(os.path.join(sys.argv[1], "portrait.png"))
                f.size(844, 390)
                f.screenshot(os.path.join(sys.argv[1], "landscape.png"))
        finally:
            f.close()
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
