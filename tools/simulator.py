#!/usr/bin/env python3
"""Simulador HD9084 Direct Control 4. O JSONL inclui bytes e transcrições."""

import argparse
import json
import socket
import time
from collections import deque


class Decoder:
    def __init__(self, report):
        self.report = report
        self.command = bytearray()
        self.payload = bytearray()
        self.direct = False
        self.channel = 1
        self.rows = deque(maxlen=2)
        self.line = ""
        self.telnet = "data"
        self.verb = 0
        self.skip_nul = False

    def pair(self, a, b):
        lead = a & 0xF7
        screen = lambda: list(self.rows) + [self.line]
        if lead in (0x14, 0x15) and b == 0x2C:
            self.line = ""
            self.rows.clear()
            self.report("limpeza", tela=screen())
        elif lead in (0x14, 0x15) and 0x25 <= b <= 0x27:
            self.rows = deque(self.rows, maxlen=b - 0x24)
            self.report("roll-up", linhas=b - 0x23)
        elif lead in (0x14, 0x15) and b == 0x2D:
            self.rows.append(self.line)
            self.line = ""
            self.report("nova-linha", tela=screen())
        elif 0x10 <= lead <= 0x17 and 0x40 <= b <= 0x7F:
            self.report("preâmbulo", par=bytes([a, b]).hex())
        elif lead == 0x11 and 0x30 <= b <= 0x3F:
            self.line += "®°½¿™¢£♪à èâêîôû"[b - 0x30]
            self.report("texto", tela=screen())
        elif lead in (0x12, 0x13) and 0x20 <= b <= 0x3F:
            table = (
                "ÁÉÓÚÜü‘¡*’━©℠•“”ÀÂÇÈÊËëÎÏïÔÙùÛ«»"
                if lead == 0x12
                else "ÃãÍÌìÒòÕõ{}\\^_|∼ÄäÖöß¥¤┃ÅåØø┏┓┗┛"
            )
            self.line = self.line[:-1] + table[b - 0x20]
            self.report("texto", tela=screen())
        else:
            basic = dict(
                zip((42, 92, 94, 95, 96, 123, 124, 125, 126, 127), "áéíóúç÷Ññ█")
            )
            for value in (a, b):
                if value and not 32 <= value < 128:
                    raise ValueError(f"Par CEA-608 incompatível {a:02x}{b:02x}")
                if value:
                    self.line += basic.get(value, chr(value))
            self.report("texto", tela=screen())
        if len(self.line) > 32:
            raise ValueError("Mais de 32 colunas")

    def data(self, value):
        if self.skip_nul:
            self.skip_nul = False
            if value == 0:
                return
        if not self.direct:
            self.command.append(value)
            if len(self.command) > 32:
                raise ValueError("Comando excede 32 bytes")
            if value == 13:
                if self.command not in [
                    f"\x013 4 C{i}\r".encode() for i in range(1, 5)
                ]:
                    raise ValueError(f"Comando desconhecido {self.command.hex()}")
                self.channel = int(chr(self.command[-2]))
                self.command.clear()
                self.direct = True
                self.skip_nul = True
                self.report("controle-direto", modo=4, canal=self.channel)
        elif value == 3 and not self.payload:
            self.direct = False
            self.report("fim-controle")
        else:
            self.payload.append(value)
            if len(self.payload) == 2:
                self.pair(*self.payload)
                self.payload.clear()

    def feed(self, data):
        reply = bytearray()
        for value in data:
            if self.telnet == "data":
                if value == 255:
                    self.telnet = "iac"
                else:
                    self.data(value)
            elif self.telnet == "iac":
                if value == 255:
                    self.data(value)
                self.verb = value
                self.telnet = (
                    "option"
                    if 251 <= value <= 254
                    else "sub"
                    if value == 250
                    else "data"
                )
            elif self.telnet == "option":
                if self.verb in (251, 253):
                    allow = value in (0, 3)
                    answer = (
                        (253 if allow else 254)
                        if self.verb == 251
                        else (251 if allow else 252)
                    )
                    reply.extend((255, answer, value))
                self.report("telnet", verbo=self.verb, opcao=value)
                self.telnet = "data"
            elif self.telnet == "sub":
                if value == 255:
                    self.telnet = "sub-iac"
            elif self.telnet == "sub-iac":
                self.telnet = "data" if value == 240 else "sub"
        return bytes(reply)


def serve(args, report):
    with socket.socket() as server:
        server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server.bind((args.host, args.port))
        server.listen(2)
        report("escutando", porta=server.getsockname()[1])
        connection = 0
        while not args.connections or connection < args.connections:
            client, peer = server.accept()
            connection += 1
            report("conexão", origem=peer[0], numero=connection)
            with client:
                decoder = Decoder(report)
                received = 0
                paused_once = False
                try:
                    while data := client.recv(args.fragment):
                        received += len(data)
                        report("bytes", hex=data.hex())
                        if args.delay_ms:
                            time.sleep(args.delay_ms / 1000)
                        reply = decoder.feed(data)
                        if reply:
                            client.sendall(reply)
                        if args.pause_ms and decoder.direct and not paused_once:
                            paused_once = True
                            report("xoff")
                            client.sendall(b"\x13")
                            time.sleep(args.pause_ms / 1000)
                            client.sendall(b"\x11")
                            report("xon")
                        if (
                            connection == 1
                            and args.drop_after
                            and received >= args.drop_after
                        ):
                            report("queda", recebidos=received)
                            break
                except (ValueError, OSError) as exc:
                    report("erro", mensagem=str(exc))
            report("desconexão", bytes=received)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=19084)
    parser.add_argument("--fragment", type=int, default=256)
    parser.add_argument("--delay-ms", type=int, default=0)
    parser.add_argument("--pause-ms", type=int, default=0)
    parser.add_argument("--drop-after", type=int, default=0)
    parser.add_argument("--connections", type=int, default=0)
    args = parser.parse_args()
    if (
        not 1 <= args.fragment <= 65536
        or min(args.delay_ms, args.pause_ms, args.connections, args.drop_after) < 0
    ):
        parser.error("Parâmetros fora do intervalo")
    serve(
        args,
        lambda event, **data: print(
            json.dumps({"evento": event, **data}, ensure_ascii=False), flush=True
        ),
    )


if __name__ == "__main__":
    main()
