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
    env = {**os.environ, "PROGVORAZ_LANG": "es", "PROGVORAZ_EXCHANGE_SOURCE": "stub"}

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
    # Rejected unequal value and declined exchanges leave stock untouched.
    before = (root / "stock.txt").read_bytes()
    rejected = run("euro\nespecifico\n1\n0\n0\n0\n1\n0\nsalir\n")
    assert "valores diferentes" in rejected, rejected
    assert (root / "stock.txt").read_bytes() == before
    declined = run("euro\nespecifico\n1\n0\n0\n0\n1\n3\nn\nsalir\n")
    assert "Valor del cambio=5" in declined, declined
    assert (root / "stock.txt").read_bytes() == before
    applied = run("euro\nespecifico\n1\n0\n0\n0\n1\n3\ns\nsalir\n")
    assert "Cambio especifico aplicado." in applied, applied
    assert (root / "stock.txt").read_text().split() == ["euro", "2", "1", "1"]

    (root / "monedas.txt").write_text("euro\n5\n2\n1\ndolar\n1\n", encoding="utf-8")
    (root / "stock.txt").write_text("euro\n2\n1\n1\ndolar\n9\n", encoding="utf-8")
    literal = "1." + "0" * 39 + "1"
    (root / "rates_stub.json").write_text('{"EUR_USD":' + literal + '}', encoding="utf-8")
    before = (root / "stock.txt").read_bytes()
    amount = 10**40
    converted = run(f"euro\nconvertir\neuro\n{amount}\ndolar\nn\nsalir\n")
    assert f"Destino={amount+1}" in converted, converted
    assert (root / "stock.txt").read_bytes() == before
    import json
    exported = run("snapshot\nreporte\njson\nsalir\n")
    assert "Archivo generado: stock_snapshot.txt" in exported, exported
    assert (root / "stock_snapshot.txt").read_bytes() == before
    assert json.loads((root / "stock_out.json").read_text())["monedas"]
    assert (root / "reporte_global.txt").stat().st_size > 0
    run("euro\ncalcular\n1\ns\nsalir\n")
    changed = (root / "stock.txt").read_bytes()
    assert changed != before
    run("restaurar\nn\nsalir\n")
    assert (root / "stock.txt").read_bytes() == changed
    restored = run("restaurar\ns\nsalir\n")
    assert "Stock restaurado" in restored, restored
    assert (root / "stock.txt").read_text().split() == before.decode().split()
    before = (root / "stock.txt").read_bytes()
    sale = run("euro\ncaja\n3\n10\nn\nsalir\n")
    assert "Devolucion=7" in sale and "Cambio exacto=7" in sale, sale
    assert (root / "stock.txt").read_bytes() == before
    short = run("euro\ncaja\n10\n3\nsalir\n")
    assert "Pago insuficiente." in short, short
    equal = run("euro\ncaja\n10\n10\nsalir\n")
    assert "Devolucion=0" in equal, equal
    assert (root / "stock.txt").read_bytes() == before
    committed = run("euro\ncaja\n3\n10\ns\nsalir\n")
    assert "Stock actualizado correctamente." in committed, committed
    assert (root / "stock.txt").read_text().split() == ["euro", "1", "-1", "1", "dolar", "9"]
    print("PASS: portable GUI exact, nearest, range, unlimited and transaction")
