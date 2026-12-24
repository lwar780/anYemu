#!/usr/bin/env bash
set -euo pipefail

DEFAULT_HOST="${ADB_CONNECT_HOST:-192.168.1.50}"
HOMEBREW_ADB="/opt/homebrew/share/android-commandlinetools/platform-tools/adb"
ADB_TIMEOUT=8
CONNECT_TIMEOUT=10
WAIT_ATTEMPTS=10

MODE="connect"
HOST="$DEFAULT_HOST"
QUIET=0

usage() {
  cat <<'EOF'
Usage: scripts/adb-connect.sh [options]

Find and connect an Android device over mDNS (preferring _adb-tls-connect._tcp,
also connecting _adb._tcp if present), disconnect stale offline/duplicate
transports, wait for state "device", and print SERIAL=<serial> on stdout.

Options:
  --list         List discovered mDNS services and attached adb devices, then exit
  --host <ip>    Fallback host IP when mDNS finds no service (default: 192.168.1.50)
  --quiet, -q    Suppress informational logs on stderr
  --help, -h     Show this help message

Environment:
  ADB               Path to adb binary (overrides PATH and Homebrew default)
  ADB_CONNECT_HOST  Default fallback host IP (overridden by --host)
EOF
}

log() {
  if [[ "$QUIET" -eq 0 ]]; then
    printf '[adb-connect] %s\n' "$*" >&2
  fi
}

err() {
  printf '[adb-connect] ERROR: %s\n' "$*" >&2
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --list)
      MODE="list"
      shift
      ;;
    --host)
      if [[ $# -lt 2 || -z "$2" ]]; then
        err "--host requires an IP address or hostname"
        usage >&2
        exit 2
      fi
      HOST="$2"
      shift 2
      ;;
    --host=*)
      HOST="${1#--host=}"
      if [[ -z "$HOST" ]]; then
        err "--host requires an IP address or hostname"
        usage >&2
        exit 2
      fi
      shift
      ;;
    --quiet|-q)
      QUIET=1
      shift
      ;;
    --help|-h)
      usage
      exit 0
      ;;
    *)
      err "Unknown option: $1"
      usage >&2
      exit 2
      ;;
  esac
done

find_adb() {
  if [[ -n "${ADB:-}" ]]; then
    if [[ -x "$ADB" ]]; then
      printf '%s\n' "$ADB"
      return 0
    fi
    if command -v "$ADB" >/dev/null 2>&1; then
      command -v "$ADB"
      return 0
    fi
    err "ADB environment variable points to non-executable path: $ADB"
    return 1
  fi

  if command -v adb >/dev/null 2>&1; then
    command -v adb
    return 0
  fi

  if [[ -x "$HOMEBREW_ADB" ]]; then
    printf '%s\n' "$HOMEBREW_ADB"
    return 0
  fi

  err "Could not find adb. Set ADB, add adb to PATH, or install Android platform-tools at $HOMEBREW_ADB"
  return 1
}

ADB_BIN="$(find_adb)"

TIMEOUT_BIN=""
if command -v timeout >/dev/null 2>&1; then
  TIMEOUT_BIN="timeout"
elif command -v gtimeout >/dev/null 2>&1; then
  TIMEOUT_BIN="gtimeout"
fi

run_with_timeout() {
  local secs="$1"
  shift
  if [[ -n "$TIMEOUT_BIN" ]]; then
    "$TIMEOUT_BIN" "$secs" "$@"
  elif command -v perl >/dev/null 2>&1; then
    perl -e 'alarm shift; exec @ARGV' "$secs" "$@"
  else
    "$@"
  fi
}

adb_cmd() {
  local secs="$1"
  shift
  run_with_timeout "$secs" "$ADB_BIN" "$@"
}

# Collect mDNS services into parallel arrays (bash 3.2 compatible for macOS default bash).
TLS_NAMES=()
TLS_ENDPOINTS=()
TCP_NAMES=()
TCP_ENDPOINTS=()
MDNS_RAW=""

discover_mdns() {
  TLS_NAMES=()
  TLS_ENDPOINTS=()
  TCP_NAMES=()
  TCP_ENDPOINTS=()
  MDNS_RAW="$(adb_cmd "$ADB_TIMEOUT" mdns services 2>/dev/null || true)"

  local line name stype endpoint
  while IFS= read -r line; do
    # Trim CR for safety
    line="${line%$'\r'}"
    [[ -z "$line" ]] && continue
    [[ "$line" == List\ of\ discovered* ]] && continue

    # Split whitespace-delimited columns: <instance> <service_type> <ip:port>
    read -r name stype endpoint _ <<<"$line"
    [[ -z "${name:-}" || -z "${stype:-}" || -z "${endpoint:-}" ]] && continue
    stype="${stype%.}"

    case "$stype" in
      _adb-tls-connect._tcp)
        TLS_NAMES+=("$name")
        TLS_ENDPOINTS+=("$endpoint")
        ;;
      _adb._tcp)
        TCP_NAMES+=("$name")
        TCP_ENDPOINTS+=("$endpoint")
        ;;
    esac
  done <<<"$MDNS_RAW"
}

get_device_state() {
  local target="$1"
  local out line serial state
  out="$(adb_cmd "$ADB_TIMEOUT" devices 2>/dev/null || true)"
  while IFS= read -r line; do
    line="${line%$'\r'}"
    [[ -z "$line" || "$line" == List\ of\ devices* ]] && continue
    read -r serial state _ <<<"$line"
    if [[ "$serial" == "$target" ]]; then
      printf '%s\n' "$state"
      return 0
    fi
  done <<<"$out"
  return 1
}

wait_for_device() {
  local target="$1"
  local attempt state
  for ((attempt = 1; attempt <= WAIT_ATTEMPTS; attempt++)); do
    state="$(get_device_state "$target" || true)"
    if [[ "$state" == "device" ]]; then
      return 0
    fi
    sleep 1
  done
  return 1
}

disconnect_offline_transports() {
  local out line serial state
  out="$(adb_cmd "$ADB_TIMEOUT" devices 2>/dev/null || true)"
  while IFS= read -r line; do
    line="${line%$'\r'}"
    [[ -z "$line" || "$line" == List\ of\ devices* ]] && continue
    read -r serial state _ <<<"$line"
    if [[ "$state" == "offline" && -n "$serial" ]]; then
      log "Disconnecting offline transport: $serial"
      adb_cmd "$ADB_TIMEOUT" disconnect "$serial" >/dev/null 2>&1 || true
    fi
  done <<<"$out"
}

is_network_serial() {
  local s="$1"
  [[ "$s" == *:* || "$s" == *._adb-tls-connect._tcp* || "$s" == *._adb._tcp* ]]
}

disconnect_duplicate_transports() {
  local keep_serial="$1"
  local keep_extra="${2:-}"
  local target_ro_serial=""

  target_ro_serial="$(adb_cmd "$ADB_TIMEOUT" -s "$keep_serial" shell getprop ro.serialno 2>/dev/null | tr -d '\r\n' || true)"
  if [[ -z "$target_ro_serial" ]]; then
    return 0
  fi

  local out line serial state other_ro
  out="$(adb_cmd "$ADB_TIMEOUT" devices 2>/dev/null || true)"
  while IFS= read -r line; do
    line="${line%$'\r'}"
    [[ -z "$line" || "$line" == List\ of\ devices* ]] && continue
    read -r serial state _ <<<"$line"
    [[ "$state" != "device" ]] && continue
    [[ "$serial" == "$keep_serial" ]] && continue
    [[ -n "$keep_extra" && "$serial" == "$keep_extra" ]] && continue
    is_network_serial "$serial" || continue

    other_ro="$(adb_cmd "$ADB_TIMEOUT" -s "$serial" shell getprop ro.serialno 2>/dev/null | tr -d '\r\n' || true)"
    if [[ -n "$other_ro" && "$other_ro" == "$target_ro_serial" ]]; then
      log "Disconnecting duplicate transport for device $target_ro_serial: $serial"
      adb_cmd "$ADB_TIMEOUT" disconnect "$serial" >/dev/null 2>&1 || true
    fi
  done <<<"$out"
}

find_existing_device_serial() {
  local preferred_host="$1"
  local out line serial state
  local tls_serial=""
  local host_serial=""

  out="$(adb_cmd "$ADB_TIMEOUT" devices 2>/dev/null || true)"
  while IFS= read -r line; do
    line="${line%$'\r'}"
    [[ -z "$line" || "$line" == List\ of\ devices* ]] && continue
    read -r serial state _ <<<"$line"
    [[ "$state" != "device" ]] && continue
    if [[ -z "$tls_serial" && "$serial" == *._adb-tls-connect._tcp* ]]; then
      tls_serial="$serial"
    elif [[ -z "$host_serial" && -n "$preferred_host" && "$serial" == "${preferred_host}:"* ]]; then
      host_serial="$serial"
    fi
  done <<<"$out"

  if [[ -n "$tls_serial" ]]; then
    printf '%s\n' "$tls_serial"
    return 0
  fi
  if [[ -n "$host_serial" ]]; then
    printf '%s\n' "$host_serial"
    return 0
  fi
  return 1
}

scan_host_fallback() {
  local host="$1"
  local mdns_check_out=""

  mdns_check_out="$(adb_cmd "$ADB_TIMEOUT" mdns check 2>&1 || true)"
  if [[ -n "$mdns_check_out" ]]; then
    log "adb mdns check: $mdns_check_out"
  fi

  # If the device is already connected (e.g. mDNS list is temporarily empty), reuse it.
  local existing
  if existing="$(find_existing_device_serial "$host")"; then
    log "Using already-connected transport: $existing"
    printf '%s\n' "$existing"
    return 0
  fi

  # Try standard non-TLS ADB port on the fallback host.
  local candidate="${host}:5555"
  log "Trying fallback endpoint: $candidate"
  local connect_out
  connect_out="$(adb_cmd "$CONNECT_TIMEOUT" connect "$candidate" 2>&1 || true)"
  if [[ "$connect_out" == *"connected to"* || "$connect_out" == *"already connected to"* ]]; then
    if wait_for_device "$candidate"; then
      printf '%s\n' "$candidate"
      return 0
    fi
  fi

  # Optional short diagnostic check with dns-sd on macOS if available.
  if command -v dns-sd >/dev/null 2>&1; then
    local bonjour_out
    bonjour_out="$(run_with_timeout 2 dns-sd -B _adb-tls-connect._tcp local. 2>/dev/null || true)"
    if [[ "$bonjour_out" == *"_adb-tls-connect._tcp"* ]]; then
      log "Bonjour sees _adb-tls-connect._tcp service(s), but adb mdns services did not list them."
    fi
  fi

  return 1
}

if [[ "$MODE" == "list" ]]; then
  discover_mdns
  printf '=== mDNS services ===\n'
  if [[ "${#TLS_NAMES[@]}" -eq 0 && "${#TCP_NAMES[@]}" -eq 0 ]]; then
    printf '(none found for _adb-tls-connect._tcp or _adb._tcp)\n'
  else
    for ((i = 0; i < ${#TLS_NAMES[@]}; i++)); do
      printf '%s\t_adb-tls-connect._tcp\t%s\n' "${TLS_NAMES[$i]}" "${TLS_ENDPOINTS[$i]}"
    done
    for ((i = 0; i < ${#TCP_NAMES[@]}; i++)); do
      printf '%s\t_adb._tcp\t%s\n' "${TCP_NAMES[$i]}" "${TCP_ENDPOINTS[$i]}"
    done
  fi
  printf '=== adb devices ===\n'
  adb_cmd "$ADB_TIMEOUT" devices -l 2>&1 || true
  exit 0
fi

# 1. Clean up stale offline transports first.
disconnect_offline_transports

# 2. Discover mDNS services.
discover_mdns

CHOSEN_SERIAL=""
CONNECTED_TCP_SERIAL=""

# 3. Prefer _adb-tls-connect._tcp when advertised.
if [[ "${#TLS_NAMES[@]}" -gt 0 ]]; then
  tls_name="${TLS_NAMES[0]}"
  tls_endpoint="${TLS_ENDPOINTS[0]}"
  log "Connecting to TLS mDNS service: $tls_name ($tls_endpoint)"
  connect_out="$(adb_cmd "$CONNECT_TIMEOUT" connect "$tls_endpoint" 2>&1 || true)"
  log "adb connect result: $connect_out"

  # adb may register the transport under either the mDNS service name or ip:port.
  candidate_service="${tls_name}._adb-tls-connect._tcp"
  if wait_for_device "$candidate_service"; then
    CHOSEN_SERIAL="$candidate_service"
  elif wait_for_device "$tls_endpoint"; then
    CHOSEN_SERIAL="$tls_endpoint"
  else
    err "Timed out waiting for TLS transport $tls_endpoint to reach state 'device'"
  fi
fi

# 4. Also connect _adb._tcp (non-TLS) service if present.
if [[ "${#TCP_NAMES[@]}" -gt 0 ]]; then
  tcp_name="${TCP_NAMES[0]}"
  tcp_endpoint="${TCP_ENDPOINTS[0]}"
  log "Connecting to non-TLS mDNS service: $tcp_name ($tcp_endpoint)"
  tcp_out="$(adb_cmd "$CONNECT_TIMEOUT" connect "$tcp_endpoint" 2>&1 || true)"
  log "adb connect result: $tcp_out"
  if wait_for_device "$tcp_endpoint"; then
    CONNECTED_TCP_SERIAL="$tcp_endpoint"
    if [[ -z "$CHOSEN_SERIAL" ]]; then
      CHOSEN_SERIAL="$tcp_endpoint"
    fi
  else
    log "Warning: non-TLS transport $tcp_endpoint did not reach state 'device'"
  fi
fi

# 5. Fallback when no mDNS service connected.
if [[ -z "$CHOSEN_SERIAL" ]]; then
  log "No usable mDNS service found; falling back to host $HOST"
  if ! CHOSEN_SERIAL="$(scan_host_fallback "$HOST")"; then
    err "No Android device found via mDNS or fallback host $HOST"
    exit 1
  fi
fi

# 6. Disconnect duplicate network transports for the same physical device.
disconnect_duplicate_transports "$CHOSEN_SERIAL" "$CONNECTED_TCP_SERIAL"

# 7. Final verification that chosen serial is in state "device".
if ! wait_for_device "$CHOSEN_SERIAL"; then
  err "Device $CHOSEN_SERIAL is no longer in state 'device'"
  exit 1
fi

log "Connected: $CHOSEN_SERIAL"
printf 'SERIAL=%s\n' "$CHOSEN_SERIAL"
