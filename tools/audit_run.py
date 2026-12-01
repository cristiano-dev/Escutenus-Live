#!/usr/bin/env python3
"""Reconfere texto e registra contagens a partir do log bruto de uma execução de loopback."""

import argparse
import json
from pathlib import Path
from collections import Counter
from benchmark import verify_loopback

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("folder", type=Path)
    folder = p.parse_args().folder

    def load(name):
        return [
            json.loads(line)
            for line in (folder / name).read_text(encoding="utf-8").splitlines()
        ]

    trace = load("simulador.jsonl")
    audit = verify_loopback(trace, load("eventos.jsonl"))
    audit["eventos"] = dict(Counter(e["evento"] for e in trace))
    print(json.dumps(audit, ensure_ascii=False, indent=2))
    raise SystemExit(0 if audit["texto_identico"] else 1)
