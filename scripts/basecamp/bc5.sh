#!/bin/bash
# P1.1b: automated LEZ Core checks, then ONE guided Basecamp session (three short
# launches of the same disposable sandbox), then an automated read-back.
# Disposable, unfunded wallets only; your profile, preferences and wallets are not used.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"; cd "$WT"
OUT="$WT/.basecamp-out"; R="$OUT/bc5.txt"; : > "$R"
say() { printf '%s\n' "$*" | tee -a "$R"; }
[ "$(git rev-parse --abbrev-ref HEAD)" = basecamp/p1-integration ] || { say "STOP: wrong branch"; exit 1; }
for f in field_wallet.lgx field_wallet_ui.lgx; do [ -f "$OUT/$f" ] || { say "STOP: missing $OUT/$f"; exit 1; }; done
say "HEAD $(git rev-parse --short HEAD)"
pgrep -f LogosBasecamp.app/Contents/MacOS >/dev/null && { say "STOP: quit Basecamp first"; exit 1; }

say "=== 0. current environment (read-only inventory)"
bash scripts/basecamp/inventory.sh > "$OUT/inventory-bc5.txt" 2>&1
grep -E '^--- profile|modules/lez_core:|plugins/lez_wallet_ui:|plugins/accounts_ui:' "$OUT/inventory-bc5.txt" | cut -c1-110 | tee -a "$R"

say "=== 1. automated LEZ Core checks (logosctl, no Basecamp)"
bash scripts/basecamp/lez-interop.sh 2>&1 | tee "$OUT/bc5-interop.txt" | tee -a "$R"
st="${PIPESTATUS[0]}"
[ "$st" = 0 ] || { say "STOP: automated checks failed (status $st); the guided session was not started"; exit 1; }
IS="$(sed -n 's/^Session: //p' "$OUT/bc5-interop.txt" | head -1)"; FIX="$IS/fixtures/official"
W0="$(sed -n 's/.*W0 public account IDs: //p' "$OUT/bc5-interop.txt" | head -1)"
[ -f "$FIX/storage.json" ] || { say "STOP: no W0 fixture was created"; exit 1; }

RULES="Rules: password p1b-disposable-pass only; never fund, Send or use a faucet; quit Basecamp when done."
export SANDBOX_LEZ_CORE_LGX="$OUT/lez_core-0.8.0.lgx"
unset SANDBOX_ACCESS_POLICY SANDBOX_STATUS_CHECK
say "=== 2. guided launch 1 of 3 (no policy): official-style wallet opened in Field"
export SANDBOX_STEPS="$RULES
1. Package Manager > install from file, in this order:
     $OUT/lez_core-0.8.0.lgx
     $OUT/field_wallet.lgx
     $OUT/field_wallet_ui.lgx
2. Open Field Wallet > Import wallet > Choose wallet folder… and pick:
     $FIX
   Unlock with the password. No recovery phrase may be asked.
3. Copy the full account ID and verify it matches one of: $W0   Then quit Basecamp."
export EXPECT_OPS="open=ok"; export FORBID_OPS="create(_named)? restore_named switch"
bash scripts/basecamp/sandbox.sh 2>&1 | tee "$OUT/bc5-launch1.txt" | tee -a "$R"; rc1=${PIPESTATUS[0]}
[ "$rc1" = 0 ] || { say "STOP: launch 1 failed"; exit 1; }

read -r -p "Full account ID observed in Field: " W0ID
[[ "$W0ID" =~ ^[0-9a-fA-F]{64}$ ]] ||
  { say "STOP: invalid account ID"; exit 1; }

case ",$W0," in
  *",$W0ID,"*) say "PASS: LEZ-created account identity preserved in Field" ;;
  *) say "STOP: account identity mismatch"; exit 1 ;;
esac
SBX="$(sed -n 's/^Sandbox: //p' "$OUT/bc5-launch1.txt" | head -1)"
[ -f "$SBX/.field-basecamp-sandbox" ] || { say "STOP: no sandbox"; exit 1; }

say "=== 3. guided launch 2 of 3: positive control"
export SANDBOX_ACCESS_POLICY="$WT/scripts/basecamp/policies/lez-core-field-only.json"
export SANDBOX_STEPS="$RULES
Create the default LEZ Wallet and confirm recovery backup.
Copy the FULL public account ID before quitting Basecamp."

export EXPECT_OPS="create=ok recovery_backup=ok"
export FORBID_OPS="create_named restore_named switch"

bash scripts/basecamp/sandbox.sh --resume "$SBX" 2>&1 | tee -a "$R"; rc2=${PIPESTATUS[0]}
[ "$rc2" = 0 ] || { say "STOP: launch 2 failed"; exit 1; }

read -r -p "Full public account ID from LEZ Wallet: " W1ID
[[ "$W1ID" =~ ^[0-9a-fA-F]{64}$ ]] ||
  { say "STOP: invalid account ID"; exit 1; }

W1="$(find "$SBX/profile/module_data/lez_core" -type f -path '*/wallet/storage.json')" ||
  { say "STOP: wallet discovery failed"; exit 1; }

[ -n "$W1" ] && [[ "$W1" != *$'\n'* ]] ||
  { say "STOP: expected exactly one default wallet"; exit 1; }

W1="$(dirname "$W1")"
BEFORE="$(shasum -a 256 "$W1/config.json" "$W1/storage.json")" || exit 1

say "=== 4. guided launch 3 of 3: negative control"
export SANDBOX_ACCESS_POLICY="$WT/scripts/basecamp/policies/lez-core-lez-wallet-only.json"
export SANDBOX_STATUS_CHECK=report
export SANDBOX_STEPS="$RULES
Open Field Wallet. Startup must fail with dependency_not_ready.
Observe the error and quit Basecamp."

export EXPECT_OPS="status=fail:dependency_not_ready"
export FORBID_OPS="open create(_named)? restore_named switch"

bash scripts/basecamp/sandbox.sh --resume "$SBX" 2>&1 | tee "$OUT/bc5-launch3.txt" | tee -a "$R"; rc3=${PIPESTATUS[0]}
[ "$rc3" = 0 ] || { say "STOP: launch 3 failed"; exit 1; }

grep -Fq "op=status ok=false code=dependency_not_ready" "$OUT/bc5-launch3.txt" ||
  { say "STOP: expected startup refusal missing"; exit 1; }

grep -Fq "access policy denies 'field_wallet' -> 'lez_core'" "$SBX/basecamp.log" ||
  { say "STOP: explicit policy denial missing"; exit 1; }

AFTER="$(shasum -a 256 "$W1/config.json" "$W1/storage.json")" || exit 1
[ "$BEFORE" = "$AFTER" ] ||
  { say "STOP: wallet files changed"; exit 1; }

say "PASS: unauthorized startup blocked; wallet files unchanged"

say "=== 5. independent LEZ Core read-back"
bash scripts/basecamp/lez-interop.sh --field-wallet "$W1" --expect "$W1ID" 2>&1 | tee -a "$R"; rc4=${PIPESTATUS[0]}

AFTER="$(shasum -a 256 "$W1/config.json" "$W1/storage.json")" || exit 1
[ "$BEFORE" = "$AFTER" ] ||
  { say "STOP: original wallet files changed during read-back"; exit 1; }

say "=== results: interop and launches 1-3 and read-back: $rc1 $rc2 $rc3 $rc4 (0 = pass)"
say "Report: $R"

[ "$rc1" = 0 ] && [ "$rc2" = 0 ] &&
[ "$rc3" = 0 ] && [ "$rc4" = 0 ] ||
  { say "STOP: guided validation failed"; exit 1; }

say "PASS: guided wallet compatibility and policy controls"
