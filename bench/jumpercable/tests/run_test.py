"""Starts the reference service without a database: what it says when a setting is missing or the database refuses it.
bench/tests/acceptance.py asks the service that runs. Usage: run_test.py <program>"""
import os
import socket
import struct
import subprocess
import sys
import threading

PASSWORD = "pa'ss\\w%rd"
IN_URL = "pa'ss%5Cw%25rd"


def message(kind, body):
    return kind + struct.pack("!i", len(body) + 4) + body


def database(listener, seen):
    """Asks for the password in plain text, and answers with an error that repeats it."""
    try:
        while True:
            client, _ = listener.accept()
            with client:
                client.recv(struct.unpack("!i", client.recv(4))[0] - 4)
                client.sendall(message(b"R", struct.pack("!i", 3)))
                client.recv(1)
                seen.append(client.recv(struct.unpack("!i", client.recv(4))[0] - 4).rstrip(b"\0").decode())
                said = f"no entry for {seen[-1]}"
                client.sendall(message(b"E", b"SFATAL\0VFATAL\0C28P01\0M" + said.encode() + b"\0\0"))
    except OSError:
        pass  # The listener is closed.


def run(program, settings):
    kept = {key: value for key, value in os.environ.items() if not key.startswith(("PG", "JUMPER", "DATABASE", "PORT"))}
    done = subprocess.run([program], env=kept | settings, capture_output=True, encoding="utf-8", timeout=60)
    return done.returncode, done.stdout + done.stderr


def main():
    program = sys.argv[1]
    listener = socket.create_server(("127.0.0.1", 0))
    seen = []
    threading.Thread(target=database, args=(listener, seen), daemon=True).start()
    good = {"PORT": "0", "DATABASE_POOL_SIZE": "2",
            "DATABASE_URL": f"postgresql://me:{IN_URL}@127.0.0.1:{listener.getsockname()[1]}/fruits"}
    for missing in good:
        code, output = run(program, {key: value for key, value in good.items() if key != missing})
        assert code != 0 and missing in output, (missing, code, output)
    code, output = run(program, good | {"DATABASE_POOL_SIZE": "many"})
    assert code != 0 and "maximum-pool-size" in output, (code, output)
    assert PASSWORD not in output and IN_URL not in output, output
    code, output = run(program, good)
    assert code != 0 and "JUMPER-SQL-0015" in output and "no entry for" in output, (code, output)
    assert PASSWORD in seen, seen
    assert not any(text in output for text in (PASSWORD, IN_URL, PASSWORD.replace("\\", "\\\\"))), output
    listener.close()
    code, output = run(program, good)
    assert code != 0 and "JUMPER-SQL-0015" in output, (code, output)
    assert PASSWORD not in output and IN_URL not in output, output
    print("the service stops for a missing setting and for a database that refuses it, and tells no password")


main()
