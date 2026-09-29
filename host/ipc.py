"""Core IPC client per docs/api/ipc.md: NDJSON over a Unix domain socket.

Stdlib only. Not thread-safe; call from one thread or serialize callers.
"""
from __future__ import annotations

import json
import socket
from typing import Any, Mapping

PROTOCOL_VERSION = 1
MAX_MESSAGE_BYTES = 1 << 20  # contract rule: 1 MiB cap, larger is protocol abuse


class ProtocolError(RuntimeError):
    def __init__(self, code: str, message: str):
        super().__init__(f"{code}: {message}")
        self.code = code
        self.message = message


class CoreUnavailable(RuntimeError):
    """The core socket cannot be reached (or was closed)."""


class CoreClient:
    def __init__(self, socket_path: str, version: int = PROTOCOL_VERSION):
        self._socket_path = socket_path
        self._version = version
        self._sock: socket.socket | None = None
        self._buf = b""
        self._next_id = 0

    def connect(self) -> None:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            sock.connect(self._socket_path)
            sock.settimeout(10)
        except OSError as exc:
            sock.close()
            raise CoreUnavailable(f"cannot connect to {self._socket_path}: {exc}") from exc
        self._sock = sock
        self._buf = b""
        self._next_id += 1
        self._send({"v": self._version, "id": self._next_id, "type": "hello",
                    "payload": {"protocol_version": self._version}})
        resp = self._recv_message()
        if resp.get("id") != self._next_id or not resp.get("ok"):
            self.close()
            raise ProtocolError("bad_version", "core rejected handshake")

    def request(self, type_: str, payload: Mapping[str, Any] | None = None) -> Mapping[str, Any]:
        if self._sock is None:
            self.connect()
        self._next_id += 1
        msg: dict[str, Any] = {"v": self._version, "id": self._next_id, "type": type_}
        if payload is not None:
            msg["payload"] = payload
        self._send(msg)
        resp = self._recv_message()
        if resp.get("id") != self._next_id:
            raise ProtocolError("invalid_message", "unexpected response id")
        if resp.get("ok"):
            return resp.get("payload", {})
        err = resp.get("payload") or {}
        raise ProtocolError(err.get("code", "internal"), err.get("message", "core error"))

    def close(self) -> None:
        if self._sock is not None:
            try:
                self._sock.close()
            except OSError:
                pass
        self._sock = None

    def __enter__(self) -> "CoreClient":
        self.connect()
        return self

    def __exit__(self, *exc: object) -> None:
        self.close()

    def _send(self, msg: Mapping[str, Any]) -> None:
        if self._sock is None:
            raise CoreUnavailable("core socket not connected")
        self._sock.sendall(json.dumps(msg, separators=(",", ":")).encode() + b"\n")

    def _recv_message(self) -> Mapping[str, Any]:
        if self._sock is None:
            raise CoreUnavailable("core socket not connected")
        while b"\n" not in self._buf:
            if len(self._buf) > MAX_MESSAGE_BYTES:
                raise ProtocolError("invalid_message", "message exceeds 1 MiB cap")
            data = self._sock.recv(4096)
            if not data:
                raise CoreUnavailable("core closed the connection")
            self._buf += data
        line, self._buf = self._buf.split(b"\n", 1)
        if len(line) > MAX_MESSAGE_BYTES:
            raise ProtocolError("invalid_message", "message exceeds 1 MiB cap")
        try:
            return json.loads(line)
        except json.JSONDecodeError as exc:
            raise ProtocolError("invalid_message", str(exc)) from exc