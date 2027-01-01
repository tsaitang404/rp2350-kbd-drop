"""Verify a single firmware-generated Base64 capture against its original file."""

import argparse
import base64
import hashlib
from pathlib import Path
import re


def decode_capture(capture: bytes, original: Path) -> bytes:
    lines = capture.replace(b"\r\n", b"\n").split(b"\n", 2)
    if len(lines) != 3:
        raise ValueError("expected filename, SHA-256 and Base64 body")
    name, digest, body = lines
    if name != original.name.encode("ascii"):
        raise ValueError("the first line does not match the original filename")
    if not re.fullmatch(rb"[0-9a-f]{64}", digest):
        raise ValueError("the second line must contain 64 lowercase hex digits")

    encoded = body.replace(b"\n", b"")
    decoded = base64.b64decode(encoded, validate=True)
    if base64.b64encode(decoded) != encoded:
        raise ValueError("Base64 padding or trailing bits are invalid")
    reference = original.read_bytes()
    expected = hashlib.sha256(reference).hexdigest()
    print(f"Original SHA-256  {expected}")
    print(f"Header SHA-256    {digest.decode('ascii')}")
    print(f"Decoded SHA-256   {hashlib.sha256(decoded).hexdigest()}")
    if expected.encode("ascii") != digest:
        raise ValueError("the SHA-256 line differs from the original file")
    if decoded != reference:
        raise ValueError("decoded bytes differ from the original file")
    return decoded


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("original", type=Path)
    parser.add_argument("--output", type=Path, help="write verified bytes to a new file")
    args = parser.parse_args()
    try:
        data = decode_capture(args.capture.read_bytes(), args.original)
        if args.output:
            # Never use the received filename as an output path or overwrite a file.
            with args.output.open("xb") as out:
                out.write(data)
    except (ValueError, OSError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(f"PASS: filename, SHA-256 and all {len(data)} decoded bytes match")
