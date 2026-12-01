#!/usr/bin/env python3
"""Cruza 20 min em uma única sessão a partir de uma cópia derivada do WAV fornecido."""

import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import wave


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("config", "runner", "output"):
        p.add_argument("--" + name, type=Path, required=True)
    args = p.parse_args()
    cfg = json.loads(args.config.read_text(encoding="utf-8"))
    if not cfg.get("diar"):
        p.error("Configure o modelo de diarização")
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "longa.wav"
        with wave.open(cfg["wav"], "rb") as src, wave.open(str(path), "wb") as dst:
            dst.setparams(src.getparams())
            one = src.getnframes() / src.getframerate()
            if one < 1:
                p.error("WAV muito curto")
            duration = 0
            while duration < 1220:
                src.rewind()
                while data := src.readframes(32768):
                    dst.writeframesraw(data)
                gap = bytes(
                    src.getsampwidth() * src.getnchannels() * src.getframerate() * 2
                )
                dst.writeframesraw(gap)
                duration += one + 2
        cfg.update(wav=str(path), grammar="", source="wav", realtime=False)
        config = Path(tmp) / "sessao.json"
        config.write_text(json.dumps(cfg), encoding="utf-8")
        totals = [0, 0]
        last_source = -1
        status = None
        build = runtime = None
        with subprocess.Popen(
            [str(args.runner.resolve()), str(config)],
            stdout=-1,
            text=True,
            encoding="utf-8",
        ) as proc:
            for line in proc.stdout:
                e = json.loads(line)
                if e["type"] == "build":
                    build = e
                if e["type"] == "ready":
                    runtime = e
                if e["type"] == "level":
                    if e["sourceFrame"] <= last_source:
                        raise RuntimeError("Relógio de origem regrediu")
                    last_source = e["sourceFrame"]
                if e["type"] == "final":
                    for w in e["words"]:
                        if w["speaker"] > 0:
                            totals[int(w["start"] >= 1200000)] += 1
                status = e["type"]
            if proc.wait() or status != "done" or min(totals) == 0:
                raise RuntimeError(f"Falha do ensaio longo {status}, contagem {totals}")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(
                dict(
                    duracao_s=duration,
                    build=build,
                    runtime=runtime,
                    palavras_rotuladas_antes_de_20_min=totals[0],
                    palavras_rotuladas_apos_20_min=totals[1],
                    resultado="continuidade de sessão e presença de rótulos após horizonte de compactação",
                    avaliacao_temporal="pendente de referência humana",
                ),
                ensure_ascii=False,
                indent=2,
            ),
            encoding="utf-8",
        )
        print(args.output)


if __name__ == "__main__":
    main()
