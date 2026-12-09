#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Axo (AION)
"""The player as one page: web/player.html with the WebAssembly (make player) inlined.
  web/make_player.py AION.wasm web/player.html OUT.html"""
import base64
import sys
from pathlib import Path

if len(sys.argv) != 4:
    sys.exit(__doc__)
wasm, page, out = (Path(a) for a in sys.argv[1:])
html = page.read_text()
if html.count('"/*WASM*/"') != 1:
    sys.exit("make_player.py: the page needs one \"/*WASM*/\"")
html = html.replace('"/*WASM*/"', '"' + base64.b64encode(wasm.read_bytes()).decode() + '"')
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(html)
print(f"{out}: {len(html)} bytes")
