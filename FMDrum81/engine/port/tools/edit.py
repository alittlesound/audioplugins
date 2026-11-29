#!/usr/bin/env python3
"""Replace one exact block in a file, keeping its CRLF/LF style. Usage from Python: edit(path, old, new)."""
def edit(p, old, new):
    b = open(p, 'rb').read(); crlf = b'\r\n' in b; s = b.decode().replace('\r\n', '\n')
    assert old in s, (p, old[:60]); s = s.replace(old, new, 1)
    if crlf: s = s.replace('\n', '\r\n')
    open(p, 'wb').write(s.encode())
