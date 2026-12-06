#!/bin/bash
# P1.1b / B6 consolidated native regression.
#
#   scripts/basecamp/bc5.sh        (from the worktree, Basecamp quit)
#
# Automated LEZ Core and operator-CLI checks, then ONE guided Basecamp session:
# five short launches of disposable sandbox A and one of disposable sandbox B,
# with automated read-back between launches. Disposable, unfunded wallets only;
# your profile, preferences and wallets are never used, and the official Wallet
# UI is never launched. Every launch keeps Field's display metadata at its
# runtime location (FIELD_WALLET_SETTINGS_FILE unset).
#
#   A1  install (incl. the TEST-ONLY probe, inert); open a disposable copy of an
#       official-style wallet; name its account               (compat, B3)
#   A2  Field-only policy: create the default wallet; label it (B2, B3)
#   A3  Field denied LEZ Core: startup refused               (policy, B3)
#       read-back of the default wallet through LEZ Core alone
#   A4  probe enabled: another native module holds a disposable fixture copy
#       open in the same LEZ Core; Field reports wallet_open_elsewhere and
#       refuses the probe's metadata-location and create requests     (B1)
#   A5  fresh LEZ session: labels survive restart; named wallet  (B2, B3)
#   B1  second profile opens the same disposable copy        (B3 isolation)
#
# The probe is a separate launch because LEZ Core holds one wallet handle per
# process and has no close: once it holds the fixture, no other step of that
# launch could open or create a wallet.
set -uo pipefail
WT="$(cd "$(dirname "$0")/../.." && pwd -P)"; cd "$WT" || exit 1
OUT="$WT/.basecamp-out"; R="$OUT/bc5.txt"
# Keep the previous run's reports: they would be overwritten below. Sandboxes
# and disposable copies are never reused or deleted.
if [ -s "$R" ]; then
  prev="$OUT/bc5-runs/$(python3 -c 'import os,sys,time; print(time.strftime("%Y%m%d-%H%M%S", time.localtime(os.path.getmtime(sys.argv[1]))))' "$R")"
  mkdir -p "$prev" && for f in "$OUT"/bc5*.txt "$OUT/inventory-bc5.txt"; do [ -f "$f" ] && cp -p "$f" "$prev/"; done
fi
: > "$R"
say() { printf '%s\n' "$*" | tee -a "$R"; }
stop() { say "STOP: $*"; exit 1; }
[ "$(git rev-parse --abbrev-ref HEAD)" = basecamp/p1-integration ] || stop "wrong branch"
for f in field_wallet.lgx field_wallet_ui.lgx lez_core-0.8.0.lgx; do [ -f "$OUT/$f" ] || stop "missing $OUT/$f"; done
say "HEAD $(git rev-parse --short HEAD)"
pgrep -f LogosBasecamp.app/Contents/MacOS >/dev/null && stop "quit Basecamp first"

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

say "=== 1b. TEST-ONLY probe package (built only if its sources changed)"
bash scripts/basecamp/build-b1-probe.sh 2>&1 | tee "$OUT/bc5-probe-build.txt" | tee -a "$R"
[ "${PIPESTATUS[0]}" = 0 ] || stop "test probe package not available"
PROBE_LGX="$OUT/test-only/field_b1_probe.lgx"

PW="p1b-disposable-pass"
RULES="Rules: password $PW only; never fund, Send or use a faucet; quit Basecamp when done."
export SANDBOX_LEZ_CORE_LGX="$OUT/lez_core-0.8.0.lgx"
unset SANDBOX_ACCESS_POLICY SANDBOX_STATUS_CHECK EXPECT_DISPLAY_METADATA EXPECT_DISPLAY_LABEL FORBID_DISPLAY_LABEL \
      EXPECT_WALLET_FILES_UNCHANGED FORBID_SUCCESS_OPS SANDBOX_B1_PROBE_FIXTURE SANDBOX_B1_PROBE_PASSWORD
export SANDBOX_DISPLAY_SETTINGS=runtime
LABEL="B6 Shared Label"; ACCT_LABEL="B6 Copy Account"; SUFFIX="  ·  shared with other LEZ apps"; NAMED="b6-named"
confirm() { local a; read -r -p "$1
  Type yes only if exactly so: " a; [ "$a" = yes ]; }
one_ini() { local f; f="$(find "$1/profile/module_data/field_wallet" -name display-metadata.ini -type f 2>/dev/null)"
  [ -n "$f" ] && [[ "$f" != *$'\n'* ]] && printf '%s' "$f"; }
label_of() {  # INI STORAGE_PATH: the stored label, trying the path as given and resolved
  python3 scripts/basecamp/checks.py display-label "$1" "$2" 2>/dev/null ||
    python3 scripts/basecamp/checks.py display-label "$1" "$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$2")" 2>/dev/null; }
acct_of() {  # INI STORAGE_PATH ACCOUNT_ID: the stored account name (path as given or resolved)
  local p rp a; rp="$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$2")"
  for p in "$2" "$rp"; do for a in "$3" "$(printf '%s' "$3" | tr 'A-F' 'a-f')"; do
    python3 scripts/basecamp/checks.py account-label "$1" "$p" "$a" 2>/dev/null && return 0
  done; done; return 3; }
wsum() { shasum -a 256 "$1/config.json" "$1/storage.json" | cut -c1-64 | tr '\n' ' '; }
nwallets() { find "$1/profile" -name storage.json -type f 2>/dev/null | wc -l | tr -d ' '; }
diag() { grep -oE "field_wallet diag: op=$2 ok=(true|false)( code=[a-z_]+)?" "$1" | sed 's/field_wallet diag: //'; }

# Disposable copy of the official-style fixture, outside both profiles. Profile
# A opens it and names one of its accounts; profile B opens the SAME path later.
# Field keys account names by sha256(storage path) and sha256(account ID), so a
# path-keyed store shared between profiles (the host's per-user preferences)
# would show A's name in B. Only profile-local persistence keeps it out of B.
# The original fixture and A's own wallet files are never given to B.
# (Imported folders are not listed in the saved-wallet picker, so the wallet
# itself cannot be renamed there; its account can.)
B6="$OUT/b6-$(date +%Y%m%d-%H%M%S)"; COPY="$B6/shared-copy"
mkdir -p "$COPY" && cp "$FIX/config.json" "$FIX/storage.json" "$COPY/" || stop "cannot make the disposable copy"
say "disposable shared copy: $COPY"

say "=== 2. guided launch A1 (no policy): install; disposable official-style copy opened; account named"
export SANDBOX_STEPS="$RULES
1. Package Manager > install from file, in this order:
     $OUT/lez_core-0.8.0.lgx
     $OUT/field_wallet.lgx
     $OUT/field_wallet_ui.lgx
     $PROBE_LGX   (TEST ONLY; it stays inert this launch)
2. Open Field Wallet > Import wallet > Choose wallet folder… and pick:
     $COPY
   Unlock with the password. No recovery phrase may be asked.
3. Copy the full account ID and check it matches one of: $W0
4. Open 'Manage accounts…', replace THAT account's name with exactly:
     $ACCT_LABEL
   and press Enter. Check the account now shows that name. Then quit Basecamp."
export EXPECT_OPS="open=ok"; export FORBID_OPS="create(_named)? restore_named switch"
export EXPECT_DISPLAY_METADATA=1
bash scripts/basecamp/sandbox.sh 2>&1 | tee "$OUT/bc5-launch1.txt" | tee -a "$R"; rc1=${PIPESTATUS[0]}
[ "$rc1" = 0 ] || stop "launch A1 failed"
read -r -p "Full account ID observed in Field: " W0ID
[[ "$W0ID" =~ ^[0-9a-fA-F]{64}$ ]] || stop "invalid account ID"
case ",$W0," in *",$W0ID,"*) say "PASS: LEZ-created account identity preserved in Field" ;; *) stop "account identity mismatch" ;; esac
SBX="$(sed -n 's/^Sandbox: //p' "$OUT/bc5-launch1.txt" | head -1)"
[ -f "$SBX/.field-basecamp-sandbox" ] || stop "no sandbox"
grep -q '^field_b1_probe ' "$SBX/modules.txt" || stop "the test probe was not installed in sandbox A"
[ -z "$(find "$SBX/profile/module_data" -name b1-probe-result.json 2>/dev/null)" ] || stop "the probe acted in launch A1"
INIA="$(one_ini "$SBX")" || stop "B3 runtime display metadata missing or not unique in sandbox A"
[ "$(acct_of "$INIA" "$COPY/storage.json" "$W0ID")" = "$ACCT_LABEL" ] || stop "B3 account name not stored in ${INIA#$SBX/}"
confirm "In profile A the account $W0ID was shown as '$ACCT_LABEL' after renaming." || stop "B3 account rename not confirmed"
COPY_SUM="$(wsum "$COPY")"
say "PASS: B3 account name stored in ${INIA#$SBX/}; copy baseline $COPY_SUM"

say "=== 3. guided launch A2 (Field-only policy): default wallet created, shown as shared, labelled (B2, B3)"
export SANDBOX_ACCESS_POLICY="$WT/scripts/basecamp/policies/lez-core-field-only.json"
export SANDBOX_STEPS="$RULES
1. Create the default LEZ Wallet and confirm recovery backup.
2. Copy the FULL public account ID.
3. In the saved-wallet list, check the default wallet's row ends with '·  shared with other LEZ apps'.
4. Click 'Edit name ✎' on that row, enter exactly:  $LABEL   and press Enter.
5. Check the row now reads:  $LABEL$SUFFIX
   Then quit Basecamp."
export EXPECT_OPS="create=ok recovery_backup=ok"
export FORBID_OPS="open create_named restore_named switch"
bash scripts/basecamp/sandbox.sh --resume "$SBX" 2>&1 | tee "$OUT/bc5-launch2.txt" | tee -a "$R"; rc2=${PIPESTATUS[0]}
[ "$rc2" = 0 ] || stop "launch A2 failed"
read -r -p "Full public account ID from LEZ Wallet: " W1ID
[[ "$W1ID" =~ ^[0-9a-fA-F]{64}$ ]] || stop "invalid account ID"
W1="$(find "$SBX/profile/module_data/lez_core" -type f -path '*/wallet/storage.json')" || stop "wallet discovery failed"
[ -n "$W1" ] && [[ "$W1" != *$'\n'* ]] || stop "expected exactly one default wallet"
W1="$(dirname "$W1")"; BEFORE="$(wsum "$W1")"
confirm "Before renaming, the default wallet row ended with '·  shared with other LEZ apps', and after renaming it read '$LABEL$SUFFIX'." ||
  stop "B2 shared-default row not confirmed"
[ "$(one_ini "$SBX")" = "$INIA" ] || stop "display metadata moved or duplicated"
[ "$(label_of "$INIA" "$W1/storage.json")" = "$LABEL" ] || stop "B3 label not stored for the default wallet"
[ "$(acct_of "$INIA" "$COPY/storage.json" "$W0ID")" = "$ACCT_LABEL" ] || stop "account name lost in launch A2"
say "PASS: B2 default wallet shown as shared; B3 label stored in ${INIA#$SBX/}"
INIA_SUM="$(shasum -a 256 "$INIA")"

say "=== 4. guided launch A3 (Field denied LEZ Core): negative control"
export SANDBOX_ACCESS_POLICY="$WT/scripts/basecamp/policies/lez-core-lez-wallet-only.json"
export SANDBOX_STATUS_CHECK=report
export EXPECT_DISPLAY_LABEL="$W1/storage.json|$LABEL"
export SANDBOX_STEPS="$RULES
Open Field Wallet. Startup must fail with dependency_not_ready.
Observe the error and quit Basecamp."
export EXPECT_OPS="status=fail:dependency_not_ready"
export FORBID_OPS="open create(_named)? restore_named switch"
bash scripts/basecamp/sandbox.sh --resume "$SBX" 2>&1 | tee "$OUT/bc5-launch3.txt" | tee -a "$R"; rc3=${PIPESTATUS[0]}
[ "$rc3" = 0 ] || stop "launch A3 failed"
grep -Fq "op=status ok=false code=dependency_not_ready" "$OUT/bc5-launch3.txt" || stop "expected startup refusal missing"
grep -Fq "access policy denies 'field_wallet' -> 'lez_core'" "$SBX/basecamp.log" || stop "explicit policy denial missing"
[ "$BEFORE" = "$(wsum "$W1")" ] || stop "wallet files changed"
[ "$INIA_SUM" = "$(shasum -a 256 "$INIA")" ] || stop "display metadata changed while Field was denied"
say "PASS: unauthorized startup blocked; wallet files and display metadata unchanged"

say "=== 5. independent LEZ Core read-back"
bash scripts/basecamp/lez-interop.sh --field-wallet "$W1" --expect "$W1ID" 2>&1 | tee -a "$R"; rc4=${PIPESTATUS[0]}
[ "$BEFORE" = "$(wsum "$W1")" ] || stop "original wallet files changed during read-back"
[ "$rc4" = 0 ] || stop "read-back failed"

say "=== 6. guided launch A4 (TEST-ONLY probe enabled): wallet opened elsewhere (B1, module-caller rejection)"
FIXB1="$SBX/b1-fixture"
mkdir "$FIXB1" && cp "$FIX/config.json" "$FIX/storage.json" "$FIXB1/" &&
  printf 'disposable B1 fixture copy (bc5.sh)\n' > "$FIXB1/.field-b1-disposable" || stop "cannot make the B1 fixture copy"
B1_SUM="$(wsum "$FIXB1")"; NW0="$(nwallets "$SBX")"
export SANDBOX_ACCESS_POLICY="$WT/scripts/basecamp/policies/b1-probe.json"
export SANDBOX_STATUS_CHECK=report
export SANDBOX_B1_PROBE_FIXTURE="$FIXB1" SANDBOX_B1_PROBE_PASSWORD="$PW"
export SANDBOX_STEPS="$RULES
1. Settings > Module Inspector > field_b1_probe > Load. Wait until it shows as loaded,
   then 5 more seconds (it opens a disposable wallet copy in LEZ Core).
2. Open Field Wallet. It must say a wallet is open in another app (restart needed).
3. Do NOT create, import, open or switch anything. Quit Basecamp."
export EXPECT_OPS="status=fail:wallet_open_elsewhere create_named=fail:approval_not_authorized"
export FORBID_OPS="create open switch restore_named recovery_backup"
export FORBID_SUCCESS_OPS="create_named"
bash scripts/basecamp/sandbox.sh --resume "$SBX" 2>&1 | tee "$OUT/bc5-launch4.txt" | tee -a "$R"; rc5=${PIPESTATUS[0]}
unset SANDBOX_B1_PROBE_FIXTURE SANDBOX_B1_PROBE_PASSWORD FORBID_SUCCESS_OPS
[ "$rc5" = 0 ] || stop "launch A4 failed"
PRES="$(find "$SBX/profile/module_data/field_b1_probe" -name b1-probe-result.json -type f 2>/dev/null)"
[ -n "$PRES" ] && [[ "$PRES" != *$'\n'* ]] || stop "no unique probe result in sandbox A"
python3 scripts/basecamp/checks.py probe-result "$PRES" | sed 's/^/  /' | tee -a "$R"
[ "${PIPESTATUS[0]}" = 0 ] || stop "B1 probe evidence incomplete"
cn="$(diag "$SBX/basecamp.log" create_named)"
[ "$(printf '%s\n' "$cn" | grep -c .)" = 1 ] && [ "$cn" = "op=create_named ok=false code=approval_not_authorized" ] ||
  stop "unexpected create_named outcomes: $(echo $cn)"
[ -z "$(diag "$SBX/basecamp.log" 'status' | grep -v -e 'code=wallet_open_elsewhere' -e 'code=approval_not_authorized')" ] ||
  stop "Field status reported something other than wallet_open_elsewhere (or the probe's refusal)"
[ "$B1_SUM" = "$(wsum "$FIXB1")" ] || stop "B1 fixture files changed"
[ -z "$(find "$FIXB1" -name '.field-*' -not -name .field-b1-disposable)" ] || stop "Field left its markers in the B1 fixture"
[ "$BEFORE" = "$(wsum "$W1")" ] || stop "default wallet files changed during the probe launch"
[ "$(nwallets "$SBX")" = "$NW0" ] || stop "a wallet was created during the probe launch"
PRES_SUM="$(shasum -a 256 "$PRES")"
say "PASS: B1 wallet_open_elsewhere reported; module-caller requests refused; no lifecycle reached LEZ Core; fixture unchanged"

say "=== 7. guided launch A5 (fresh LEZ session): restart persistence; named wallet (B2, B3)"
export SANDBOX_ACCESS_POLICY="$WT/scripts/basecamp/policies/lez-core-field-only.json"
unset SANDBOX_STATUS_CHECK
NW0="$(nwallets "$SBX")"
export SANDBOX_STEPS="$RULES
1. Open Field Wallet (do not load field_b1_probe). Check the default wallet's row still reads:
     $LABEL$SUFFIX
   Do not unlock or open any wallet.
2. Create a NAMED wallet called exactly:  $NAMED   and confirm recovery backup.
3. Check the saved-wallet list shows '$LABEL$SUFFIX' and '$NAMED'
   (the named row has no 'shared' suffix). Then quit Basecamp."
export EXPECT_OPS="create_named=ok recovery_backup=ok"
export FORBID_OPS="create open switch restore_named"
bash scripts/basecamp/sandbox.sh --resume "$SBX" 2>&1 | tee "$OUT/bc5-launch5.txt" | tee -a "$R"; rc6=${PIPESTATUS[0]}
[ "$rc6" = 0 ] || stop "launch A5 failed"
# create_named succeeds only when LEZ Core holds no wallet (Field's own
# external-wallet check), and no open or switch ran before it: a fresh session.
[ "$PRES_SUM" = "$(shasum -a 256 "$PRES")" ] || stop "the probe ran again in launch A5"
confirm "After the restart the default row read '$LABEL$SUFFIX', and the list then showed it and '$NAMED' with no suffix on '$NAMED'." ||
  stop "B2 restart label or named-wallet row not confirmed"
[ "$(nwallets "$SBX")" = $((NW0 + 1)) ] || stop "expected exactly one new wallet"
[ "$(label_of "$INIA" "$W1/storage.json")" = "$LABEL" ] || stop "label lost after restart"
[ "$(acct_of "$INIA" "$COPY/storage.json" "$W0ID")" = "$ACCT_LABEL" ] || stop "account name lost after restarts"
[ "$BEFORE" = "$(wsum "$W1")" ] || stop "the default wallet changed while the named wallet was created"
INIA_SUM="$(shasum -a 256 "$INIA")"
say "PASS: B2 label survived restart; named wallet created in a fresh LEZ session and listed separately; default wallet unchanged"

say "=== 8. guided launch B1 (second disposable profile): profile-local metadata (B3)"
unset SANDBOX_ACCESS_POLICY EXPECT_DISPLAY_LABEL EXPECT_DISPLAY_METADATA FORBID_DISPLAY_LABEL
export SANDBOX_STEPS="$RULES
1. Package Manager > install from file, in this order:
     $OUT/lez_core-0.8.0.lgx
     $OUT/field_wallet.lgx
     $OUT/field_wallet_ui.lgx
2. Open Field Wallet > Import wallet > Choose wallet folder… and pick the SAME disposable copy:
     $COPY
   Unlock with the password. Do not rename anything.
3. Check account $W0ID is NOT named '$ACCT_LABEL' (open 'Manage accounts…'). Rename nothing.
   Then quit Basecamp."
export EXPECT_OPS="open=ok"; export FORBID_OPS="create(_named)? restore_named switch"
bash scripts/basecamp/sandbox.sh 2>&1 | tee "$OUT/bc5-launch6.txt" | tee -a "$R"; rc7=${PIPESTATUS[0]}
[ "$rc7" = 0 ] || stop "launch B1 failed"
SBXB="$(sed -n 's/^Sandbox: //p' "$OUT/bc5-launch6.txt" | head -1)"
[ -f "$SBXB/.field-basecamp-sandbox" ] && [ "$SBXB" != "$SBX" ] || stop "no second sandbox"
confirm "In profile B account $W0ID was not named '$ACCT_LABEL'." || stop "B3 isolation not confirmed"
stray="$(find "$SBXB" -type f \( -name display-metadata.ini -o -name field_wallet_ui-display.ini \) -not -path "$SBXB/profile/module_data/field_wallet/*" -not -path "$SBXB/sessions/*")"
[ -z "$stray" ] || stop "profile B display metadata outside its Field instance folder: $stray"
INIB="$(one_ini "$SBXB")" && [ "$(acct_of "$INIB" "$COPY/storage.json" "$W0ID")" = "$ACCT_LABEL" ] && stop "profile A's account name appeared in profile B"
INIB="$(one_ini "$SBXB")" && [ -n "$(label_of "$INIB" "$COPY/storage.json")" ] && stop "profile B stored a wallet label for the shared copy"
[ "$INIA_SUM" = "$(shasum -a 256 "$INIA")" ] || stop "profile A's display metadata changed during profile B"
[ "$(acct_of "$INIA" "$COPY/storage.json" "$W0ID")" = "$ACCT_LABEL" ] || stop "profile A lost its account name"
[ "$COPY_SUM" = "$(wsum "$COPY")" ] || stop "the shared copy changed during profile B"
[ "$BEFORE" = "$(wsum "$W1")" ] || stop "profile A's wallet changed during profile B"
say "PASS: B3 the same storage path carries A's account name in A and not in B: metadata is profile-local${INIB:+ (B: ${INIB#$SBXB/})}"

say "=== results: launches A1-A5, read-back, B1: $rc1 $rc2 $rc3 $rc5 $rc6 $rc4 $rc7 (0 = pass)"
say "Report: $R"
for rc in "$rc1" "$rc2" "$rc3" "$rc4" "$rc5" "$rc6" "$rc7"; do [ "$rc" = 0 ] || stop "guided validation failed"; done
say "PASS: B6 consolidated native regression: compatibility, policy controls, operator boundary, B1, module-caller rejection, B2, B3"
