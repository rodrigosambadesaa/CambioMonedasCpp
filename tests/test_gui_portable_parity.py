#!/usr/bin/env python3
"""Exercise real portable GUI calculations, ranges, modes and stock commits."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(prefix="portable-gui-parity-") as directory:
    root = Path(directory)
    (root / "monedas.txt").write_text("euro\n5\n2\n1\n", encoding="utf-8")
    initial = "euro\n2\n3\n4\n"
    (root / "stock.txt").write_text(initial, encoding="utf-8")
    env = {**os.environ, "PROGVORAZ_LANG": "es"}

    def run(commands):
        result = subprocess.run([str(binary)], input=commands, cwd=root,
                                env=env, capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, (result.stdout, result.stderr)
        return result.stdout

    preview = run("euro\nresumen\ncalcular\n7\nn\nlimite\n6\n=2\nn\nsalir\n")
    assert "Piezas=9" in preview and "ValorCentimos=20" in preview, preview
    assert "Cambio exacto=7" in preview and "Cambio exacto=6" in preview, preview
    assert (root / "stock.txt").read_text() == initial
    nearest = run("euro\ncalcular\n99\nn\nsalir\n")
    assert "Cambio cercano=20" in nearest and "Faltante=79" in nearest, nearest
    unlimited = run("euro\nmodo\nilimitado\ncalcular\n99\nsalir\n")
    assert "Cambio exacto=99" in unlimited, unlimited
    assert (root / "stock.txt").read_text() == initial
    committed = run("euro\ncalcular\n7\ns\nsalir\n")
    assert "Stock actualizado correctamente." in committed, committed
    tokens = (root / "stock.txt").read_text().split()
    assert tokens == ["euro", "1", "2", "4"], tokens
    print("PASS: portable GUI exact, nearest, range, unlimited and transaction")
