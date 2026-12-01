"""Exercita a normalização efetiva no mesmo executável auxiliar do pacote Linux."""

import json
import struct
import subprocess
import sys

worker, grammar = sys.argv[1:]


def run(text, speakers=None, dir_=grammar):
    tokens = text.split()
    words = [
        dict(text=w, start=80 * i, end=80 * i, speaker=speakers[i] if speakers else 1)
        for i, w in enumerate(tokens)
    ]
    msg = json.dumps(
        dict(version=1, type="probe-itn", grammar=dir_, words=words)
    ).encode()
    data = subprocess.run(
        [worker],
        input=struct.pack(">I", len(msg)) + msg,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        check=True,
    ).stdout
    reply = json.loads(data[4:])
    assert struct.unpack(">I", data[:4]) == (len(data) - 4,)
    return words, reply


for spoken, written in [
    ("vinte e cinco", "25"),
    ("vigésimo primeiro", "21º"),
    ("às oito horas", "às 8:00"),
    ("vinte e cinco de novembro de dois mil e vinte e seis", "25 de novembro de 2026"),
    ("vinte e cinco reais", "R$ 25,00"),
    ("dez por cento", "10%"),
    ("três quilômetros", "3 km"),
    ("três quilômetros!", "3 km!"),
    ("recebeu vinte e cinco reais.", "recebeu R$ 25,00."),
    ("vinte e", "vinte e"),
    ("oito e meia", "oito e meia"),
    ("café azul", "café azul"),
]:
    original, r = run(spoken)
    assert len(r["classes"]) == 7, r
    assert " ".join(w["text"] for w in r["display"]) == written, (spoken, r)
    for word in r["display"]:
        if "sourceFirst" in word:
            assert word["start"] == original[word["sourceFirst"]]["start"]
            assert word["end"] == original[word["sourceLast"]]["end"]
            assert word["speaker"] == original[word["sourceFirst"]]["speaker"]
words, r = run("vinte e cinco reais", [1, 1, 2, 2])
assert r["display"] == words, r
words, r = run("vinte e cinco reais", dir_="")
assert not r["classes"] and r["display"] == words
print(
    "7 classes · 12 expressões · troca de locutor · tempos de duração zero · ITN desligada"
)
