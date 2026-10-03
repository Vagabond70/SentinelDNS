"""Start the core with a host-written bootstrap config and push the policy over IPC.

This is the supervisor glue: the host owns the filesystem, so it writes the core's
single bootstrap file and reads config/policies.yaml, then hands the core its rules
over the socket. Nothing is written into core/ and the core opens exactly one file.

    python3 -m host.launch                      # 127.0.0.1:15353, ships policies.yaml
    python3 -m host.launch --port 5354          # if 5353 is taken
    python3 -m host.launch --policy config/policies.yaml

Runs in the foreground; Ctrl-C stops the core and removes the socket.
"""
from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import signal
import subprocess
import sys
import sys as _sys
import tempfile
import time

# Unbuffered: the launcher is supervised by a shell script that greps this log.
if hasattr(_sys.stdout, 'reconfigure'):
    _sys.stdout.reconfigure(line_buffering=True)

from host.ipc import CoreClient, CoreUnavailable, ProtocolError

REPO = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_POLICY = REPO / "config" / "policies.yaml"
VALIDATOR = REPO / ".opencode" / "skills" / "sentineldns-policy" / "scripts" / "validate_policies.py"


def find_binary(explicit: str | None) -> str:
    if explicit:
        return explicit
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
    raise SystemExit("sentineldns-core binary not found; build it first:\n"
                     "  cmake --preset default && cmake --build --preset default")


def validate_policy(path: pathlib.Path) -> None:
    """The skill's validator is authoritative; never push a policy it rejects."""
    result = subprocess.run([sys.executable, str(VALIDATOR), str(path)],
                            capture_output=True, text=True)
    if result.returncode != 0:
        sys.stderr.write(result.stdout + result.stderr)
        raise SystemExit(f"policy validation failed for {path}; refusing to push it")


def load_policy(path: pathlib.Path) -> dict:
    """Parses the narrow schema: `default` plus {action, pattern, reason} rules."""
    default: str | None = None
    rules: list[dict] = []
    current: dict | None = None
    for raw in path.read_text().splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("default:"):
            default = line.split(":", 1)[1].strip()
        elif line.startswith("- action:"):
            current = {"action": line.split(":", 1)[1].strip()}
            rules.append(current)
        elif current is not None and ":" in line:
            key, value = line.split(":", 1)
            current[key.strip()] = value.strip()
    if default is None or not rules:
        raise SystemExit(f"{path} has no default or no rules")
    return {"default": default, "rules": rules}


def write_bootstrap(path: pathlib.Path, socket_path: pathlib.Path, listen: str, port: int,
                    upstream: str, upstream_port: int, max_entries: int) -> None:
    path.write_text(
        "schema_version: 1\n"
        "server:\n"
        f"  listen_address: {listen}\n"
        f"  listen_port: {port}\n"
        "ipc:\n"
        f"  socket_path: {socket_path}\n"
        "upstream_dns:\n"
        f"  address: {upstream}\n"
        f"  port: {upstream_port}\n"
        "cache:\n"
        "  enabled: true\n"
        f"  max_entries: {max_entries}\n"
    )


def push_policy(client: CoreClient, policy_path: pathlib.Path) -> None:
    validate_policy(policy_path)
    client.request("policy.set", load_policy(policy_path))
    active = client.request("policy.get")
    print(f"policy pushed: default={active['default']}  rules={len(active['rules'])}"
          f"  (from {policy_path.name})")


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(prog="host.launch", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--listen", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=15353,
                        help="DNS listen port. 5353 is mDNS and is usually already taken.")
    parser.add_argument("--socket", default=None, help="defaults to a per-run temp path")
    parser.add_argument("--upstream", default="1.1.1.1")
    parser.add_argument("--upstream-port", type=int, default=53)
    parser.add_argument("--cache-entries", type=int, default=5000)
    parser.add_argument("--policy", default=str(DEFAULT_POLICY))
    parser.add_argument("--no-policy", action="store_true",
                        help="start with an empty rule set instead of pushing a policy")
    parser.add_argument("--core", default=None)
    args = parser.parse_args(argv)

    binary = find_binary(args.core)
    policy_path = pathlib.Path(args.policy).resolve()
    if not policy_path.exists():
        raise SystemExit(f"policy file not found: {policy_path}")

    state = pathlib.Path(tempfile.mkdtemp(prefix="sentineldns-run-"))
    socket_path = pathlib.Path(args.socket) if args.socket else state / "core.sock"
    config_path = state / "bootstrap.yaml"
    write_bootstrap(config_path, socket_path, args.listen, args.port,
                    args.upstream, args.upstream_port, args.cache_entries)

    core = subprocess.Popen([binary, "--config", str(config_path)],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    ready = core.stdout.readline().strip()
    if not ready.startswith("ready "):
        err = core.stderr.read() if core.stderr else ""
        core.kill()
        raise SystemExit(f"core did not become ready (said {ready!r})\n{err.strip()}")

    print(f"core ready: pid={ready.split()[1]}  dns={args.listen}:{args.port}  ipc={socket_path}")

    client = CoreClient(str(socket_path))
    client.connect()
    if not args.no_policy:
        push_policy(client, policy_path)
    else:
        print("policy: none pushed (default allow, nothing blocked)")
    print(f"statistics: {json.dumps(client.request('stats.get'))}")

    if args.listen == "127.0.0.1" and not args.no_policy:
        print("\nTo route this machine's DNS through it (you run this, not the agent):")
        iface = os.environ.get("SENTINELDNS_IFACE")
        target = iface or "<interface>"
        print(f"  resolvectl dns {target} {args.listen}:{args.port}")
        print("  revert with:")
        print(f"  resolvectl revert {target}")

    stopping = False
    reload_requested = False

    def forward(signum: int, _frame: object) -> None:
        nonlocal stopping
        stopping = True

    def on_hup(_signum: int, _frame: object) -> None:
        # Signal handlers only set a flag; the reload runs on the main loop so it
        # can reuse the single IPC connection the core services.
        nonlocal reload_requested
        reload_requested = True

    signal.signal(signal.SIGINT, forward)
    signal.signal(signal.SIGTERM, forward)
    signal.signal(signal.SIGHUP, on_hup)

    try:
        while not stopping and core.poll() is None:
            if reload_requested:
                reload_requested = False
                if args.no_policy:
                    print("reload ignored: started with --no-policy")
                else:
                    try:
                        push_policy(client, policy_path)
                        client.request("cache.flush")
                        print(f"reload complete at {time.strftime('%H:%M:%S')}; cache flushed")
                    except (CoreUnavailable, ProtocolError, SystemExit) as exc:
                        print(f"reload failed, keeping the previous policy: {exc}")
            time.sleep(0.25)
    finally:
        try:
            client.request("shutdown")
        except (CoreUnavailable, ProtocolError, OSError):
            core.terminate()
        try:
            code = core.wait(timeout=10)
        except subprocess.TimeoutExpired:
            core.terminate()
            code = core.wait(timeout=10)
        client.close()
        shutil.rmtree(state, ignore_errors=True)
        print(f"core stopped (exit {code})")


if __name__ == "__main__":
    main()