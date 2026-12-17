#!/usr/bin/env python3
"""Writes src/roots_bundle.h from src/roots.h.

roots.h holds the trusted root certificates as text, which is the form people
can read and check. The firmware itself uses the short form written here: for
each root only its name and its public key, in the order the framework's
lookup expects (sorted by name). Checking a server against this takes one
public key in memory at a time; loading the text form meant unpacking all of
the certificates on every download (about 30 KB).

Run it after changing roots.h:  python firmware/tools/make_roots_bundle.py
"""
import base64, os, re

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "src", "roots.h")
OUT = os.path.join(HERE, "..", "src", "roots_bundle.h")


def item(der, at):
    """One DER item at `at`: (tag, start of its contents, end of the item)."""
    tag = der[at]
    n = der[at + 1]
    at += 2
    if n & 0x80:
        count = n & 0x7F
        n = int.from_bytes(der[at:at + count], "big")
        at += count
    return tag, at, at + n


def name_and_key(der):
    """The subject name and the public key (SubjectPublicKeyInfo) of a certificate, each as whole DER items."""
    _, at, _ = item(der, 0)            # Certificate
    _, at, _ = item(der, at)           # TBSCertificate
    tag, _, end = item(der, at)
    if tag == 0xA0:                    # [0] version, when present
        at = end
    for _ in range(4):                 # serial number, signature algorithm, issuer, validity
        _, _, at = item(der, at)
    subject_at = at
    _, _, at = item(der, at)
    subject = der[subject_at:at]
    _, _, end = item(der, at)
    return subject, der[at:end]


def main():
    text = open(SRC, encoding="utf-8").read()
    labels = re.findall(r"/\* (\S+), valid until", text)
    certs = []
    for block in re.findall(r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----", text, re.S):
        der = base64.b64decode(re.sub(r"[^A-Za-z0-9+/=]", "", block.replace("\\n", "")))
        certs.append(name_and_key(der))
    if len(labels) != len(certs):
        raise SystemExit("roots.h: %d labels for %d certificates" % (len(labels), len(certs)))
    entries = sorted(zip(certs, labels), key=lambda e: e[0][0])
    data = bytearray(len(entries).to_bytes(2, "big"))
    for (subject, key), _ in entries:
        data += len(subject).to_bytes(2, "big") + len(key).to_bytes(2, "big") + subject + key
    lines = [
        "/* Made by tools/make_roots_bundle.py from roots.h: do not edit, change roots.h and run it again.",
        "   The name and public key of each root the bar trusts for HTTPS, sorted by name:",
    ]
    lines += ["   " + label for _, label in entries]
    lines += ["   %d roots, %d bytes. */" % (len(entries), len(data)), "#pragma once", "#include <stdint.h>",
              "static const uint8_t ROOT_BUNDLE[] = {"]
    for at in range(0, len(data), 20):
        lines.append("  " + ",".join("0x%02X" % b for b in data[at:at + 20]) + ",")
    lines.append("};")
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("%d roots, %d bytes -> %s" % (len(entries), len(data), os.path.normpath(OUT)))


if __name__ == "__main__":
    main()
