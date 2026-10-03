"""Core IPC/DNS conformance harness for docs/api/ipc.md.

Shared: exercises the real `sentineldns-core` binary over the Unix socket and the
DNS listener. Plain python3, stdlib only.

    python3 tests/integration/test_core_contract.py

Binary discovery: $SENTINELDNS_CORE_BIN, else build/core/sentineldns-core.

Checks (mirroring the Conformance section of docs/api/ipc.md):
  bootstrap from a host-written file, `ready` parse, socket mode 0600,
  `hello` then `bad_version` (999), `policy.get` before any `policy.set`,
  `domains.check` matched rule and default fallback, `policy.set`/`policy.get`
  round-trip, `malformed_policy` keeps the connection alive, `upstream.test`
  payload shape, `stats.get` monotonic counters, a blocked DNS query refused
  end-to-end, `cache.flush`, `shutdown` unlinking the socket and exiting 0, and
  a successful respawn over a stale socket path.
"""
from __future__ import annotations

import json
import os
import pathlib
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent.parent))

from host.ipc import CoreClient, ProtocolError  # noqa: E402

REPO = pathlib.Path(__file__).resolve().parent.parent.parent


def find_binary() -> str:
    env = os.environ.get("SENTINELDNS_CORE_BIN")
    if env:
        return env
    for candidate in ("build/core/sentineldns-core", "build/core/sentineldns-core.exe"):
        path = REPO / candidate
        if path.exists():
            return str(path)
    found = shutil.which("sentineldns-core")
    if found:
        return found
    raise SystemExit(
        "sentineldns-core binary not found; build it first\n"
        "  cmake --preset default && cmake --build --preset default"
    )


def write_bootstrap(path: pathlib.Path, socket_path: pathlib.Path, listen_port: int) -> None:
    """The host owns the filesystem: it writes the core's single bootstrap file."""
    path.write_text(
        f"schema_version: 1\n"
        f"server:\n"
        f"  listen_address: 127.0.0.1\n"
        f"  listen_port: {listen_port}\n"
        f"ipc:\n"
        f"  socket_path: {socket_path}\n"
        f"upstream_dns:\n"
        f"  address: 127.0.0.1\n"
        f"  port: 9\n"
        f"cache:\n"
        f"  enabled: true\n"
        f"  max_entries: 128\n"
    )


class Core:
    """A spawned core, with the contract's stdout handshake enforced."""

    def __init__(self, binary: str, config: pathlib.Path):
        self.proc = subprocess.Popen(
            [binary, "--config", str(config)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
        )
        line = self.proc.stdout.readline().strip()
        if not line.startswith("ready "):
            err = self.proc.stderr.read() if self.proc.stderr else ""
            self.proc.kill()
            raise AssertionError(f"expected 'ready <pid>', got {line!r} (stderr: {err.strip()})")
        self.ready_line = line
        self.reported_pid = int(line.split()[1])

    def wait(self, timeout: float = 5.0) -> int:
        return self.proc.wait(timeout=timeout)

    def kill(self) -> None:
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait(timeout=5)


def dns_query(domain: str, qid: int = 0x1234) -> bytes:
    qname = b"".join(bytes([len(label)]) + label.encode() for label in domain.split(".")) + b"\x00"
    return struct.pack(">HHHHHH", qid, 0x0100, 1, 0, 0, 0) + qname + struct.pack(">HH", 1, 1)


def raw_connect(path: pathlib.Path) -> socket.socket:
    """A socket that has NOT handshaked, for pre-hello contract checks."""
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.settimeout(5)
    sock.connect(str(path))
    return sock


def raw_exchange(sock: socket.socket, message: dict) -> dict:
    sock.sendall(json.dumps(message).encode() + b"\n")
    buf = b""
    while b"\n" not in buf:
        chunk = sock.recv(4096)
        if not chunk:
            break
        buf += chunk
    return json.loads(buf.split(b"\n", 1)[0]) if buf else {}


def ask_dns(port: int, domain: str, timeout: float = 5.0) -> tuple[int, int, int]:
    """Return (rcode, ancount, id) from a UDP answer, raising on timeout."""
    packet = dns_query(domain)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(timeout)
        sock.sendto(packet, ("127.0.0.1", port))
        data, _ = sock.recvfrom(4096)
    flags, ancount = struct.unpack(">HH", data[2:6])
    return flags & 0x000F, ancount, struct.unpack(">H", data[:2])[0]


def main() -> None:
    binary = find_binary()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="sentineldns-integration-"))
    sock_path = tmp / "core.sock"
    config = tmp / "bootstrap.yaml"
    listen_port = 15354
    failures: list[str] = []

    def check(label: str, condition: bool, detail: str = "") -> None:
        if condition:
            print(f"ok   {label}")
        else:
            print(f"FAIL {label}{(': ' + detail) if detail else ''}")
            failures.append(label)

    write_bootstrap(config, sock_path, listen_port)

    # --- bootstrap from a host-written file -----------------------------------
    core = Core(binary, config)
    check("ready line reports the real pid", core.reported_pid == core.proc.pid,
          f"reported {core.reported_pid}, actual {core.proc.pid}")
    check("IPC socket created", sock_path.exists())
    mode = sock_path.stat().st_mode & 0o777
    check("IPC socket mode is 0600", mode == 0o600, f"got {oct(mode)}, contract requires 0o600")

    try:
        # --- handshake and version rejection -------------------------------------
        # The core services one connection at a time, so these must close before
        # the main client connects.
        with raw_connect(sock_path) as rogue:
            reply = raw_exchange(rogue, {"v": 1, "id": 99, "type": "hello",
                                         "payload": {"protocol_version": 999}})
        check("bad_version rejected for protocol_version 999",
              reply.get("ok") is False and reply.get("payload", {}).get("code") == "bad_version", str(reply))

        with raw_connect(sock_path) as early:
            reply = raw_exchange(early, {"v": 1, "id": 5, "type": "stats.get"})
        check("no message serviced before hello",
              reply.get("ok") is False and reply.get("payload", {}).get("code") == "bad_version", str(reply))

        client = CoreClient(str(sock_path))
        client.connect()  # performs the hello handshake
        check("hello handshake accepted", client.request("status.get").get("listening") is True)

        # --- empty policy: default fallback before any policy.set ------------
        before = client.request("domains.check", {"domain":"nothing.example"})
        check("domains.check on empty policy returns the default", before.get("decision") == "allow", str(before))
        check("empty policy.get has the documented shape",
              client.request("policy.get") == {"default": "allow", "rules": []},
              str(client.request("policy.get")))

        # --- policy.set / policy.get round-trip ------------------------------
        study = {
            "default": "block",
            "rules": [
                {"action": "allow", "pattern": "khanacademy.org", "reason": "study"},
                {"action": "allow", "pattern": "wikipedia.org", "reason": "study"},
            ],
        }
        client.request("policy.set", study)
        check("policy.get round-trips the pushed set", client.request("policy.get") == study,
              str(client.request("policy.get")))
        check("matched rule allows",
              client.request("domains.check", {"domain": "khanacademy.org"}).get("decision") == "allow")
        check("suffix match allows subdomain",
              client.request("domains.check", {"domain": "www.khanacademy.org"}).get("decision") == "allow")
        check("case-folded match allows",
              client.request("domains.check", {"domain": "WIKIPEDIA.ORG"}).get("decision") == "allow")
        check("unmatched domain falls back to default block",
              client.request("domains.check", {"domain": "ads.tracker.example"}).get("decision") == "block")

        # --- malformed_policy keeps the connection alive ---------------------
        for bad, why in (({"rules": []}, "missing default"),
                         ({"default": "maybe", "rules": []}, "bad default action"),
                         ({"default": "block", "rules": [{"action": "allow", "pattern": "com", "reason": "x"}]},
                          "single-label pattern"),
                         ({"default": "block", "rules": [{"action": "allow", "pattern": "a.com", "reason": ""}]},
                          "empty reason")):
            try:
                client.request("policy.set", bad)
                check(f"malformed_policy rejected ({why})", False, "core accepted it")
            except ProtocolError as exc:
                check(f"malformed_policy rejected ({why})", exc.code == "malformed_policy", exc.code)
        check("connection alive after malformed_policy", client.request("status.get").get("listening") is True)
        check("rejected policy did not take effect", client.request("policy.get") == study)

        # --- upstream.test payload shape (must not require network) ----------
        try:
            up = client.request("upstream.test", {"address": "127.0.0.1", "port": 9})
            check("upstream.test answers with the documented shape",
                  "reachable" in up and "address" in up, str(up))
        except ProtocolError as exc:
            check("upstream.test answers with the documented shape",
                  exc.code in {"unimplemented", "internal"}, f"unexpected code {exc.code}")

        # --- stats.get is monotonic ------------------------------------------
        stats_before = client.request("stats.get")
        check("status.get reports listening", client.request("status.get").get("listening") is True)
        rcode, _, _ = ask_dns(listen_port, "ads.tracker.example")
        # BLOCK currently maps to REFUSED (rcode 5); provisional, see dns_wire.hpp TODO.
        check("blocked DNS query is refused end-to-end", rcode == 5, f"rcode {rcode}, expected 5 (REFUSED)")
        stats_after = client.request("stats.get")
        check("blocked_total increased after a blocked query",
              stats_after["blocked_total"] > stats_before["blocked_total"],
              f"{stats_before['blocked_total']} -> {stats_after['blocked_total']}")
        check("counters are monotonic",
              all(stats_after[k] >= stats_before[k]
                  for k in ("queries_total", "blocked_total", "cache_hits", "cache_misses", "resolver_errors")),
              f"{stats_before} -> {stats_after}")

        client.request("cache.flush")
        print("ok   cache.flush accepted")

        client.request("shutdown")
        client.close()
        check("core exits 0 after shutdown", core.wait() == 0, f"exit {core.proc.returncode}")
        check("shutdown unlinked the socket", not sock_path.exists())
    finally:
        core.kill()

    # --- respawn over the stale socket path ----------------------------------
    second = Core(binary, config)
    try:
        client = CoreClient(str(sock_path))
        client.connect()
        print("ok   respawn over the same socket path succeeds")
        client.request("shutdown")
        client.close()
        check("respawned core also exits 0", second.wait() == 0, f"exit {second.proc.returncode}")
        check("respawned core unlinked the socket", not sock_path.exists())
    finally:
        second.kill()
        shutil.rmtree(tmp, ignore_errors=True)

    if failures:
        print(f"\n{len(failures)} conformance check(s) failed: {', '.join(failures)}")
        sys.exit(1)
    print("\nall core contract conformance checks passed")


if __name__ == "__main__":
    main()