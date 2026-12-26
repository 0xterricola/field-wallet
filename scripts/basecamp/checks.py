#!/usr/bin/env python3
"""Checks used by scripts/basecamp/sandbox.sh (unit-tested in tests/).

  checks.py prefs-diff BEFORE_DIR AFTER_DIR [--allow DOMAIN:KEY]... [--allow-domain PATTERN]...
      Compare <domain>.plist files. Prints changed key paths with types and
      sizes only (never values). Exit 1 on any change not allowlisted, on a
      new or vanished domain, or on an unreadable file. --allow-domain (a
      shell-style pattern) reports every change in matching domains, creation
      included, without failing: only for a separate test account.
  checks.py scan-markers PATH...
      Exit 1 if a file contains logos-qt-mcp inspector markers. Qt's standard
      qmltooling plugins (libqmldbg_*) are reported as information only: they
      are inert unless the application enables QML debugging.
  checks.py account-label INI STORAGE_PATH ACCOUNT_ID
      Print the account display name stored for ACCOUNT_ID in the wallet at
      STORAGE_PATH (keyed by sha256 of each). Exit 3 when none, 2 unreadable.
  checks.py probe-result JSON
      Check the TEST-ONLY field_b1_probe's result file (B1 / module-caller
      evidence). Prints one PASS/FAIL line per expectation; exit 1 on any FAIL.
  checks.py display-keys INI
      List the keys of Field's display-metadata file (QSettings INI written by
      field_wallet_ui), without values.
  checks.py display-label INI STORAGE_PATH
      Print the wallet display name stored for STORAGE_PATH (Field keys it by
      sha256 of the path). Exit 3 when none is stored, 2 when unreadable.
  checks.py loaded-libs FILE
      FILE lists paths of libraries mapped by the running processes. Exit 1 if
      a Qt QML debug plugin (libqmldbg_*) or a logos-qt-mcp library is loaded.
  checks.py banner HOST PORT
      Connect and print the protocol the listener announces first
      (libp2p multistream, http, none, or unknown).
  checks.py same-policy POLICY EXPECTED
      Exit 0 only if both files hold the same access policy (as JSON).
  checks.py lez-competitors MANIFEST...
      Exit 1 if any installed module other than Field could reach the shared
      LEZ Core session or Field: it declares lez_core or field_wallet as a
      dependency, or it is the JSON-RPC Bridge. Prints one line per module.
  checks.py policy-denials LOG
      Print every "access policy denies 'A' -> 'B'" line of a Basecamp log;
      exit 1 if there is any (another module tried a call the policy refuses).
  checks.py authorization-write FILE SESSION STATE MONITOR_PID BASECAMP_PID CHECK
      Atomically write the testnet live-isolation authorization that Field's
      core reads (src/testnet_activation.h): owner-only, heartbeat = now.
      STATE is authorized or revoked.
  checks.py download-source REPOSITORIES_JSON...
      Package Manager download source of each package_downloader instance
      (repositories.json). Exit 0 only if there is at least one and every one
      is "http" (GitHub only): Basecamp then never starts storage_module's
      network node.
  checks.py foreign-holders LSOF_F_OUTPUT ALLOWED_PID...
      LSOF_F_OUTPUT is `lsof -F p` output for the profile and wallet folders.
      Print every holding PID not in ALLOWED_PID; exit 1 if there is any.
"""
import os, plistlib, re, socket, sys

INSPECTOR_MARKERS = (b"QML_INSPECTOR_PORT", b"Inspector server listening", b"InspectorServer")
QT_QMLDBG = re.compile(r"/qmltooling/libqmldbg_[a-z_]+\.(dylib|so)$")


def _flat(o, p=""):
    out = {}
    if isinstance(o, dict):
        for k, v in o.items():
            out.update(_flat(v, f"{p}/{k}" if p else k))
    else:
        out[p] = o
    return out


def _desc(v):
    return type(v).__name__ + (f" len={len(v)}" if hasattr(v, "__len__") else "")


def prefs_diff(before_dir, after_dir, allow, allow_domains=()):
    """Return (report_lines, violations)."""
    import fnmatch
    lines, bad = [], []
    free = lambda dom: any(fnmatch.fnmatchcase(dom, p) for p in allow_domains)
    names = lambda d: {f[:-6] for f in os.listdir(d) if f.endswith(".plist")}
    b_dom, a_dom = names(before_dir), names(after_dir)
    for dom in sorted(a_dom - b_dom):
        (lines if free(dom) else bad).append(f"new preference domain {dom}")
    for dom in sorted(b_dom - a_dom):
        (lines if free(dom) else bad).append(f"preference domain vanished {dom}")
    for dom in sorted(b_dom & a_dom):
        try:
            b = _flat(plistlib.load(open(os.path.join(before_dir, dom + ".plist"), "rb")))
            a = _flat(plistlib.load(open(os.path.join(after_dir, dom + ".plist"), "rb")))
        except Exception as e:
            bad.append(f"{dom}: unreadable ({type(e).__name__})")
            continue
        for k in sorted(set(a) | set(b)):
            if k in a and k in b and a[k] == b[k]:
                continue
            kind = "added" if k not in b else "removed" if k not in a else "changed"
            line = f"{dom}: {kind} {k} [{_desc(b[k]) if k in b else '-'} -> {_desc(a[k]) if k in a else '-'}]"
            lines.append(line)
            if f"{dom}:{k}" not in allow and not free(dom):
                bad.append(line)
    return lines, bad


def scan_markers(paths):
    """Return (inspector_hits, qt_qmldbg_plugins)."""
    hits, qt = [], []
    files = []
    for p in paths:
        if os.path.isdir(p):
            for root, _, fs in os.walk(p):
                files += [os.path.join(root, f) for f in fs]
        elif os.path.isfile(p):
            files.append(p)
    for f in files:
        if QT_QMLDBG.search(f):
            qt.append(f)
            continue
        try:
            data = open(f, "rb").read()
        except OSError:
            continue
        if any(m in data for m in INSPECTOR_MARKERS):
            hits.append(f)
    return hits, qt


def loaded_libs(listing):
    bad = []
    for line in listing.splitlines():
        path = line.strip()
        if QT_QMLDBG.search(path) or "qml-inspector" in path or "logos-qt-mcp" in path:
            bad.append(path)
    return sorted(set(bad))


def ini_entries(path):
    """QSettings IniFormat: [section] then key=value; '\\' in a key is '/',
    %XX is an escaped byte; [General] holds top-level keys."""
    import urllib.parse
    out, section = {}, "General"
    for raw in open(path, encoding="utf-8"):
        line = raw.strip()
        if not line or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = urllib.parse.unquote(line[1:-1].replace("\\", "/"))
            continue
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = urllib.parse.unquote(key.strip().replace("\\", "/"))
        value = value.strip()
        if len(value) >= 2 and value[0] == '"' and value[-1] == '"':
            value = value[1:-1].replace('\\"', '"').replace("\\\\", "\\")
        out[key if section == "General" else section + "/" + key] = value
    return out


def wallet_display_key(storage_path):
    import hashlib
    return "walletDisplay/" + hashlib.sha256(storage_path.encode("utf-8")).hexdigest()


def display_label(ini, storage_path):
    return ini_entries(ini).get(wallet_display_key(storage_path) + "/displayName")


PROBE_EXPECT = [
    # (label, path in the result, predicate)
    ("probe enabled only by the validation sandbox", ("active",), lambda v: v is True),
    ("LEZ Core had no wallet open before the probe (fresh session)", ("steps", "lez_before", "wallet_open"), lambda v: v is False),
    ("probe opened the disposable fixture copy in the shared LEZ Core", ("steps", "lez_open", "rc"), lambda v: v == 0),
    ("LEZ Core reports a wallet open by another caller", ("steps", "lez_after", "wallet_open"), lambda v: v is True),
    ("module caller refused: metadata location", ("steps", "field_metadata_location", "code"), lambda v: v == "approval_not_authorized"),
    ("metadata location refusal disclosed no path", ("steps", "field_metadata_location", "discloses_path"), lambda v: v is False),
    ("module caller refused: wallet_create_named", ("steps", "field_create_named", "code"), lambda v: v == "approval_not_authorized"),
    ("module caller refused: wallet_status", ("steps", "field_status", "code"), lambda v: v == "approval_not_authorized"),
    ("probe completed and still holds the fixture", ("steps", "done", "completed"), lambda v: v is True),
]


def probe_result(path):
    """Return (lines, failed) for a field_b1_probe result file."""
    import json
    try:
        data = json.load(open(path))
    except (OSError, ValueError) as e:
        return ["FAIL  probe result unreadable: %s" % e.__class__.__name__], True
    lines, failed = [], False
    for label, keys, pred in PROBE_EXPECT:
        v = data
        for k in keys:
            v = v.get(k) if isinstance(v, dict) else None
        good = pred(v)
        failed |= not good
        lines.append(("PASS  " if good else "FAIL  ") + label + ("" if good else " (got %r)" % (v,)))
    for step in ("field_metadata_location", "field_create_named", "field_status"):
        o = (data.get("steps") or {}).get(step) or {}
        if o.get("ok") is True:
            failed = True
            lines.append("FAIL  Field answered %s to the probe" % step)
    return lines, failed


def account_label(ini, storage_path, account_id):
    import hashlib
    key = (wallet_display_key(storage_path) + "/accountNames/"
           + hashlib.sha256(account_id.encode("utf-8")).hexdigest())
    return ini_entries(ini).get(key)


def banner(host, port, timeout=3.0):
    try:
        s = socket.create_connection((host, int(port)), timeout=timeout)
    except Exception as e:
        return f"unreachable ({type(e).__name__})"
    try:
        s.settimeout(timeout)
        try:
            data = s.recv(64)
        except socket.timeout:
            s.sendall(b"GET / HTTP/1.0\r\n\r\n")
            try:
                data = s.recv(64)
            except socket.timeout:
                data = b""
    finally:
        s.close()
    if b"/multistream/" in data:
        return "libp2p multistream"
    if data.startswith(b"HTTP/"):
        return "http"
    return "none" if not data else "unknown"


# Field's own two calls into the shared session; nothing else may be installed
# with a path to LEZ Core or to Field during a testnet activation session.
ALLOWED_DEPENDENCIES = {"field_wallet": {"lez_core"}, "field_wallet_ui": {"field_wallet"}}
GUARDED_TARGETS = {"lez_core", "field_wallet"}
BRIDGE = re.compile(r"json[_-]?rpc", re.IGNORECASE)


def same_policy(path, expected):
    import json
    with open(path) as a, open(expected) as b:
        return json.load(a) == json.load(b)


def lez_competitors(manifests):
    """Installed modules, other than Field's own, that could reach LEZ Core or Field."""
    import json
    found = []
    for path in manifests:
        try:
            with open(path) as f:
                m = json.load(f)
        except (OSError, ValueError):
            found.append("%s: unreadable manifest" % path)
            continue
        name = str(m.get("name", ""))
        deps = m.get("dependencies") or []
        deps = {str(d) for d in deps} if isinstance(deps, list) else {"<unparsed>"}
        if BRIDGE.search(name):
            found.append("%s: JSON-RPC Bridge installed" % name)
            continue
        reach = (deps & GUARDED_TARGETS) - ALLOWED_DEPENDENCIES.get(name, set())
        if reach or "<unparsed>" in deps:
            found.append("%s: depends on %s" % (name or path, ", ".join(sorted(reach or deps))))
    return found


def adapter_competitors(manifests):
    """The adapter is the sole wallet writer; only the exact reference app
    and trusted Field UI may call it in this isolated acceptance profile."""
    import json
    found=[]
    allowed={"field_wallet":set(),"field_wallet_ui":{"field_wallet"},
             "testimonial":{"field_wallet"},"testimonial_ui":{"testimonial"}}
    for path in manifests:
        try:
            with open(path) as f:m=json.load(f)
        except (OSError,ValueError):found.append(str(path)+": unreadable manifest");continue
        if not isinstance(m,dict) or not isinstance(m.get("name"),str) or not m["name"]:
            found.append(str(path)+": malformed manifest");continue
        name=m["name"];deps=m.get("dependencies",[])
        if deps is None: deps=[]
        if name=="lez_core" or BRIDGE.search(str(name)):
            found.append(str(name)+": competing runtime or bridge");continue
        if not isinstance(deps,list) or any(not isinstance(x,str) for x in deps):
            found.append(str(name)+": unparsed dependencies");continue
        reach=set(deps)&{"lez_core","field_wallet","testimonial"}
        if reach-allowed.get(name,set()) or (name in allowed and set(deps)!=allowed[name]):
            found.append(str(name)+": unexpected adapter dependencies")
    return found


POLICY_DENIAL = re.compile(r"access policy denies '([^']*)' -> '([^']*)'")


def policy_denials(log_text):
    return [m.group(0) for m in POLICY_DENIAL.finditer(log_text)]


AUTHORIZATION_STATES = ("authorized", "revoked")


def write_authorization(path, session, state, monitor_pid, basecamp_pid, check, now=None):
    """Atomic, owner-only write of the testnet authorization (schema v1)."""
    import json, tempfile, time
    if state not in AUTHORIZATION_STATES:
        raise ValueError("state must be authorized or revoked")
    if not re.fullmatch(r"[0-9a-f]{32}", session):
        raise ValueError("session must be 32 lowercase hex characters")
    doc = {"version": 1, "session": session, "state": state,
           "heartbeat": int(time.time() if now is None else now),
           "monitorPid": int(monitor_pid), "basecampPid": int(basecamp_pid),
           "checks": int(check)}
    folder = os.path.dirname(os.path.abspath(path))
    fd, tmp = tempfile.mkstemp(prefix=os.path.basename(path) + ".", dir=folder)
    try:
        os.fchmod(fd, 0o600)
        with os.fdopen(fd, "w") as f:
            json.dump(doc, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise
    return doc


def download_sources(paths):
    """[(path, source or reason)] and whether every one is GitHub only."""
    import json
    found = []
    for path in paths:
        try:
            with open(path) as f:
                doc = json.load(f)
            source = doc.get("downloadSource") if isinstance(doc, dict) else None
            found.append((path, source if isinstance(source, str) else "unset"))
        except (OSError, ValueError):
            found.append((path, "unreadable"))
    ok = bool(found) and all(source == "http" for _, source in found)
    return found, ok


def foreign_holders(lsof_output, allowed):
    allowed = {str(p) for p in allowed}
    holders = {line[1:] for line in lsof_output.splitlines() if line.startswith("p") and line[1:].isdigit()}
    return sorted(holders - allowed, key=int)



def open_activation_directory(path):
    import os
    # Open each component relative to a pinned parent descriptor.
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    fd = os.open("/", flags)
    try:
        for component in path.split("/"):
            if not component:
                continue
            child = os.open(component, flags, dir_fd=fd)
            os.close(fd)
            fd = child
        return fd
    except BaseException:
        os.close(fd)
        raise

def prepare_activation_files(sandbox, disposable):
    """Replace activation files without following symlinks or hardlinks."""
    import os
    import secrets
    import stat

    sandbox = os.path.abspath(sandbox)
    disposable = os.path.abspath(disposable)

    if (sandbox == disposable or
            os.path.commonpath([sandbox, disposable]) != sandbox):
        raise ValueError("disposable root is outside sandbox")

    def validate_leaf(fd, name):
        try:
            info = os.stat(name, dir_fd=fd, follow_symlinks=False)
        except FileNotFoundError:
            return

        if (not stat.S_ISREG(info.st_mode) or
                info.st_uid != os.geteuid() or
                info.st_nlink != 1):
            raise ValueError("unsafe activation file: " + name)

    def atomic_replace(fd, name, contents):
        temp = "." + name + ".tmp-" + secrets.token_hex(16)
        flags = (os.O_WRONLY | os.O_CREAT |
                 os.O_EXCL | os.O_NOFOLLOW)

        raw_fd = os.open(temp, flags, 0o600, dir_fd=fd)
        try:
            with os.fdopen(raw_fd, "wb") as f:
                os.fchmod(f.fileno(), 0o600)
                f.write(contents)
                f.flush()
                os.fsync(f.fileno())
                info = os.fstat(f.fileno())
                identity = "%d:%d" % (info.st_dev, info.st_ino)

            # Recheck the destination immediately before replacement.
            validate_leaf(fd, name)
            os.replace(temp, name, src_dir_fd=fd, dst_dir_fd=fd)
            return identity
        finally:
            try:
                os.unlink(temp, dir_fd=fd)
            except FileNotFoundError:
                pass

    sandbox_fd = open_activation_directory(sandbox)
    try:
        disposable_fd = open_activation_directory(disposable)
        try:
            entries = (
                (disposable_fd, ".field-wallet-v04-disposable",
                 b"field-wallet-v04-disposable\n"),
                (sandbox_fd, "testnet-monitor.txt", b""),
            )

            # Refuse either unsafe leaf before changing either file.
            for fd, name, _ in entries:
                validate_leaf(fd, name)

            for fd, name, contents in entries:
                identity = atomic_replace(fd, name, contents)

            # The monitor file is the final entry.
            return identity
        finally:
            os.close(disposable_fd)
    finally:
        os.close(sandbox_fd)



def access_monitor_file(sandbox, expected, operation, message=None):
    """Access only the regular file created for this activation session."""
    import os
    import stat
    import sys
    import shutil

    if operation not in ("verify", "append", "read"):
        raise ValueError("unsupported monitor operation")

    if operation == "append" and message is None:
        raise ValueError("missing monitor message")

    directory = open_activation_directory(os.path.abspath(sandbox))

    try:
        flags = os.O_NOFOLLOW | os.O_NONBLOCK
        flags |= (os.O_WRONLY | os.O_APPEND
                  if operation == "append" else os.O_RDONLY)

        # No creation or truncation on subsequent access.
        fd = os.open("testnet-monitor.txt", flags, dir_fd=directory)
        try:
            info = os.fstat(fd)
            identity = "%d:%d" % (info.st_dev, info.st_ino)

            if (not stat.S_ISREG(info.st_mode) or
                    info.st_uid != os.geteuid() or
                    info.st_nlink != 1 or
                    stat.S_IMODE(info.st_mode) != 0o600 or
                    identity != expected):
                raise ValueError("monitor file identity changed")

            if operation == "append":
                with os.fdopen(os.dup(fd), "ab") as stream:
                    stream.write((message + "\n").encode("utf-8"))
                    stream.flush()
            elif operation == "read":
                with os.fdopen(os.dup(fd), "rb") as stream:
                    shutil.copyfileobj(stream, sys.stdout.buffer)

        finally:
            os.close(fd)
    finally:
        os.close(directory)



def write_guarded_authorization(path, session, monitor_pid,
                                basecamp_pid, check, sandbox, expected):
    """Issue authorization only with verified monitor identity."""
    access_monitor_file(sandbox, expected, "verify")

    doc = write_authorization(
        path, session, "authorized", monitor_pid, basecamp_pid, check
    )

    try:
        access_monitor_file(sandbox, expected, "verify")
    except (OSError, ValueError):
        # Do not return a successful renewal when the monitor changed
        # during checkpoint publication. Revoke before returning failure.
        # The shell also revokes, marks the session permanently revoked,
        # and terminates Basecamp if revocation cannot be persisted.
        write_authorization(
            path, session, "revoked", monitor_pid, basecamp_pid, check
        )
        raise

    return doc


def main(argv):
    if len(argv) < 2:
        print(__doc__); return 2
    cmd = argv[1]
    if cmd == "prefs-diff":
        allow = {argv[i + 1] for i, a in enumerate(argv) if a == "--allow" and i + 1 < len(argv)}
        domains = [argv[i + 1] for i, a in enumerate(argv) if a == "--allow-domain" and i + 1 < len(argv)]
        lines, bad = prefs_diff(argv[2], argv[3], allow, domains)
        for l in lines:
            print(("ALLOWED  " if l not in bad else "CHANGED  ") + l)
        for b in bad:
            if b not in lines:
                print("CHANGED  " + b)
        return 1 if bad else 0
    if cmd == "scan-markers":
        hits, qt = scan_markers(argv[2:])
        for q in qt:
            print("INFO  Qt QML debug plugin present (inert unless debugging is enabled): " + q)
        for h in hits:
            print("HIT   logos-qt-mcp inspector marker: " + h)
        return 1 if hits else 0
    if cmd == "loaded-libs":
        bad = loaded_libs(open(argv[2]).read())
        for b in bad:
            print("LOADED  " + b)
        return 1 if bad else 0
    if cmd == "account-label":
        try:
            label = account_label(argv[2], argv[3], argv[4])
        except OSError:
            return 2
        if label is None:
            return 3
        print(label); return 0
    if cmd == "probe-result":
        lines, failed = probe_result(argv[2])
        print("\n".join(lines))
        return 1 if failed else 0
    if cmd == "display-keys":
        try:
            entries = ini_entries(argv[2])
        except OSError:
            return 2
        for k in sorted(entries):
            print(k)
        return 0
    if cmd == "display-label":
        try:
            label = display_label(argv[2], argv[3])
        except OSError:
            return 2
        if label is None:
            return 3
        print(label); return 0
    if cmd == "banner":
        print(banner(argv[2], argv[3])); return 0
    if cmd == "same-policy":
        try:
            return 0 if same_policy(argv[2], argv[3]) else 1
        except (OSError, ValueError):
            return 2
    if cmd == "adapter-competitors":
        found=adapter_competitors(argv[2:])
        for f in found:print("COMPETITOR  "+f)
        return 1 if found else 0
    if cmd == "lez-competitors":
        found = lez_competitors(argv[2:])
        for f in found:
            print("COMPETITOR  " + f)
        return 1 if found else 0
    if cmd == "activation-files":
        try:
            print(prepare_activation_files(argv[2], argv[3]))
        except (OSError, ValueError, IndexError) as e:
            print("activation-files: %s" % e, file=sys.stderr)
            return 2
        return 0
    if cmd == "monitor-file":
        try:
            access_monitor_file(
                argv[2], argv[3], argv[4],
                argv[5] if len(argv) > 5 else None
            )
        except (OSError, ValueError, IndexError) as e:
            print("monitor-file: %s" % e, file=sys.stderr)
            return 2
        return 0
    if cmd == "authorization-write":
        try:
            if len(argv) == 10 and argv[4] == "authorized":
                write_guarded_authorization(
                    argv[2], argv[3], argv[5], argv[6], argv[7],
                    argv[8], argv[9]
                )
            elif len(argv) == 8:
                write_authorization(
                    argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]
                )
            else:
                raise ValueError("invalid authorization-write arguments")
        except (OSError, ValueError, IndexError) as e:
            print("authorization-write: %s" % e, file=sys.stderr)
            return 2
        return 0
    if cmd == "download-source":
        found, ok = download_sources(argv[2:])
        if not found:
            print("no package_downloader settings (download source never set)")
        for path, source in found:
            print("%s: %s" % (path, source))
        return 0 if ok else 1
    if cmd == "foreign-holders":
        try:
            found = foreign_holders(open(argv[2]).read(), argv[3:])
        except OSError:
            return 2
        for pid in found:
            ps = os.popen("ps -o command= -p %s 2>/dev/null" % pid).read().strip()[:120]
            print("FOREIGN  pid %s %s" % (pid, ps))
        return 1 if found else 0
    if cmd == "policy-denials":
        try:
            lines = policy_denials(open(argv[2], errors="replace").read())
        except OSError:
            return 2
        for l in lines:
            print("DENIED  " + l)
        return 1 if lines else 0
    print(__doc__); return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
