"""End-to-end checks for the control-plane host (host/server.py) against a fake
core that speaks docs/api/ipc.md over a Unix domain socket.

Plain python3, no framework. Run from anywhere: python3 host/tests/test_server.py
"""
from __future__ import annotations

import json
import os
import socket
import sys
import tempfile
import threading
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))

from host.ipc import CoreClient, CoreUnavailable, ProtocolError  # noqa: E402
from host.server import HostState, make_server  # noqa: E402


def _fake_payload(type_: str) -> tuple[bool, dict | None]:
    if type_ == "hello":
        return True, None
    if type_ == "status.get":
        return True, {"listening": True}
    if type_ == "stats.get":
        return True, {"queries_total": 0, "blocked_total": 0, "cache_hits": 0,
                      "cache_misses": 0, "resolver_errors": 0}
    if type_ == "events.get":
        return True, []
    if type_ == "policy.get":
        return True, {"default": "block", "rules": []}
    if type_ == "cache.flush":
        return True, {}
    return False, {"code": "invalid_message", "message": "unknown message type"}


class FakeCore(threading.Thread):
    def __init__(self, path: str):
        super().__init__(daemon=True)
        self.path = path
        self._srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self._srv.bind(path)
        self._srv.listen(4)

    def run(self) -> None:
        while True:
            try:
                conn, _ = self._srv.accept()
            except OSError:
                return
            threading.Thread(target=self._serve, args=(conn,), daemon=True).start()

    def _serve(self, conn: socket.socket) -> None:
        with conn:
            self._read_loop(conn)

    def _read_loop(self, conn: socket.socket) -> None:
        buf = b""
        conn.settimeout(5)
        while True:
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                msg = json.loads(line)
                ok, payload = _fake_payload(msg.get("type", ""))
                resp: dict = {"v": 1, "id": msg.get("id"), "ok": ok}
                if payload is not None:
                    resp["payload"] = payload
                conn.sendall(json.dumps(resp, separators=(",", ":")).encode() + b"\n")
            try:
                data = conn.recv(4096)
            except socket.timeout:
                continue
            if not data:
                return
            buf += data

    def stop(self) -> None:
        try:
            self._srv.close()
        except OSError:
            pass


def req(base: str, method: str = "GET", path: str = "/", body: dict | str | None = None) -> tuple[int, dict]:
    data = body.encode() if isinstance(body, str) else json.dumps(body).encode() if body is not None else None
    request = urllib.request.Request(base + path, data=data, method=method)
    if data is not None:
        request.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(request, timeout=5) as resp:
            return resp.status, json.loads(resp.read() or b"null")
    except urllib.error.HTTPError as exc:
        return exc.code, json.loads(exc.read() or b"null")


def start(state: HostState) -> tuple[object, str]:
    server = make_server(state, host="127.0.0.1", port=0)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, f"http://127.0.0.1:{server.server_address[1]}"


def main() -> None:
    tmp = Path(tempfile.mkdtemp(prefix="sentineldns-host-"))
    core_sock = str(tmp / "core.sock")
    fake = FakeCore(core_sock)
    fake.start()

    server_live, base = start(HostState(core=CoreClient(core_sock), flush_token="secret"))
    server_no_core, base_no_core = start(HostState(core=CoreClient(str(tmp / "absent.sock")), flush_token="secret"))
    server_no_token, base_no_token = start(HostState(core=CoreClient(core_sock), flush_token=None))

    try:
        code, body = req(base, "GET", "/api/v1/status")
        assert code == 200 and body["state"] == "ready", (code, body)
        print("ok status ready with core")

        code, body = req(base_no_core, "GET", "/api/v1/status")
        assert code == 200 and body["state"] == "degraded", (code, body)
        print("ok status degraded without core")

        code, body = req(base, "GET", "/api/v1/statistics")
        assert code == 200 and "queries_total" in body, (code, body)
        print("ok statistics from core")

        code, body = req(base_no_core, "GET", "/api/v1/statistics")
        assert code == 503 and body["error"]["code"] == "core_unavailable", (code, body)
        print("ok statistics 503 without core")

        code, body = req(base, "GET", "/api/v1/events")
        assert code == 200 and body == [], (code, body)
        print("ok events from core")

        code, body = req(base, "GET", "/api/v1/policies")
        assert code == 200 and body["default"] == "block", (code, body)
        print("ok policies from core")

        code, body = req(base, "GET", "/api/v1/domains/example.com")
        assert code == 502, (code, body)
        print("ok domain check deliberately unimplemented (502)")

        code, body = req(base, "POST", "/api/v1/test/upstream", {"address": "1.1.1.1"})
        assert code == 502, (code, body)
        print("ok upstream test deliberately unimplemented (502)")

        code, body = req(base_no_token, "POST", "/api/v1/cache/flush", {"approval_token": "secret"})
        assert code == 503 and body["error"]["code"] == "approval_not_configured", (code, body)
        print("ok flush refused when no approval token configured")

        code, body = req(base, "POST", "/api/v1/cache/flush", {"approval_token": "wrong"})
        assert code == 403 and body["error"]["code"] == "invalid_approval", (code, body)
        print("ok flush refused on wrong approval token")

        code, body = req(base, "POST", "/api/v1/cache/flush", {})
        assert code == 403, (code, body)
        print("ok flush refused on missing approval token")

        code, body = req(base, "POST", "/api/v1/cache/flush", {"approval_token": "secret"})
        assert code == 202 and body["accepted"] is True, (code, body)
        print("ok flush accepted with correct token")

        code, body = req(base, "POST", "/api/v1/cache/flush", "not-json{")
        assert code == 400, (code, body)
        print("ok flush 400 on non-JSON body")

        code, body = req(base, "GET", "/api/v1/nope")
        assert code == 404, (code, body)
        print("ok unknown path 404")

        try:
            CoreClient(str(tmp / "absent.sock")).request("status.get")
            raise AssertionError("expected CoreUnavailable")
        except CoreUnavailable:
            pass
        print("ok direct ipc client raises CoreUnavailable on missing socket")

        try:
            CoreClient(core_sock).request("bogus.type")
            raise AssertionError("expected ProtocolError")
        except ProtocolError:
            pass
        print("ok ProtocolError for unknown core message type")
    finally:
        server_live.shutdown()
        server_no_core.shutdown()
        server_no_token.shutdown()
        server_live.server_close()
        server_no_core.server_close()
        server_no_token.server_close()
        fake.stop()


if __name__ == "__main__":
    main()
    print("all host checks passed")