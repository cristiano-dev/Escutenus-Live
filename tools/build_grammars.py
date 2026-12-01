#!/usr/bin/env python3
"""Gera os dois FAR portugueses para o perfil Sparrowhawk (preparação offline)."""

import argparse
from pathlib import Path
import pynini
from nemo_text_processing.inverse_text_normalization.pt import ClassifyFst, VerbalizeFst


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    directory = parser.parse_args().destination
    directory.mkdir(exist_ok=True, parents=True)
    graphs = {
        "tokenize_and_classify": {
            "TOKENIZE_AND_CLASSIFY": ClassifyFst(input_case="cased").fst
        },
        "verbalize": {"ALL": VerbalizeFst().fst, "REDUP": pynini.accep("REDUP")},
    }
    for name, entries in graphs.items():
        with pynini.Far(str(directory / (name + ".far")), "w") as archive:
            for key, graph in entries.items():
                archive[key] = graph.optimize()


if __name__ == "__main__":
    main()
