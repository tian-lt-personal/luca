#!/usr/bin/env python3
"""Observe VsRocq LSP diagnostics for generated Luca input."""

import json
import os
import pathlib
import select
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
from probe import BUILD, build_probe, map_interval, unmark


def send(process, message):
    data = json.dumps(message, separators=(",", ":")).encode()
    process.stdin.write(b"Content-Length: " + str(len(data)).encode() + b"\r\n\r\n" + data)
    process.stdin.flush()


def request(method, params, id=None):
    result = {"jsonrpc": "2.0", "method": method, "params": params}
    if id is not None:
        result["id"] = id
    return result


def position_to_byte(text, position):
    lines = text.splitlines(keepends=True)
    line = position["line"]
    offset = sum(len(s.encode()) for s in lines[:line])
    units = 0
    for character in lines[line]:
        if units == position["character"]:
            return offset
        units += 2 if ord(character) > 0xffff else 1
        offset += len(character.encode())
    if units == position["character"]:
        return offset
    raise ValueError("invalid UTF-16 position")


def receive(process, wanted, timeout=8):
    buffer = b""
    messages = []
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        ready, _, _ = select.select([process.stdout], [], [], deadline - time.monotonic())
        if not ready:
            break
        block = os.read(process.stdout.fileno(), 65536)
        if not block:
            break
        buffer += block
        while b"\r\n\r\n" in buffer:
            header, body = buffer.split(b"\r\n\r\n", 1)
            fields = dict(line.split(b": ", 1) for line in header.split(b"\r\n"))
            length = int(fields[b"Content-Length"])
            if len(body) < length:
                break
            message = json.loads(body[:length])
            buffer = body[length:]
            messages.append(message)
            if wanted(message):
                return messages
    raise RuntimeError(f"LSP response not received: {messages}")


def run():
    valid = sys.argv[1:] == ["--valid"]
    unicode = sys.argv[1:] == ["--unicode"]
    if sys.argv[1:] and not (valid or unicode):
        raise SystemExit("usage: lsp_probe.py [--valid|--unicode]")
    with tempfile.TemporaryDirectory(prefix="luca-vsrocq-") as tmp:
        work = pathlib.Path(tmp)
        path = work / "Generated.v"
        source = (b"theorem ok() : Eq(Bool, True, True) = refl(Bool, True).\n" if valid else
                  b"theorem wrong() : Eq(Bool, True, False) = refl(Bool, True).\n")
        emitted = subprocess.run([str(BUILD / "cli/luca"), "compile", "-"], input=source,
                                 capture_output=True, check=True).stdout
        binary = build_probe(work)
        tagged = subprocess.run([str(binary)], input=source, capture_output=True, check=True).stdout
        actual, spans = unmark(tagged)
        assert actual == emitted
        if unicode:
            line = actual.index(b"  ((@Corelib.Init.Logic.eq_refl)")
            prefix = "(* é🙂 *) ".encode()
            actual = actual[:line] + prefix + actual[line:]
            spans = [(a + (len(prefix) if a >= line else 0),
                      b + (len(prefix) if b > line else 0), x, y, depth)
                     for a, b, x, y, depth in spans]
        emitted = actual.decode()
        path.write_text(emitted)
        process = subprocess.Popen(["vsrocqtop", "-without-project-file"],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            send(process, request("initialize", {"processId": os.getpid(), "rootUri": pathlib.Path(tmp).as_uri(),
                                                  "capabilities": {},
                                                  "initializationOptions": {"proof": {"mode": 1, "delegation": "None"}}}, 1))
            initialization = receive(process, lambda m: m.get("id") == 1)
            print("initialize:", json.dumps(initialization[-1], ensure_ascii=False))
            send(process, request("initialized", {}))
            send(process, request("textDocument/didOpen", {"textDocument": {"uri": path.as_uri(),
                  "languageId": "coq", "version": 1, "text": emitted}}))
            final_line = emitted.splitlines()[-1]
            final_position = {"line": len(emitted.splitlines()) - 1, "character": len(final_line)}
            def done(message):
                if not valid:
                    return (message.get("method") == "textDocument/publishDiagnostics"
                            and bool(message.get("params", {}).get("diagnostics")))
                params = message.get("params", {})
                return (message.get("method") == "prover/updateHighlights"
                        and not params.get("preparedRange") and not params.get("processingRange")
                        and any(r.get("end") == final_position for r in params.get("processedRange", [])))
            messages = receive(process, done)
            for message in messages:
                print(json.dumps(message, ensure_ascii=False))
            errors = [d for m in messages if m.get("method") == "textDocument/publishDiagnostics"
                      for d in m["params"]["diagnostics"]]
            if valid:
                assert not errors
            else:
                error = next(d for d in errors if "eq_refl" in d["message"])
                a = position_to_byte(emitted, error["range"]["start"])
                b = position_to_byte(emitted, error["range"]["end"])
                mapped = map_interval(spans, a, b)
                assert mapped
                print("mapped source:", source[mapped[0]:mapped[1]].decode())
                assert source[mapped[0]:mapped[1]] == b"refl(Bool, True)"
        finally:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


if __name__ == "__main__":
    run()
