#!/usr/bin/env python3
"""Keep each edited firmware file in the same line-ending style as upstream (CRLF files stay CRLF)."""
import os, sys
up = sys.argv[1] if len(sys.argv) > 1 else '/home/claude/src/lxr-desktop-app/Core'
here = os.path.join(os.path.dirname(__file__), '..', '..', 'firmware')
for root, _, files in os.walk(here):
    for f in files:
        p = os.path.join(root, f); u = os.path.join(up, os.path.relpath(p, here))
        if not os.path.exists(u): continue
        ub = open(u, 'rb').read(); mb = open(p, 'rb').read()
        if ub != mb and b'\r\n' in ub:
            nb = mb.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
            if nb != mb: open(p, 'wb').write(nb); print('eol fixed', os.path.relpath(p, here))
