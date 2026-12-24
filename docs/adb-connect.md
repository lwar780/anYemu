# ADB mDNS Auto-Connect (`scripts/adb-connect.sh`)

`scripts/adb-connect.sh` finds an Android device over mDNS instead of requiring a manual `adb connect 192.168.1.50:<port>` after every sleep/wake cycle when the wireless debugging port changes.

It:
1. Locates `adb` using `$ADB`, then `PATH`, then `/opt/homebrew/share/android-commandlinetools/platform-tools/adb`.
2. Disconnects any stale `offline` transports from `adb devices`.
3. Runs `adb mdns services` and connects to the `_adb-tls-connect._tcp` service (preferred) and also connects `_adb._tcp` (non-TLS) if advertised.
4. Falls back to `adb mdns check`, already-connected transports, and `<host>:5555` (default `192.168.1.50`) if no mDNS service is returned. On macOS, it also runs a short bounded `dns-sd -B` check to report when Bonjour sees a service that `adb mdns services` missed.
5. Disconnects duplicate network transports pointing to the same physical device (`ro.serialno`).
6. Waits (bounded timeout, no infinite loops) until the chosen transport reaches state `device`, then prints `SERIAL=<serial>` as the last line on `stdout`.

All `adb` calls are wrapped in timeouts (`timeout`, `gtimeout`, or a `perl` alarm fallback). Informational logs go to `stderr` so scripts can parse `stdout` cleanly.

## Usage

```bash
scripts/adb-connect.sh [options]
```

### Options

| Option | Description |
|---|---|
| `--list` | List discovered `_adb-tls-connect._tcp` / `_adb._tcp` mDNS services and attached `adb devices -l`, then exit. |
| `--host <ip>` | Fallback host IP/hostname when mDNS returns no service (default: `192.168.1.50`). Also accepts `--host=<ip>`. |
| `--quiet`, `-q` | Suppress informational logs on `stderr` (still prints `SERIAL=<serial>` on `stdout`, and errors on failure). |
| `--help`, `-h` | Print usage and exit. |

### Environment variables

| Variable | Description |
|---|---|
| `ADB` | Explicit path to the `adb` binary (overrides `PATH` and the Homebrew default). |
| `ADB_CONNECT_HOST` | Default fallback host IP (overridden by `--host`). |

### Exit codes

- `0`: Connected and verified in state `device` (or `--list` / `--help` succeeded).
- `1`: No device found or timed out waiting for `device` state.
- `2`: Invalid CLI flag/argument.

## Examples

### Auto-connect and capture serial in another script

```bash
serial="$(scripts/adb-connect.sh --quiet | tail -n1 | cut -d= -f2-)"
adb -s "$serial" shell getprop ro.product.model
```

### Normal run output

```text
$ scripts/adb-connect.sh
[adb-connect] Disconnecting offline transport: 192.168.1.50:39411
[adb-connect] Connecting to TLS mDNS service: adb-ee980986-v7g6Gn (192.168.1.50:43559)
[adb-connect] adb connect result: connected to 192.168.1.50:43559
[adb-connect] Disconnecting duplicate transport for device ee980986: 192.168.1.50:43559
[adb-connect] Connected: adb-ee980986-v7g6Gn._adb-tls-connect._tcp
SERIAL=adb-ee980986-v7g6Gn._adb-tls-connect._tcp
```

### List discovered services and attached devices

```text
$ scripts/adb-connect.sh --list
=== mDNS services ===
adb-P6230044C4TC01931	_adb._tcp	192.168.1.48:5555
=== adb devices ===
List of devices attached
192.168.1.50:43559     device product:dada_in model:24129PN74I device:dada transport_id:284
adb-ee980986-v7g6Gn._adb-tls-connect._tcp device product:dada_in model:24129PN74I device:dada transport_id:283
```

### Fallback to an explicit host

```bash
scripts/adb-connect.sh --host 192.168.1.50
```
