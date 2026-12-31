"""Verify the local UDP port preference using isolated Qt settings."""
import os
import socket
import sys
import tempfile
from contextlib import ExitStack
from pathlib import Path

from loopback import Client, connect
from registration_loopback import registration, receive, respond


def main():
    exe = str(Path(sys.argv[1]).resolve())
    with ExitStack() as stack:
        os.environ["SHENGJIAN_TEST_SETTINGS"] = stack.enter_context(tempfile.TemporaryDirectory())
        server = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        server.bind(("127.0.0.1", 0))
        server.settimeout(6)
        server_port = server.getsockname()[1]
        a = Client(exe)
        stack.callback(a.close)
        a.cmd("portSettings")
        for value in ("0", "65536", "abc"):
            result = a.cmd("applyPort " + value)
            assert result["local"] == a.local and "65535" in result["feedback"], result
        busy = a.cmd(f"applyPort {server_port}")
        assert busy["local"] == a.local and "占用" in busy["feedback"], busy
        a.cmd("portSettings")
        a.cmd("accountSettings")
        a.cmd(f"account 127.0.0.1:{server_port} 1001 test-a")
        registration(server, a, "1001", "test-a")
        a.cmd("camera")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as free:
            free.bind(("127.0.0.1", 0))
            port = free.getsockname()[1]
        a.cmd("portSettings")
        result = a.cmd(f"applyPort {port}")
        address = f"127.0.0.1:{port}"
        assert result["local"] == address and result["cameraOn"], result
        # Discard any deregistration sent by the previous endpoint.
        while True:
            request, peer = receive(server, "REGISTER ")
            if peer[1] == port:
                break
        assert f"127.0.0.1:{port}" in request and f"REGISTER sip:127.0.0.1:{server_port} " in request
        respond(server, request, peer, "200 OK", ["Expires: 120"])
        a.until("Idle", registration=f"已注册 · 1001 @ 127.0.0.1:{server_port}")
        a.local = address
        b = Client(exe)
        stack.callback(b.close)
        assert b.local != address and "占用" in b.first["feedback"], b.first
        connect(b, a)
        assert not a.cmd("poll")["portEnabled"]
        a.cmd("end")
        b.until("Idle")
        a.until("Idle", portEnabled=True)
        a.close()
        restarted = Client(exe)
        stack.callback(restarted.close)
        assert restarted.local == address, restarted.first
        print("PASS: invalid/busy ports, rebinding, SIP registration, preview, "
              "startup fallback, direct call, in-call lock and saved port.")


if __name__ == "__main__":
    main()
