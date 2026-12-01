"""Ensaio opcional com modelos: silêncio, ruído e mistura de dois trechos do WAV local."""

import argparse
import array
import json
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import wave


def decode(data):
    samples = array.array("h")
    samples.frombytes(data)
    if sys.byteorder != "little":
        samples.byteswap()
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("runner", "config", "output"):
        parser.add_argument("--" + key, required=True, type=Path)
    args = parser.parse_args()
    cfg = json.loads(args.config.read_text(encoding="utf-8"))
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary)
        with wave.open(cfg["wav"], "rb") as src:
            rate = src.getframerate()
            if (src.getnchannels(), src.getsampwidth(), rate) != (
                1,
                2,
                16000,
            ) or src.getnframes() < rate * 25:
                parser.error("Use referência mono 16 kHz PCM16 de pelo menos 25 s")
            src.setpos(rate * 2)
            first = decode(src.readframes(rate * 3))
            src.setpos(rate * 22)
            second = decode(src.readframes(rate * 3))
        rng = random.Random(42)
        samples = array.array("h", [0]) * rate
        samples.extend(rng.randrange(-256, 257) for _ in range(rate))
        samples.extend((a + b) // 2 for a, b in zip(first, second))
        samples.extend(second)
        samples.extend([0] * rate)
        if sys.byteorder != "little":
            samples.byteswap()
        wav = folder / "derivado.wav"
        with wave.open(str(wav), "wb") as out:
            out.setparams((1, 2, rate, 0, "NONE", "PCM"))
            out.writeframes(samples.tobytes())
        cfg.update(
            wav=str(wav), source="wav", blockMs=80, segmentMs=4000, realtime=False
        )
        path = folder / "sessao.json"
        path.write_text(json.dumps(cfg), encoding="utf-8")
        run = subprocess.run(
            [str(args.runner.resolve()), str(path)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            check=True,
        )
        events = [json.loads(line) for line in run.stdout.splitlines()]
        levels = [e for e in events if e["type"] == "level"]
        finals = [e for e in events if e["type"] == "final"]
        assert events[-1]["type"] == "done" and finals
        assert levels[0]["peak"] == 0 and levels[-1]["peak"] == 0
        assert max(e["peak"] for e in levels) > 0
        assert all(e["seq"] == i for i, e in enumerate(levels))
        words = [w for e in finals for w in e["words"]]
        assert words and all(
            0 <= w["speaker"] <= 8 and w["start"] <= w["end"] for w in words
        )
        result = dict(
            duracao_s=9,
            blocos=len(levels),
            palavras=len(words),
            finais=len(finals),
            runtime=events[1],
            resultado="Continuidade e domínio dos rótulos em mistura sintética; qualidade temporal pendente de referência humana.",
        )
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8"
        )


if __name__ == "__main__":
    main()
