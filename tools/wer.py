"""Mostra o WER de um relatório local do benchmark."""

import argparse
import json
import math
import sys
from pathlib import Path


def wer_limit(value):
    limit = float(value)
    if not math.isfinite(limit) or limit < 0:
        raise argparse.ArgumentTypeError("O limite de WER precisa ser finito e maior ou igual a zero")
    return limit


def save_summary(report, path):
    summary = {
        "aceitacao": report["aceitacao"],
        "execucoes": {
            label: {"wer": run["wer"]} for label, run in report["execucoes"].items()
        },
    }
    path.write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def print_summary(report, path, max_wer=None):
    acceptance = report["aceitacao"]
    passed = acceptance["passou"]
    variants = report["execucoes"]
    if not isinstance(passed, bool) or not isinstance(variants, dict) or not variants:
        raise ValueError("Relatório incompleto")
    limit = acceptance["max_wer"] if max_wer is None else max_wer
    for variant, result in variants.items():
        score = result["wer"]
        rate = score["taxa"]
        line = (
            f"{variant} | WER {rate:.2%} | N={score['referencia']} "
            f"S={score['substituicoes']} D={score['delecoes']} I={score['insercoes']}"
        )
        if limit is not None:
            within_limit = rate <= limit
            passed &= within_limit
            line += f" | limite {limit:.2%} ({'aprovado' if within_limit else 'excedido'})"
        print(line)
    if not acceptance["passou"]:
        print("A execução original reprovou nos critérios do benchmark.")
    print(f"Relatório completo: {path}")
    return 0 if passed else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("relatorio", type=Path, help="Pasta da execução ou arquivo relatorio.json")
    parser.add_argument("--max-wer", type=wer_limit, help="Limite lexical para esta consulta (0.08 = 8%%)")
    args = parser.parse_args()
    try:
        path = args.relatorio
        if path.is_dir():
            compact = path / "resumo-wer.json"
            path = compact if compact.exists() else path / "relatorio.json"
        with path.open(encoding="utf-8") as stream:
            report = json.load(stream)
        full_report = path.with_name("relatorio.json") if path.name == "resumo-wer.json" else path
        return print_summary(report, full_report, args.max_wer)
    except (OSError, KeyError, TypeError, ValueError):
        print(f"Não foi possível ler as métricas de {args.relatorio}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
