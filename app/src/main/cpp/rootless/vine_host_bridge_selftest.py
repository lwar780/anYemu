#!/usr/bin/env python3
"""Host-side selftest for vine_host_bridge IMEI derivation, dial.req, and vine_dial IPC."""

import os
import socket
import subprocess
import sys
import tempfile
import time


def send_cmd(sock_path: str, cmd: str) -> str:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.settimeout(2.0)
        s.connect(sock_path)
        s.sendall((cmd + "\n").encode("utf-8"))
        chunks = []
        while True:
            data = s.recv(256)
            if not data:
                break
            chunks.append(data)
            if b"\n" in data:
                break
        return b"".join(chunks).decode("utf-8").strip()


def wait_for_socket(sock_path: str, timeout: float = 3.0) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if os.path.exists(sock_path):
            try:
                if send_cmd(sock_path, "PING") == "PONG":
                    return
            except OSError:
                pass
        time.sleep(0.05)
    raise RuntimeError(f"Timed out waiting for socket {sock_path}")


def main() -> int:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} /path/to/vine_host_bridge", file=sys.stderr)
        return 2
    binary = sys.argv[1]

    with tempfile.TemporaryDirectory(prefix="vine_bridge_test_") as td:
        env = os.environ.copy()
        sock_path = os.path.join(td, "vine_dial.sock")
        env["VINE_STATE_DIR"] = td
        env["VINE_DIAL_SOCKET"] = sock_path

        # 1. Deterministic guest-only Luhn-valid IMEI derivation.
        imei_oneui = subprocess.check_output(
            [binary, "--imei-identity", "samsung", "samsung", "m3q", "m3q"],
            env=env,
            text=True,
        ).strip()
        assert len(imei_oneui) == 15 and imei_oneui.isdigit(), imei_oneui
        assert subprocess.call([binary, "--verify-imei", imei_oneui], env=env) == 0
        # Flip last digit -> must fail Luhn check.
        bad = imei_oneui[:-1] + str((int(imei_oneui[-1]) + 1) % 10)
        assert subprocess.call([binary, "--verify-imei", bad], env=env) == 1

        # 2. Direct --dial writes dial.req atomically.
        assert subprocess.call([binary, "--dial", "tel:+1 (555) 234-5678"], env=env) == 0
        dial_req = os.path.join(td, "dial.req")
        with open(dial_req, "r", encoding="utf-8") as f:
            assert f.read().strip() == "+1 (555) 234-5678"
        os.unlink(dial_req)

        # Invalid dial input rejected.
        assert subprocess.call([binary, "--dial", "abc@invalid"], env=env) == 2
        assert not os.path.exists(dial_req)

        # 3. Daemon vine_dial Unix socket IPC: PING, GET_IMEI, DIAL, --dial-ipc, invalid.
        proc = subprocess.Popen([binary], env=env)
        try:
            wait_for_socket(sock_path)
            assert send_cmd(sock_path, "PING") == "PONG"

            ipc_imei = send_cmd(sock_path, "GET_IMEI")
            assert len(ipc_imei) == 15 and ipc_imei.isdigit(), ipc_imei
            assert subprocess.call([binary, "--verify-imei", ipc_imei], env=env) == 0

            assert send_cmd(sock_path, "DIAL 987-654-3210") == "OK"
            with open(dial_req, "r", encoding="utf-8") as f:
                assert f.read().strip() == "987-654-3210"
            os.unlink(dial_req)

            assert send_cmd(sock_path, "DIAL not-a-number") == "ERR invalid number"
            assert not os.path.exists(dial_req)

            assert send_cmd(sock_path, "BOGUS") == "ERR unknown command"

            # --dial-ipc CLI client roundtrip.
            out = subprocess.check_output(
                [binary, "--dial-ipc", "tel:5550199"],
                env=env,
                text=True,
            ).strip()
            assert out == "OK", out
            with open(dial_req, "r", encoding="utf-8") as f:
                assert f.read().strip() == "5550199"
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=3.0)

    print("vine_host_bridge selftest: ALL PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
