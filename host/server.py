"""Local control-plane host.

Stdlib only. Serves the read-only diagnostics API plus one gated runtime
operation (`POST /api/v1/cache/flush`), enforcing the READ_ONLY / PRIVILEGED
permission model. Policy and runtime state always come from the core over IPC
(host/ipc.py); the host never evaluates or stores policy itself.
"""
from __future__ import annotations

import argparse
import json
import os
import re
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Any, Callable, Mapping, Sequence
from urllib.parse import urlparse

from host.ipc import CoreClient, CoreUnavailable, ProtocolError

APP_VERSION = "0.0.0-scaffold"

READ_ONLY = "READ_ONLY"
PRIVILEGED = "PRIVILEGED"

HandlerT = Callable[[Any, Sequence[str], Mapping[str, Any] | None], tuple[int, Mapping[str, Any]]]


def _status(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    try:
        state.core.request("status.get")
        return 200, {"state": "ready", "version": APP_VERSION}
    except CoreUnavailable:
        return 200, {"state": "degraded", "version": APP_VERSION}


def _statistics(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    return 200, state.core.request("stats.get")


def _events(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    return 200, state.core.request("events.get")


def _policies(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    return 200, state.core.request("policy.get")


def _domain_check(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    # Needs a core-side evaluator (no such IPC message yet). Deliberately unimplemented.
    raise ProtocolError("unimplemented", "domain evaluation requires a core-side checker")


def _upstream_test(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    # Requires the resolver, which does not exist yet. Deliberately unimplemented.
    raise ProtocolError("unimplemented", "upstream testing requires a resolver")


def _cache_flush(state: Any, groups: Sequence[str], body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]]:
    state.core.request("cache.flush")
    return 202, {"accepted": True}


ROUTES: Sequence[tuple[str, str, str, HandlerT]] = [
    ("GET", r"^/api/v1/status$", READ_ONLY, _status),
    ("GET", r"^/api/v1/statistics$", READ_ONLY, _statistics),
    ("GET", r"^/api/v1/events$", READ_ONLY, _events),
    ("GET", r"^/api/v1/policies$", READ_ONLY, _policies),
    ("GET", r"^/api/v1/domains/([^/]+)$", READ_ONLY, _domain_check),
    ("POST", r"^/api/v1/test/upstream$", READ_ONLY, _upstream_test),
    ("POST", r"^/api/v1/cache/flush$", PRIVILEGED, _cache_flush),
]


@dataclass
class HostState:
    core: CoreClient
    flush_token: str | None


class HostServer(ThreadingHTTPServer):
    daemon_threads = True


class Handler(BaseHTTPRequestHandler):
    server_version = "sentineldns-host/" + APP_VERSION

    def do_GET(self) -> None:
        self._dispatch("GET", None)

    def do_POST(self) -> None:
        length = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(length) if length else b""
        body: Mapping[str, Any] | None = None
        if raw:
            try:
                body = json.loads(raw)
            except (ValueError, UnicodeDecodeError):
                self._json(400, {"error": {"code": "invalid_message", "message": "body is not valid JSON"}})
                return
            if not isinstance(body, dict):
                self._json(400, {"error": {"code": "invalid_message", "message": "body must be a JSON object"}})
                return
        self._dispatch("POST", body)

    def _dispatch(self, method: str, body: Mapping[str, Any] | None) -> None:
        route = _match_route(method, self.path)
        if route is None:
            self._json(404, {"error": {"code": "not_found", "message": self.path}})
            return
        permission, handler, groups = route
        try:
            if permission == PRIVILEGED:
                gate_error = self._check_approval(body)
                if gate_error is not None:
                    self._json(*gate_error)
                    return
            self._json(*handler(self.server.core_state, groups, body))
        except CoreUnavailable as exc:
            self._json(503, {"error": {"code": "core_unavailable", "message": str(exc)}})
        except ProtocolError as exc:
            self._json(502, {"error": {"code": exc.code, "message": exc.message}})

    def _check_approval(self, body: Mapping[str, Any] | None) -> tuple[int, Mapping[str, Any]] | None:
        token = self.server.core_state.flush_token
        if token is None:
            return 503, {"error": {"code": "approval_not_configured",
                                   "message": "no flush approval token configured on the host"}}
        if not isinstance(body, dict) or body.get("approval_token") != token:
            return 403, {"error": {"code": "invalid_approval", "message": "approval token missing or rejected"}}
        return None

    def _json(self, code: int, obj: Mapping[str, Any]) -> None:
        data = json.dumps(obj, separators=(",", ":")).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, fmt: str, *args: object) -> None:
        pass


def _match_route(method: str, path: str) -> tuple[str, HandlerT, Sequence[str]] | None:
    clean = urlparse(path).path
    for route_method, pattern, permission, handler in ROUTES:
        if route_method != method:
            continue
        match = re.fullmatch(pattern, clean)
        if match is not None:
            return permission, handler, match.groups()
    return None


def make_server(state: HostState, host: str = "127.0.0.1", port: int = 8080) -> HostServer:
    server = HostServer((host, port), Handler)
    server.core_state = state
    return server


def main(argv: Sequence[str] | None = None) -> None:
    parser = argparse.ArgumentParser(prog="sentineldns-host", description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--socket", required=True, help="core IPC socket path per docs/api/ipc.md")
    parser.add_argument("--flush-token", default=None,
                        help="approval token required for POST /api/v1/cache/flush "
                             "(default: $SENTINELDNS_FLUSH_TOKEN)")
    args = parser.parse_args(argv)
    token = args.flush_token or os.environ.get("SENTINELDNS_FLUSH_TOKEN")
    state = HostState(core=CoreClient(args.socket), flush_token=token)
    server = make_server(state, host=args.host, port=args.port)
    print(f"sentineldns-host v{APP_VERSION} on http://{args.host}:{server.server_address[1]}  core={args.socket}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        state.core.close()
        server.server_close()


if __name__ == "__main__":
    main()