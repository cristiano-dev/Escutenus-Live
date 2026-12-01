"""Treina o classificador local de vírgulas com textos CoNLL-U do Porttinari."""

import argparse
import re
from collections import Counter
from pathlib import Path

import numpy as np
from scipy.optimize import minimize
from scipy.sparse import csr_matrix
from scipy.special import expit


def boundaries(path):
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.startswith("# text = "):
            continue
        # Other punctuation already marks a boundary. Keep decimal and compound
        # tokens together so they never become candidate comma positions.
        tokens = re.findall(
            r"\d+(?:[.,]\d+)+|[^\W_]+(?:[-’'][^\W_]+)*|[^\s]", line[9:].lower()
        )
        words, labels = [], []
        comma = False
        for token in [*tokens, "."]:
            if token[0].isalnum():
                if words:
                    labels.append(comma)
                words.append(token)
            elif token != ",":
                for i, label in enumerate(labels):
                    before = words[i - 1] if i else ""
                    after = words[i + 2] if i + 2 < len(words) else ""
                    left, right = words[i : i + 2]
                    yield (
                        (
                            "bias",
                            "A:" + before,
                            "L:" + left,
                            "R:" + right,
                            "B:" + after,
                            "l:" + left[-3:],
                            "r:" + right[-3:],
                            "LR:" + left + "/" + right,
                            "AL:" + before + "/" + left,
                            "RB:" + right + "/" + after,
                        ),
                        label,
                    )
                words, labels = [], []
            comma = token == ","


def matrix(samples, index):
    columns, offsets = [], [0]
    for keys, _ in samples:
        columns.extend(index[k] for k in keys if k in index)
        offsets.append(len(columns))
    return csr_matrix(
        (np.ones(len(columns)), columns, offsets), shape=(len(samples), len(index))
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("train", "test", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    train = list(boundaries(args.train))
    counts = Counter(k for keys, _ in train for k in keys)
    index = {
        k: i
        for i, k in enumerate(sorted(k for k, count in counts.items() if count >= 5))
    }
    x = matrix(train, index)
    y = np.array([int(label) for _, label in train])

    def loss(w):
        z = x @ w
        return np.logaddexp(0, z).sum() - y @ z + w @ w, x.T @ (expit(z) - y) + 2 * w

    fit = minimize(
        loss,
        np.zeros(len(index)),
        jac=True,
        method="L-BFGS-B",
        options={"maxiter": 500, "ftol": 1e-10},
    )
    if not fit.success:
        raise RuntimeError(fit.message)
    weights = np.rint(fit.x * 100).astype(int)
    args.output.write_text(
        "".join(f"{k}\t{weights[i]}\n" for k, i in index.items() if weights[i]),
        encoding="utf-8",
    )
    test = list(boundaries(args.test))
    predicted = matrix(test, index) @ weights >= 40  # log-odds 0.40, ~60% probability
    expected = np.array([label for _, label in test])
    print(
        "TP",
        sum(predicted & expected),
        "FP",
        sum(predicted & ~expected),
        "FN",
        sum(~predicted & expected),
    )


if __name__ == "__main__":
    main()
