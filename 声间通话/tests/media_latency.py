"""Time decoded audio at the far bridge while two video streams are active."""
import statistics
import sys
import time
from contextlib import ExitStack
from pathlib import Path

from loopback import Client, connect
from video_loopback import wait_for


def main():
    with ExitStack() as stack:
        clients = []
        for _ in range(2):
            client = Client(str(Path(sys.argv[1]).resolve()))
            stack.callback(client.close)
            clients.append(client)
            client.cmd("camera")
            wait_for(client, lambda d: d["localContrast"] > 5)
        a, b = clients
        start = time.perf_counter()
        connect(a, b)
        print("Dial to answer (automated), ms:", round((time.perf_counter() - start) * 1000), flush=True)
        for client in clients:
            client.cmd("attachProbe")
        delays = []
        for i in range(16):
            source, target = (a, b) if i % 2 == 0 else (b, a)
            time.sleep(.55)
            target.cmd("listen")
            source.cmd("tone")
            sent = wait_for(source, lambda d: d["sentUs"] > 0, 3)
            heard = wait_for(target, lambda d: d["receivedUs"] > 0, 3)
            delay = (heard["receivedUs"] - sent["sentUs"]) / 1000
            assert delay >= 0, (sent, heard)
            delays.append(delay)
            print(f"{i+1}: {delay:.1f} ms, jitter buffer {heard['jbMs']} ms, "
                  f"remote contrast {heard['remoteContrast']}, lost {heard['lost']}", flush=True)
        print(f"Audio bridge to bridge: median {statistics.median(delays):.1f} ms, "
              f"max {max(delays):.1f} ms, codec {heard.get('codec')}", flush=True)
        assert statistics.median(delays) < 100 and max(delays) < 200, delays
        for client in clients:
            data = client.cmd("poll")
            assert data["remoteContrast"] > 5 and data["videoRx"] > 10, data
        a.cmd("end")
        b.until("Idle")


if __name__ == "__main__":
    main()
