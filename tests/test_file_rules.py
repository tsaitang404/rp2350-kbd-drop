#!/usr/bin/env python3
"""Small host-side regression tests for the file classification contract."""

import base64


MAGICS = (
    b"\x89PNG",
    b"\xff\xd8\xff",
    b"GIF8",
    b"PK\x03\x04",
    b"\x1f\x8b",
    b"7z\xbc\xaf\x27\x1c",
    b"\x7fELF",
    b"%PDF",
    b"MZ",
    b"Rar!\x1a\x07",
)


def keyboard_ascii(data: bytes) -> bool:
    return all(0x20 <= b <= 0x7E or b in (9, 10, 13) for b in data)


def classify(data: bytes) -> str:
    if any(data.startswith(magic) for magic in MAGICS):
        return "base64"
    return "ascii" if keyboard_ascii(data) else "base64"


def test_contract() -> None:
    assert classify(b"#!/bin/sh\necho ok\n") == "ascii"
    assert classify(b"iVBORw0KGgoAAAANSUhEUg==") == "ascii"
    assert classify(b"\x89PNG\r\n\x1a\n") == "base64"
    assert classify(b"\x00\x01\x02") == "base64"
    assert classify("你好".encode("utf-8")) == "base64"
    assert base64.b64decode(base64.b64encode("你好".encode())) == "你好".encode()


if __name__ == "__main__":
    test_contract()
    print("file rules: ok")
