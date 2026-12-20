# Boot strategies + diagnose/retry harness

`strategies/boot-strategies.json` holds known failure signatures (regex) and
their action. Two action kinds exist:

- `append_preboot`: appends a shell snippet to `<instance>/debug/preboot.sh`
  (available immediately, no APK rebuild; env `$ROOTFS`, `$WORK`, `$INSTANCE`).
- `requires_build_fix`: records that the blocker is in `tawcroot` and names the
  commit/hint; no runtime patch is attempted.

## Usage (host + adb)

```bash
python3 tools/boot_harness.py diagnose --serial 192.168.1.50:43215 --write-report
python3 tools/boot_harness.py apply --serial 192.168.1.50:43215 --strategy android16_product_layout
python3 tools/boot_harness.py watch --serial 192.168.1.50:43215 --apply-known --write-report --restart-ui
```

`diagnose` fetches `rootless/rootfs/dev/kmsg`, `logs/init.log`,
`logs/preboot.log` and `logs/prepare.log` via `adb run-as`, matches the strategy
config, and writes `diagnostics/latest-diagnosis.{json,md}`. Unknown blockers
write `diagnostics/unknown-blockers.jsonl` + `unknown-blocker.md` with the
fatal excerpt — commit that file so the next build/factory iteration can see it.

`watch --apply-known` applies the first runtime strategy (idempotently, marker
`# strategy: <id>`) and with `--restart-ui` taps a `Start …` control via
uiautomator, sleeps, and re-diagnoses up to `--max-attempts`.
