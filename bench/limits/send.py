"""Sends many bodies at the same moment, each on a connection of its own, and prints what came back as JSON.

    python send.py HOST PORT PATH COUNT SIZE name|list      SIZE is the bytes of the name, or of the list of `{}`

It reads while it sends, as a good client does: a refusal comes before the whole body is sent.
"""
import collections
import json
import select
import socket
import sys
import threading


def one(address: tuple, request: bytes, ready: threading.Barrier, found: list) -> None:
    answer, sent = b"", 0
    try:
        with socket.create_connection(address, timeout=20) as line:
            ready.wait(30)
            line.setblocking(False)
            while True:
                readable, writable, _ = select.select([line], [line] if sent < len(request) and not answer else [], [], 60)
                if readable:
                    piece = line.recv(65536)
                    if not piece:
                        break
                    answer += piece
                    if b"\r\n\r\n" in answer:
                        break
                elif writable:
                    sent += line.send(request[sent:sent + 65536])
                else:
                    break
    except (OSError, threading.BrokenBarrierError):
        pass
    head = answer.partition(b"\r\n\r\n")[0].decode("latin-1").lower()
    status = head.split(" ")[1] if head.startswith("http/1.1 ") else "no answer"
    found.append(status + (" with retry-after" if "\r\nretry-after: 1" in head else ""))


def main() -> None:
    host, port, path, count, size, kind = sys.argv[1:]
    address = (socket.gethostbyname(host), int(port))
    if kind == "name":
        body = b'{"name":"' + b"x" * int(size) + b'","description":"d"}'
    else:
        body = b'{"rows":[' + b",".join([b"{}"] * (int(size) // 3)) + b"]}"
    request = f"POST {path} HTTP/1.1\r\nhost: {host}\r\ncontent-type: application/json\r\ncontent-length: {len(body)}\r\n\r\n".encode() + body
    found: list = []
    ready = threading.Barrier(int(count))
    threads = [threading.Thread(target=one, args=(address, request, ready, found)) for _ in range(int(count))]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    print(json.dumps(dict(sorted(collections.Counter(found).items()))))


main()
