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
  checks.py loaded-libs FILE
      FILE lists paths of libraries mapped by the running processes. Exit 1 if
      a Qt QML debug plugin (libqmldbg_*) or a logos-qt-mcp library is loaded.
  checks.py banner HOST PORT
      Connect and print the protocol the listener announces first
      (libp2p multistream, http, none, or unknown).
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
    if cmd == "banner":
        print(banner(argv[2], argv[3])); return 0
    print(__doc__); return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
