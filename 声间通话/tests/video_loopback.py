"""Verify local preview separately from received, decoded RTP video."""
import argparse
import ctypes
import os
from pathlib import Path
import time
from loopback import Client, connect

def wait_for(client, condition, timeout=12):
    deadline = time.monotonic() + timeout
    while True:
        data = client.cmd("poll")
        if condition(data):
            return data
        if time.monotonic() > deadline:
            raise AssertionError(data)
        time.sleep(.1)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("--physical-camera", action="store_true", help="Use the first machine's real camera on loopback")
    parser.add_argument("--codec", choices=["H264", "VP8", "H263-1998"])
    parser.add_argument("--hardware", action="store_true", help="Open the first machine's default audio devices")
    args = parser.parse_args()
    if args.codec:
        os.environ["SHENGJIAN_TEST_CODEC"] = args.codec
    ctypes.windll.kernel32.SetErrorMode(3)
    exe = str(args.exe.resolve())
    clients = []
    try:
        for physical in [args.physical_camera, False]:
            clients.append(Client(exe, hardware=args.hardware and not clients, physical_camera=physical))
        a, b = clients
        assert a.first["cameras"] and b.first["cameras"], (a.first, b.first)
        a.cmd("camera")
        preview = wait_for(a, lambda d: d["cameraOn"] and d["localContrast"] > 5)
        assert preview["state"] == "Idle" and preview["remoteContrast"] == -1
        print("Local preview before dial:", preview["videoNotice"], preview["localContrast"], flush=True)
        start = time.monotonic()
        connect(a,b)
        ab = wait_for(b, lambda d: d["remoteContrast"] > 5 and d.get("videoRx",0) > 3, 4)
        print("Dial to first decoded picture (ms):", round((time.monotonic()-start)*1000), ab["codec"], flush=True)
        assert ab["codec"] == (args.codec or "H264") and not ab["cameraOn"], ab
        assert a.cmd("poll")["remoteContrast"] == -1
        start = time.monotonic()
        b.cmd("camera")
        ba = wait_for(a, lambda d: d["remoteContrast"] > 5 and d.get("videoRx",0) > 3, 4)
        print("Camera on to first reverse picture (ms):", round((time.monotonic()-start)*1000), flush=True)
        print("Both decoders produced visible frames:", ab["remoteContrast"], ba["remoteContrast"], flush=True)
        a.cmd("camera")
        off = wait_for(b, lambda d: d["remoteContrast"] == -1)
        assert a.cmd("poll")["localContrast"] == -1
        time.sleep(1.3)
        later = b.cmd("poll")
        assert later["videoRx"] <= off["videoRx"] + 1 and later["rx"] > off["rx"] + 20, (off,later)
        assert later["state"] == "Connected" and a.cmd("poll")["remoteContrast"] > 5
        a.cmd("camera")
        wait_for(b, lambda d: d["remoteContrast"] > 5 and d["videoRx"] > later["videoRx"]+3, 4)
        a.cmd("end")
        for c in clients:
            ended = c.until("Idle")
            assert not ended["cameraOn"] and ended["localContrast"] == -1 and ended["remoteContrast"] == -1
        connect(b,a)
        for c in clients:
            assert not c.cmd("poll")["cameraOn"]
        b.cmd("end")
        a.until("Idle")
        print("PASS: preview, negotiated codec, two-way decoded video, camera pause/resume, ongoing audio, redial.")
    finally:
        for c in clients:
            c.close()

if __name__ == "__main__":
    main()
