"""Testes sem modelos. A captura de socket usa exclusivamente loopback."""

import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import wave

RUN, WORKER, PIPE = sys.argv[1:]
sys.argv[1:] = []
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from benchmark import distance, speaker_score
from simulator import Decoder


class Integration(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.wav = Path(self.temp.name) / "audio.wav"

    def audio(self, rate):
        with wave.open(str(self.wav), "wb") as out:
            out.setparams((2, 2, rate, 0, "NONE", "PCM"))
            out.writeframes(struct.pack("<hh", -32768, 16384) * (rate // 3 + 1))

    def simulator(self, *flags):
        proc = subprocess.Popen(
            [
                sys.executable,
                str(ROOT / "tools/simulator.py"),
                "--port",
                "0",
                "--fragment",
                "1",
                *flags,
            ],
            stdout=subprocess.PIPE,
            text=True,
            encoding="utf-8",
        )

        def close():
            if proc.poll() is None:
                proc.kill()
            proc.communicate()

        self.addCleanup(close)
        port = json.loads(proc.stdout.readline())["porta"]
        return proc, port

    def run_pipe(self, port, ms):
        return subprocess.run(
            [PIPE, str(self.wav), str(port), str(ms)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
        )

    def test_sample_sequence_and_eof(self):
        for rate in (8000, 16000, 44100, 48000, 96000):
            self.audio(rate)
            for ms in (10, 160, 1000):
                run = self.run_pipe(0, ms)
                self.assertEqual(run.returncode, 0, run.stderr)
                events = [json.loads(s) for s in run.stdout.splitlines()]
                partials = [e for e in events if e["type"] == "partial"]
                self.assertEqual(partials[0]["caption"], "Olá pessoal")
                self.assertTrue(all(e["caption"] == e["text"] for e in partials))
                if len(partials) > 1:
                    self.assertEqual(partials[-1]["caption"], "Olá, pessoal")
                levels = [e for e in events if e["type"] == "level"]
                self.assertEqual(levels[-1]["seq"], len(levels) - 1)
                self.assertEqual(
                    levels[-1]["sourceFrame"], (len(levels) - 1) * (rate * ms // 1000)
                )
                self.assertTrue(all(e["peak"] == 0.5 for e in levels))
                self.assertEqual(
                    [e["caption"] for e in events if e["type"] == "final"],
                    [">> L1 Oi, pessoal >> L2 ação já."],
                )
                self.assertEqual(events[-1]["type"], "done")

    def test_pcm_widths_and_float(self):
        for tag, bits in [(1, 8), (1, 16), (1, 24), (1, 32), (3, 32)]:
            width = bits // 8
            with self.subTest(tag=tag, bits=bits):
                positive = (
                    struct.pack("<f", 0.5)
                    if tag == 3
                    else bytes([192])
                    if bits == 8
                    else (1 << (bits - 2)).to_bytes(width, "little", signed=True)
                )
                samples = (bytes(width) + positive) * 200
                fmt = struct.pack(
                    "<HHIIHH", tag, 2, 16000, 16000 * 2 * width, 2 * width, bits
                )
                riff = (
                    b"WAVEfmt "
                    + struct.pack("<I", 16)
                    + fmt
                    + b"data"
                    + struct.pack("<I", len(samples))
                    + samples
                )
                self.wav.write_bytes(b"RIFF" + struct.pack("<I", len(riff)) + riff)
                run = self.run_pipe(0, 10)
                self.assertEqual(run.returncode, 0, run.stderr)

    def test_saturation_and_flow_control(self):
        self.audio(16000)
        sim, port = self.simulator("--connections", "1")
        run = subprocess.run(
            [PIPE, str(self.wav), str(port), "160"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            env=os.environ | {"ESC_TEST_BURST": "1"},
            timeout=12,
        )
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("Fila Evertz cheia", run.stdout)
        logs = [json.loads(s) for s in sim.communicate(timeout=5)[0].splitlines()]
        screens = " ".join(" ".join(e["tela"]) for e in logs if e["evento"] == "texto")
        self.assertNotIn("linha2 ", screens)
        self.assertIn(">> L1 Oi, pessoal >> L2 ação já.", screens)

    def test_truncated_wav(self):
        self.audio(16000)
        self.wav.write_bytes(self.wav.read_bytes()[:-1])
        self.assertNotEqual(self.run_pipe(0, 100).returncode, 0)

    def test_loopback(self):
        self.audio(48000)
        sim, port = self.simulator(
            "--connections", "1", "--delay-ms", "1", "--pause-ms", "120"
        )
        run = self.run_pipe(port, 50)
        self.assertEqual(run.returncode, 0, run.stderr)
        logs = [json.loads(s) for s in sim.communicate(timeout=5)[0].splitlines()]
        self.assertFalse(any(e["evento"] == "erro" for e in logs), logs)
        self.assertTrue({"xoff", "xon"} <= {e["evento"] for e in logs})
        screens = [e["tela"][-1] for e in logs if e["evento"] == "texto"]
        self.assertEqual(screens[-1], ">> L1 Oi, pessoal >> L2 ação já.")
        raw = bytes.fromhex("".join(e["hex"] for e in logs if e["evento"] == "bytes"))
        self.assertIn(bytes.fromhex("013320342043310d00142c14251460"), raw)
        self.assertNotIn(b"Ol", raw)
        self.assertTrue(raw.endswith(bytes.fromhex("142c03")))

    def test_disconnect_and_new_session(self):
        self.audio(16000)
        sim, port = self.simulator("--connections", "2", "--drop-after", "22")
        self.assertIn("Envio interrompido", self.run_pipe(port, 160).stdout)
        self.assertEqual(self.run_pipe(port, 160).returncode, 0)
        log = [json.loads(s) for s in sim.communicate(timeout=6)[0].splitlines()]
        self.assertEqual(sum(item["evento"] == "controle-direto" for item in log), 2)
        self.assertEqual(
            sum(item.get("tela", [""])[-1] == ">> L1 Oi, pessoal >> L2 ação já." for item in log), 1
        )

    def test_decoder_wrap_clear_flow(self):
        log = []
        dec = Decoder(lambda kind, **d: log.append((kind, d)))
        for byte in bytes.fromhex(
            "fffb00013320342043310d00142c142514604f69142d14606a2a142c03"
        ):
            dec.feed(bytes([byte]))
        self.assertIn(("nova-linha", {"tela": ["Oi", ""]}), log)
        self.assertIn(("texto", {"tela": ["Oi", "já"]}), log)
        self.assertEqual(log[-1][0], "fim-controle")

    def test_ipc_invalid(self):
        for data in (
            b"\0\0",
            struct.pack(">I", 1048577),
            struct.pack(">I", 2) + b"{}",
            struct.pack(">I", 8) + b"{",
        ):
            run = subprocess.run([WORKER], input=data, capture_output=True, timeout=3)
            self.assertEqual(run.returncode, 1)
            (length,) = struct.unpack(">I", run.stdout[:4])
            self.assertEqual(length, len(run.stdout) - 4)
            self.assertEqual(json.loads(run.stdout[4:])["type"], "error")

    def test_metrics(self):
        self.assertEqual(distance(["a", "b", "c"], ["a", "b", "d", "e"])["taxa"], 2 / 3)
        reference = [
            {"text": "oi", "start": 0, "speaker": "A"},
            {"text": "sim", "start": 500, "speaker": "B"},
        ]
        observed = [
            {"text": "oi", "start": 0, "speaker": 8},
            {"text": "sim", "start": 560, "speaker": 2},
        ]
        self.assertEqual(
            speaker_score(reference, observed, 100)["associados_a_mesma_palavra"], 1
        )


if __name__ == "__main__":
    unittest.main()
