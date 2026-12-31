"""Run two real clients against a loopback SIP registrar and a one-call test proxy."""
import argparse
import hashlib
import re
import socket
import select
import time
from contextlib import ExitStack
from pathlib import Path

from loopback import Client, connect
from video_loopback import wait_for


def header(packet, name):
    match = re.search(r"^" + re.escape(name) + r":[ \t]*([^\r\n]+)", packet, re.I | re.M)
    assert match, name
    return match[1]


def receive(sock, prefix):
    until = time.monotonic() + 8
    while time.monotonic() < until:
        data, peer = sock.recvfrom(65535)
        packet = data.decode("utf-8")
        if packet.startswith(prefix):
            return packet, peer
    raise AssertionError(prefix)


def respond(sock, request, peer, status, extra):
    lines = ["SIP/2.0 " + status]
    for name in ("Via", "From", "To", "Call-ID", "CSeq"):
        value = header(request, name)
        if name == "To" and ";tag=" not in value:
            value += ";tag=registrar"
        lines.append(name + ": " + value)
    lines.extend([*extra, "Content-Length: 0", "", ""])
    sock.sendto("\r\n".join(lines).encode(), peer)


def registration(sock, client, number, password, *, valid=True, remove=False):
    client.cmd("registerAccount")
    request, peer = receive(sock, "REGISTER ")
    realm, nonce = "voice.test", "test-challenge"
    if "\r\nAuthorization:" not in request:
        respond(sock, request, peer, "401 Unauthorized", [
            f'WWW-Authenticate: Digest realm="{realm}", nonce="{nonce}", algorithm=MD5, qop="auth"'])
        request, peer = receive(sock, "REGISTER ")
    auth = header(request, "Authorization")
    fields = {key: (quoted or bare) for key, quoted, bare in
              re.findall(r'(\w+)=(?:"([^"]*)"|([^,\s]+))', auth)}
    assert fields["username"] == number and fields["realm"] == realm and fields["nonce"] == nonce
    assert request.split()[1] == fields["uri"]

    def md5(value):
        return hashlib.md5(value.encode()).hexdigest()

    expected = md5(":".join([md5(f"{number}:{realm}:{password}"), nonce, fields["nc"],
                             fields["cnonce"], "auth", md5("REGISTER:" + fields["uri"])]))
    assert (fields["response"] == expected) == valid
    contact = header(request, "Contact")
    expires = re.search(r"(?:;expires=|^Expires:\s*)(\d+)", request, re.I | re.M)
    assert expires and (int(expires[1]) == 0) == remove
    if valid:
        respond(sock, request, peer, "200 OK", ["Contact: " + contact.split(";expires=")[0]
                + (";expires=0" if remove else ";expires=120"), "Expires: " + ("0" if remove else "120")])
    else:
        respond(sock, request, peer, "403 Forbidden", [])
    deadline = time.monotonic() + 5
    marker = ("分机已注销" if remove else "已注册 · " + number) if valid else "认证失败"
    while marker not in client.cmd("poll")["registration"]:
        assert time.monotonic() < deadline, marker
        time.sleep(.05)
    return re.search(r"<([^>]+)>", contact)[1], peer


def check_video_call(a, b, seconds):
    for client in (a, b):
        client.until("Connected", microphone=True, playback=True)
        decoded = wait_for(client, lambda d: d["remoteContrast"] > 5 and d.get("videoRx", 0) > 3, 4)
        print("Numbered call:", decoded["codec"], "remote contrast", decoded["remoteContrast"], flush=True)
    start = time.monotonic()
    previous = {}
    for target in sorted({t for t in (20, 22, 33, 36, 60, seconds) if 0 < t <= seconds}):
        while time.monotonic() - start < target:
            for client in (a, b):
                data = client.cmd("poll")
                assert data["state"] == "Connected" and data["remoteContrast"] > 5, data
            time.sleep(.25)
        for client in (a, b):
            data = client.cmd("poll")
            audio, video = previous.get(client, (0, 0))
            assert data["rx"] > audio and data["videoRx"] > video, data
            previous[client] = data["rx"], data["videoRx"]
        print("Connected at", target, "s, audio/video RTP received:", list(previous.values()), flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("--seconds", type=int, default=0)
    parser.add_argument("--ring-seconds", type=int, default=0)
    parser.add_argument("--mismatched-contact", action="store_true")
    parser.add_argument("--hold-ack", type=int, default=0,
                        help="Delay forwarding the ACK to exercise the callee's ringing timer")
    args = parser.parse_args()
    with ExitStack() as stack:
        sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        sock.bind(("127.0.0.1", 0))
        sock.settimeout(8)
        server = "127.0.0.1:" + str(sock.getsockname()[1])
        a = Client(str(args.exe.resolve()))
        stack.callback(a.close)
        b = Client(str(args.exe.resolve()))
        stack.callback(b.close)
        assert "先注册" in a.cmd("dial 1002")["status"]
        for client in (a, b):
            client.cmd("accountSettings")
        a.cmd(f"account {server} 1001 wrong")
        registration(sock, a, "1001", "test-a", valid=False)
        connect(a, b)
        a.cmd("end")
        for client in (a, b):
            client.until("Idle")
        a.cmd(f"account {server} 1001 test-a")
        registration(sock, a, "1001", "test-a")
        b.cmd(f"account {server} 1002 test-b")
        contact, callee = registration(sock, b, "1002", "test-b")
        for client in (a, b):
            client.cmd("camera")
            wait_for(client, lambda d: d["localContrast"] > 5)
        a.cmd("dial 1002")
        invite, caller = receive(sock, "INVITE ")
        assert invite.startswith(f"INVITE sip:1002@{server} SIP/2.0\r\n")
        assert re.search(r"sip:1001@127\.0\.0\.1(?:[:;>]|$)", header(invite, "From"))
        via = f"Via: SIP/2.0/UDP {server};branch=z9hG4bK-testproxy\r\n"
        forwarded = f"INVITE {contact} SIP/2.0\r\n" + via + invite.split("\r\n", 1)[1]
        sock.sendto(forwarded.encode(), callee)
        b.until("Incoming")
        for code in (180, 200):
            reply, _ = receive(sock, f"SIP/2.0 {code} ")
            assert "branch=z9hG4bK-testproxy" in header(reply, "Via")
            # The callee may append a received parameter to our top Via.
            reply = re.sub(r"^Via:[^\r\n]+\r\n", "", reply, count=1, flags=re.I | re.M)
            if args.mismatched_contact and code == 200:
                # Advertise a second loopback IP with no SIP listener there.
                # A correct ACK must go through the registered test switch.
                reply = re.sub(r"^Contact:[^\r\n]+", f"Contact: <sip:1002@127.0.0.2:{sock.getsockname()[1]};transport=udp>",
                               reply, flags=re.I | re.M)
                reply = reply.replace("\r\n", "\r\nServer: FreeSWITCH-mod_sofia/test\r\n", 1)
            sock.sendto(reply.encode(), caller)
            if code == 180:
                a.until("Ringing")
                time.sleep(args.ring_seconds)
                b.cmd("accept")
        if args.mismatched_contact:
            start = time.monotonic()
            repeats = 0
            while True:
                if select.select([sock], [], [], .15)[0]:
                    packet, peer = sock.recvfrom(65535)
                    if packet.startswith(b"ACK ") and peer == caller:
                        if time.monotonic() - start < args.hold_ack:
                            continue
                        print("ACK arrived at registered switch", flush=True)
                        sock.sendto(b"ACK " + contact.encode() + b" " + packet.split(b" ", 2)[2], callee)
                        break
                    if peer == callee and packet.startswith(b"SIP/2.0 200"):
                        repeats += 1
                        sock.sendto(reply.encode(), caller)
                state = b.cmd("poll")
                elapsed = time.monotonic() - start
                if 3 < elapsed < args.hold_ack:
                    caller_state = a.cmd("poll")
                    assert caller_state["remoteContrast"] > 5 and state["videoRx"] > 0, (caller_state, state)
                if state["state"] == "Idle" or elapsed > 40:
                    raise AssertionError((round(elapsed, 2), "s since answer, no ACK", repeats,
                                          "retransmits", state["status"], a.cmd("poll")["status"]))
        check_video_call(a, b, args.seconds)
        b.cmd("end")
        for client in (a, b):
            client.until("Idle")
        registration(sock, a, "1001", "test-a", remove=True)
        assert "先注册" in a.cmd("dial 1002")["status"]
        connect(b, a)
        b.cmd("end")
        for client in (a, b):
            client.until("Idle")
        registration(sock, b, "1002", "test-b", remove=True)
        print("PASS: digest challenge, bad password, retry, two registered extensions, "
              "numbered call, deregistration and independent IP calling.")


if __name__ == "__main__":
    main()
