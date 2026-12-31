"""Usage: python tests/loopback.py build/Release/phone_driver.exe [--hardware]"""
import argparse
import json
import os
from pathlib import Path
from queue import Queue
import subprocess
from threading import Thread
import time
import ctypes

class Client:
    def __init__(self, exe, hardware=False, physical_camera=False):
        args = [exe] + (["--hardware"] if hardware else []) + (["--physical-camera"] if physical_camera else [])
        self.process = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, env=dict(os.environ, QT_QPA_PLATFORM="offscreen"))
        self.results = Queue()
        def read():
            for line in self.process.stdout:
                if line.startswith(b"RESULT "):
                    self.results.put(json.loads(line[7:]))
            self.results.put(None)
        Thread(target=read, daemon=True).start()
        self.first = self.receive()
        assert self.first["state"] == "Idle", self.first
        self.local = self.first["local"]

    def receive(self):
        data = self.results.get(timeout=12)
        if data is None:
            raise RuntimeError(f"Client exited: {self.process.poll()}")
        return data

    def cmd(self, command):
        self.process.stdin.write((command + "\n").encode())
        self.process.stdin.flush()
        return self.receive()

    def until(self, state, timeout=8, **fields):
        deadline = time.monotonic() + timeout
        while True:
            data = self.cmd("poll")
            if data["state"] == state and all(data.get(k) == v for k, v in fields.items()):
                return data
            if time.monotonic() >= deadline:
                raise AssertionError((state, fields, data))
            time.sleep(.06)

    def close(self):
        if self.process.poll() is None:
            self.cmd("quit")
            assert self.process.wait(timeout=10) == 0

def ring(caller, callee):
    data = caller.cmd("dial " + callee.local)
    assert data["state"] != "Idle", data
    callee.until("Incoming")
    caller.until("Ringing")

def connect(caller, callee):
    ring(caller, callee)
    callee.cmd("accept")
    for client in [caller, callee]:
        client.until("Connected", microphone=True, playback=True)

def main():
    # Missing test dependencies must report an exit status instead of showing a Windows loader dialog.
    ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002)
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("--hardware", action="store_true", help="Use default Windows audio on the first client")
    parser.add_argument("--shots", type=Path, help="Save idle, incoming and connected windows here")
    args = parser.parse_args()
    clients = []
    try:
        for real in [args.hardware, False]:
            clients.append(Client(str(args.exe.resolve()), real))
        a, b = clients
        if args.shots:
            args.shots.mkdir(parents=True, exist_ok=True)
            a.cmd(f"shot {args.shots}/idle.png")
        assert "地址格式" in a.cmd("dial invalid:0")["status"]
        assert "本机地址" in a.cmd("dial " + a.local)["status"]
        ring(a, b)
        if args.shots:
            b.cmd(f"shot {args.shots}/incoming.png")
        b.cmd("end")
        assert "拒接" in a.until("Idle")["status"]
        ring(b, a)
        b.cmd("end")
        a.until("Idle")
        b.until("Idle")
        connect(a, b)
        start = time.monotonic()
        if args.shots:
            a.cmd(f"shot {args.shots}/connected.png")
        a.cmd("mute")
        a.until("Connected", muted=True, microphone=False, playback=True)
        b.until("Connected", muted=False, microphone=True, playback=True)
        a.cmd("mute")
        a.until("Connected", muted=False, microphone=True, playback=True)
        while time.monotonic() - start < 61:
            for client in clients:
                client.until("Connected")
            time.sleep(.4)
        for client in clients:
            data = client.cmd("poll")
            assert data["rx"] > 1000 and data["tx"] > 1000, data
            assert not data["clock"].startswith("00:"), data
            print(client.local, "clock", data["clock"], "RTP rx", data["rx"], "tx", data["tx"], flush=True)
        b.cmd("end")
        for client in clients:
            client.until("Idle")
        connect(b, a)
        a.cmd("end")
        for client in clients:
            client.until("Idle")
        print("PASS: invalid/self address, reject, cancel, answer, 61s RTP, mute routing, hang up and reverse redial.")
    finally:
        for client in clients:
            client.close()

if __name__ == "__main__":
    main()

