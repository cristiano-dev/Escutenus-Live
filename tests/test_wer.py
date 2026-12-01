"""Regressões do WER e da saída limitada, sem pesos, rede ou equipamento."""

import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import wave

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import benchmark


class WerTest(unittest.TestCase):
    def test_lexical(self):
        cases = [
            ("AÇÃO, de manhã!", "ação DE manha", (0, 0, 0)),
            ("hoje é segunda", "hoje é terça", (1, 0, 0)),
            ("hoje é segunda", "hoje segunda", (0, 1, 0)),
            ("hoje", "só hoje mesmo", (0, 0, 2)),
            ("hoje", "", (0, 1, 0)),
        ]
        for ref, hyp, counts in cases:
            with self.subTest(ref=ref, hyp=hyp):
                result = benchmark.evaluate(ref, [{"text": hyp, "display": [], "itnUs": 0}])
                metric = result["wer"]
                self.assertEqual(tuple(metric[k] for k in ("substituicoes", "delecoes", "insercoes")), counts)
                self.assertEqual(metric["taxa"], sum(counts) / len(ref.split()))
        with self.assertRaisesRegex(ValueError, "vazia"):
            benchmark.evaluate("...!", [])

    def test_benchmark_and_saved_reports(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            audio = folder / "teste.wav"
            with wave.open(str(audio), "wb") as stream:
                stream.setparams((1, 2, 16000, 0, "NONE", "PCM"))
                stream.writeframes(bytes(320))
            config = folder / "config.json"
            config.write_text(json.dumps({"wav": str(audio)}), encoding="utf-8")
            reference = folder / "ref.txt"
            reference.write_text("dia bonito", encoding="utf-8")
            output = folder / "ensaio"
            command = [
                "benchmark", "--runner", sys.executable,
                "--reference", str(reference), "--config", str(config),
                "--output", str(output), "--max-wer", "0.5",
            ]
            private = "SEGREDO " * 5000

            def runner(command, *, stdout, stderr):
                for event in (
                    {"type": "build"}, {"type": "ready"}, {"type": "partial", "text": private},
                    {"type": "final", "text": "dia chuvoso", "display": [], "words": [], "itnUs": 0},
                    {"type": "done"},
                ):
                    stdout.write(json.dumps(event).encode() + b"\n")
                stderr.write(private.encode())
                return subprocess.CompletedProcess(command, 0)

            with (
                patch.object(sys, "argv", command),
                patch.object(benchmark.platform, "platform", return_value="teste"),
                patch.object(benchmark.subprocess, "run", runner),
                contextlib.redirect_stdout(io.StringIO()) as console,
            ):
                self.assertEqual(benchmark.main(), 0)
            summary = console.getvalue()
            self.assertIn("WER 50.00%", summary)
            self.assertIn("N=2 S=1 D=0 I=0", summary)
            self.assertLess(len(summary.splitlines()), 4)
            self.assertNotIn("dia chuvoso", summary)
            self.assertNotIn("SEGREDO", summary)
            full = output / "relatorio.json"
            result = json.loads(full.read_text(encoding="utf-8"))["execucoes"]["configurado"]
            self.assertEqual(result["transcricao"], "dia chuvoso")
            for name in ("runner.stderr.log", "eventos.jsonl"):
                self.assertTrue(private in (output / "configurado" / name).read_text(encoding="utf-8"))
            compact = output / "resumo-wer.json"
            self.assertEqual(set(json.loads(compact.read_text())["execucoes"]["configurado"]), {"wer"})

            def consult(*options):
                return subprocess.run(
                    [sys.executable, "-X", "utf8", str(TOOLS / "wer.py"), str(output), *options],
                    capture_output=True, encoding="utf-8",
                )

            # New runs read the small file even when the full report is large.
            original = full.read_bytes()
            full.write_bytes(b"")
            self.assertEqual(consult().stdout, summary)
            rejected = consult("--max-wer", "0.49")
            self.assertEqual(rejected.returncode, 1)
            self.assertIn("excedido", rejected.stdout)
            full.write_bytes(original)
            compact.unlink()
            legacy = consult()
            self.assertEqual(legacy.returncode, 0)
            self.assertEqual(legacy.stdout, summary)
            full.write_bytes(b"SEGREDO")
            invalid = consult()
            self.assertEqual(invalid.returncode, 2)
            self.assertNotIn("SEGREDO", invalid.stderr)


if __name__ == "__main__":
    unittest.main()
