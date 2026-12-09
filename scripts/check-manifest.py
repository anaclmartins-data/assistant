#!/usr/bin/env python3
"""Verify an Alma release manifest against the built firmware image.

The same rules the device enforces before any OTA download
(firmware/src/alma_manifest.c) and that CI enforces on every build:
  - manifest is valid JSON with version/board/url/sha256/size
  - version matches the version the build was asked for, and is X.Y.Z
  - board is muse-gadget-waveshare-s3-18 (this repo builds one board only)
  - url is under this repo's releases (anaclmartins-data/assistant)
  - sha256 is 64 hex chars AND matches the image file, recomputed here
  - size matches the image file AND fits the 4 MiB OTA slot

Usage: scripts/check-manifest.py <manifest.json> <image.bin> <version>
Exit 0 when everything checks out, 1 with a reason on stderr otherwise.
"""
import hashlib
import json
import re
import sys

SLOT_SIZE = 4 * 1024 * 1024  # 4 MiB per OTA slot (SDK partitions_muse.csv)
BOARD = "muse-gadget-waveshare-s3-18"
URL_PREFIX = "https://github.com/anaclmartins-data/assistant/releases/download/"


def fail(msg):
    print(f"check-manifest: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def main():
    if len(sys.argv) != 4:
        print("usage: check-manifest.py <manifest.json> <image.bin> <version>", file=sys.stderr)
        sys.exit(2)
    manifest_path, image_path, version = sys.argv[1:4]
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        fail(f"version must be X.Y.Z, got {version!r}")

    try:
        with open(manifest_path, encoding="utf-8") as f:
            m = json.load(f)
    except (OSError, json.JSONDecodeError) as e:
        fail(f"cannot read manifest {manifest_path}: {e}")
    if not isinstance(m, dict):
        fail("manifest is not a JSON object")

    for field in ("version", "board", "url", "sha256", "size"):
        if field not in m:
            fail(f"manifest has no {field}")
    if m["version"] != version:
        fail(f"manifest version {m['version']!r} != built version {version!r}")
    if m["board"] != BOARD:
        fail(f"manifest board {m['board']!r} != {BOARD!r} (wrong-board image)")
    if not isinstance(m["url"], str) or not m["url"].startswith(URL_PREFIX):
        fail(f"manifest url {m.get('url')!r} is not under {URL_PREFIX}")
    if not isinstance(m["sha256"], str) or not re.fullmatch(r"[0-9a-fA-F]{64}", m["sha256"]):
        fail("manifest sha256 is not 64 hex chars")
    if not isinstance(m["size"], int) or isinstance(m["size"], bool):
        fail("manifest size is not an integer")
    if m["size"] <= 0:
        fail("manifest size is 0")
    if m["size"] > SLOT_SIZE:
        fail(f"firmware size {m['size']} is bigger than the OTA slot ({SLOT_SIZE})")

    try:
        with open(image_path, "rb") as f:
            data = f.read()
    except OSError as e:
        fail(f"cannot read image {image_path}: {e}")
    actual_sha = hashlib.sha256(data).hexdigest()
    if actual_sha != m["sha256"].lower():
        fail("manifest sha256 does not match the image file")
    if len(data) != m["size"]:
        fail(f"manifest size {m['size']} != image size {len(data)}")
    if len(data) > SLOT_SIZE:
        fail(f"image size {len(data)} is bigger than the OTA slot ({SLOT_SIZE})")

    print(f"check-manifest: OK: v{version} board={BOARD} size={len(data)} sha256={actual_sha[:12]}...")


if __name__ == "__main__":
    main()
