#!/usr/bin/env python3
"""Mede a aplicação com WAV e referência humana. Os relatórios contêm transcrição."""

import argparse
import difflib
import hashlib
import json
import platform
import re
import subprocess
import sys
import tempfile
import time
import unicodedata
import wave
from pathlib import Path

from wer import print_summary, save_summary, wer_limit


def words(text, accents=False):
    text = unicodedata.normalize("NFC", text).casefold()
    if not accents:
        text = "".join(
            c
            for c in unicodedata.normalize("NFD", text)
            if not unicodedata.combining(c)
        )
    return re.findall(r"[^\W_]+", text, re.UNICODE)


def distance(reference, hypothesis):
    """Levenshtein exata; desempate por substituição, deleção e inserção."""
    previous = [(i, 0, 0, i) for i in range(len(hypothesis) + 1)]
    for i, expected in enumerate(reference, 1):
        row = [(i, 0, i, 0)]
        for j, actual in enumerate(hypothesis, 1):
            if expected == actual:
                row.append(previous[j - 1])
                continue
            options = (previous[j - 1], previous[j], row[-1])
            op = min(range(3), key=lambda k: options[k][0])
            result = list(options[op])
            result[0] += 1
            result[op + 1] += 1
            row.append(tuple(result))
        previous = row
    errors, sub, delete, insert = previous[-1]
    return dict(
        referencia=len(reference),
        substituicoes=sub,
        delecoes=delete,
        insercoes=insert,
        taxa=errors / len(reference) if reference else None,
    )


def file_hash(file):
    with Path(file).open("rb") as src:
        digest = hashlib.sha256()
        for block in iter(lambda: src.read(1024 * 1024), b""):
            digest.update(block)
        return digest.hexdigest()


def turns(items):
    result = []
    prior = None
    for item in items:
        speaker = item.get("speaker")
        if speaker in (0, None):
            continue
        if prior is not None and prior != speaker:
            result.append((item["start"], words(item["text"])))
        prior = speaker
    return result


def speaker_score(reference, observed, tolerance):
    available = list(turns(observed))
    expected = turns(reference)
    found = same_word = 0
    for start, word in expected:
        candidates = [
            (abs(t - start), i)
            for i, (t, _) in enumerate(available)
            if abs(t - start) <= tolerance
        ]
        if candidates:
            _, index = min(candidates)
            _, actual = available.pop(index)
            found += 1
            same_word += int(word == actual)
    return dict(
        referencia=len(expected),
        acertos=found,
        falsas=len(available),
        perdidas=len(expected) - found,
        associados_a_mesma_palavra=same_word,
        tolerancia_ms=tolerance,
    )


def evaluate(ref, finals):
    raw = " ".join(e["text"] for e in finals if e["text"])
    display = " ".join(
        " ".join(w["text"] for w in e["display"]) if e["display"] else e["text"]
        for e in finals
    ).strip()
    ref_words = words(ref)
    if not ref_words:
        raise ValueError("Transcrição de referência vazia")
    diffs = list(
        difflib.unified_diff(
            ref.splitlines(),
            raw.splitlines(),
            fromfile="referencia",
            tofile="produzida",
            lineterm="",
        )
    )
    punct = lambda text: [c for c in text if unicodedata.category(c).startswith("P")]
    timings = sorted(e["itnUs"] / 1000 for e in finals if e["text"])
    return dict(
        transcricao=raw,
        texto_publicado=display,
        diferencas=diffs,
        wer=distance(ref_words, words(raw)),
        wer_com_acentos=distance(words(ref, True), words(raw, True)),
        pontuacao=distance(punct(ref), punct(raw)),
        wer_texto_escrito=distance(ref_words, words(display)),
        itn_ms=dict(
            total=sum(timings),
            p95=timings[int(0.95 * (len(timings) - 1))] if timings else 0,
        ),
        expressoes_alteradas=sum(
            1 for e in finals for w in e["display"] if "sourceFirst" in w
        ),
    )


def verify_loopback(received, events):
    lines = []
    line = ""
    for item in received:
        kind = item["evento"]
        if kind == "texto":
            line = item["tela"][-1]
        elif kind in ("nova-linha", "limpeza", "desconexão"):
            if line:
                lines.append(line)
            line = ""
    observed = " ".join(lines)
    expected = " ".join(
        e["caption"]
        for e in events
        if e["type"] == "final" and e.get("eligible") and e["caption"]
    )
    return dict(
        caracteres_previstos=len(expected),
        caracteres_recebidos=len(observed),
        texto_identico=observed == expected,
        linhas=len(lines),
        sha256_recebido=hashlib.sha256(observed.encode()).hexdigest(),
    )


def execute(args, cfg, folder, send):
    config = folder / "sessao.json"
    config.write_text(json.dumps(cfg, ensure_ascii=False), encoding="utf-8")
    commands = [str(args.runner.resolve()), str(config)]
    if send:
        commands.append("--send")
    events_file = folder / "eventos.jsonl"
    started = time.monotonic()
    diagnostics = folder / "runner.stderr.log"
    with events_file.open("wb") as out, diagnostics.open("wb") as err:
        status = subprocess.run(commands, stdout=out, stderr=err).returncode
    elapsed = time.monotonic() - started
    events = [
        json.loads(line)
        for line in events_file.read_text(encoding="utf-8").splitlines()
    ]
    failed = any(
        e["type"] == "error"
        or (e["type"] == "notice" and "Envio interrompido" in e.get("text", ""))
        for e in events
    )
    if status or failed or not any(e["type"] == "done" for e in events):
        raise RuntimeError(
            f"Falha de execução (código {status}). Consulte {events_file} e {diagnostics}"
        )
    finals = [e for e in events if e["type"] == "final"]
    report = evaluate(args.reference.read_text(encoding="utf-8-sig"), finals)
    produced = [w for e in finals for w in e["words"]]
    report.update(
        tempo_s=elapsed,
        build=next(e for e in events if e["type"] == "build"),
        runtime=next(e for e in events if e["type"] == "ready"),
        avisos=[e["text"] for e in events if e["type"] == "notice"],
        trocas=speaker_score(
            json.loads(args.speakers.read_text(encoding="utf-8"))["words"],
            produced,
            args.tolerance,
        )
        if args.speakers
        else "Pendente de referência humana temporal",
    )
    if args.written:
        report["wer_referencia_escrita"] = distance(
            words(args.written.read_text(encoding="utf-8"), True),
            words(report["texto_publicado"], True),
        )
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for flag in ("runner", "config", "reference", "output"):
        p.add_argument("--" + flag, required=True, type=Path)
    p.add_argument("--speakers", type=Path)
    p.add_argument("--written", type=Path, help="Referência humana de ITN")
    p.add_argument("--tolerance", type=int, default=400)
    p.add_argument("--max-wer", type=wer_limit)
    p.add_argument("--max-rtf", type=float)
    p.add_argument("--compare-itn", action="store_true")
    p.add_argument("--simulator", action="store_true")
    args = p.parse_args()
    cfg = json.loads(args.config.read_text(encoding="utf-8"))
    cfg.update(source="wav", realtime=False)
    args.output.mkdir(exist_ok=True, parents=True)
    if (args.output / "relatorio.json").exists():
        p.error("Escolha um diretório para uma execução nova")
    with wave.open(cfg["wav"], "rb") as wav:
        duration = wav.getnframes() / wav.getframerate()
    hashes = {
        key: file_hash(cfg[key]) for key in ("wav", "asr", "diar") if cfg.get(key)
    }
    if cfg.get("grammar"):
        for name in ("tokenize_and_classify.far", "verbalize.far"):
            path = Path(cfg["grammar"]) / name
            if path.exists():
                hashes[name] = file_hash(path)
    report = dict(
        ambiente=platform.platform(),
        duracao_s=duration,
        sha256=hashes,
        referencia_sha256=file_hash(args.reference),
        configuracao=cfg.copy(),
        normalizacao="NFC, casefold, decomposição NFD sem diacríticos, palavras alfanuméricas; sem expansão numérica.",
        execucoes={},
        validacao="loopback" if args.simulator else "prévia local",
    )
    success = True
    variants = [("configurado", cfg)]
    if args.compare_itn and cfg.get("grammar"):
        variants.append(("sem-itn", cfg | {"grammar": ""}))
    for label, settings in variants:
        folder = args.output / label
        folder.mkdir()
        settings = settings.copy()
        sim = None
        with (
            (folder / "simulador.jsonl").open("w", encoding="utf-8")
            if args.simulator
            else tempfile.TemporaryFile(mode="w+") as trace
        ):
            try:
                if args.simulator:
                    sim = subprocess.Popen(
                        [
                            sys.executable,
                            str(Path(__file__).with_name("simulator.py")),
                            "--port",
                            "0",
                            "--connections",
                            "1",
                        ],
                        stdout=trace,
                    )
                    # The listening port is assigned atomically by the simulator.
                    for _ in range(100):
                        content = (
                            (folder / "simulador.jsonl")
                            .read_text(encoding="utf-8")
                            .splitlines()
                        )
                        if content:
                            break
                        if sim.poll() is not None:
                            raise RuntimeError("Falha ao iniciar simulador")
                        time.sleep(0.05)
                    if not content:
                        raise TimeoutError("Simulador sem resposta")
                    settings.update(
                        host="127.0.0.1",
                        port=json.loads(content[0])["porta"],
                        realtime=True,
                    )
                result = execute(args, settings, folder, args.simulator)
                if sim:
                    sim.wait(timeout=5)
                    trace.flush()
                    received = [
                        json.loads(s)
                        for s in (folder / "simulador.jsonl")
                        .read_text(encoding="utf-8")
                        .splitlines()
                    ]
                    screens = [e["tela"] for e in received if e["evento"] == "texto"]
                    if not screens or any(e["evento"] == "erro" for e in received):
                        raise RuntimeError("Falha de decodificação no simulador")
                    result["previa_loopback"] = screens[-1]
                    events = [
                        json.loads(s)
                        for s in (folder / "eventos.jsonl")
                        .read_text(encoding="utf-8")
                        .splitlines()
                    ]
                    result["comparacao_loopback"] = verify_loopback(received, events)
                    success &= result["comparacao_loopback"]["texto_identico"]
            finally:
                if sim and sim.poll() is None:
                    sim.terminate()
                    sim.wait()
        result["rtf"] = result["tempo_s"] / duration
        report["execucoes"][label] = result
        success &= args.max_wer is None or result["wer"]["taxa"] <= args.max_wer
        success &= args.max_rtf is None or result["rtf"] <= args.max_rtf
    report["aceitacao"] = dict(
        max_wer=args.max_wer, max_rtf=args.max_rtf, passou=success
    )
    target = args.output / "relatorio.json"
    target.write_text(
        json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    save_summary(report, args.output / "resumo-wer.json")
    return print_summary(report, target)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, OSError, ValueError, subprocess.TimeoutExpired) as exc:
        sys.exit(str(exc))
