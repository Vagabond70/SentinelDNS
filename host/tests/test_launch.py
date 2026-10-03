"""Smoke test for host/launch.py: spawns the real core, pushes the shipped policy,
and checks that DNS filtering actually happens. Skips if the binary is missing.

    python3 host/tests/test_launch.py
"""
from __future__ import annotations

import pathlib
import shutil
import signal
import socket
import struct
import subprocess
import sys
import time

REPO = pathlib.Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(REPO))

LAUNCH_PORT = 15399


def find_binary() -> str | None:
    for candidate in ("build/core/sentineldns-core", "build/core/sentineldns-core.exe"):
        if (REPO / candidate).exists():
            return str(REPO / candidate)
    return shutil.which("sentineldns-core")


def free_udp_port(preferred: int) -> int:
    for port in (preferred, preferred + 1, preferred + 2):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            try:
                s.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    raise AssertionError("no free UDP port for the test")


def ask(port: int, domain: str, qid: int, timeout: float = 10.0) -> int:
    qname = b"".join(bytes([len(p)]) + p.encode() for p in domain.split(".")) + b"\x00"
    packet = struct.pack(">HHHHHH", qid, 0x0100, 1, 0, 0, 0) + qname + struct.pack(">HH", 1, 1)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(timeout)
        s.sendto(packet, ("127.0.0.1", port))
        data, _ = s.recvfrom(4096)
    return struct.unpack(">H", data[2:4])[0] & 0x000F


def main() -> None:
    binary = find_binary()
    if not binary:
        print("SKIP: sentineldns-core not built")
        return

    port = free_udp_port(LAUNCH_PORT)
    launcher = subprocess.Popen(
        [sys.executable, "-m", "host.launch", "--port", str(port), "--core", binary],
        cwd=str(REPO), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    try:
        deadline = time.time() + 20
        ready = False
        while time.time() < deadline and launcher.poll() is None:
            try:
                if ask(port, "example.com", 1, timeout=1.0) in (0, 5):
                    ready = True
                    break
            except (socket.timeout, ConnectionRefusedError, OSError):
                time.sleep(0.3)
        assert ready, "launcher did not start serving DNS within 20s"

        assert ask(port, "github.com", 2) == 0, "allowlisted developer site was not allowed"
        assert ask(port, "uidai.gov.in", 3) == 0, "government suffix rule did not match"
        assert ask(port, "wireshark.org", 4) == 0, "networking site was not allowed"
        # YouTube and Instagram are whole-domain allowances: DNS cannot select a
        # topic within one hostname, so the user gets the full domain.
        assert ask(port, "youtube.com", 5) == 0, "YouTube was explicitly allowed but did not resolve"
        assert ask(port, "googlevideo.com", 6) == 0, "YouTube stream host did not resolve"
        assert ask(port, "instagram.com", 7) == 0, "Instagram was explicitly allowed but did not resolve"
        # Platforms that are still not allowlisted must stay blocked.
        assert ask(port, "netflix.com", 8) == 5, "streaming site was not refused"
        assert ask(port, "facebook.com", 9) == 5, "social site was not refused"
        print("ok   launcher serves DNS and enforces the shipped policy")
    finally:
        launcher.send_signal(signal.SIGINT)
        try:
            launcher.wait(timeout=15)
        except subprocess.TimeoutExpired:
            launcher.kill()
            launcher.wait(timeout=5)
    assert launcher.returncode == 0, f"launcher exited {launcher.returncode}, expected 0"
    print("ok   launcher shut down cleanly on SIGINT")
    print("all launcher checks passed")


if __name__ == "__main__":
    main()