"""Starts the reference service without a database: what it says when a setting is missing or the database refuses it.
bench/tests/acceptance.py asks the service that runs. Usage: run_test.py <program>
<with-token-check|without-token-check>. The second is a build that found no OpenSSL: it must never start."""
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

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
    kept = {key: value for key, value in os.environ.items() if not key.startswith(("PG", "JUMPER", "DATABASE", "PORT", "TOKEN", "OTEL", "FRUITS"))}
    done = subprocess.run([program], env=kept | settings, capture_output=True, encoding="utf-8", timeout=60)
    return done.returncode, done.stdout + done.stderr


# A key that nobody holds the other half of: the test only starts the service with it.
KEY = """-----BEGIN PUBLIC KEY-----
MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAi+iuol8/d3qnQAeDaOVC
VXlzzxA8KURkUenBwVNsAmJjcRycUSzUqgk0MjSyA3nVk7mHOqh03auCuJq1izHN
RFvIbUhA9mRv9C9/rHWYXP45W6QcARnjXoQoZ5z2eLtfNl7ei1c8E2y6X5M8uiZq
N3spjnAHk6pv3kzZRwiZJAWbE/gu1lUbaApBHX1/YrjioQD7d7rZ+H+HDNQtOwfo
LSRTXuMT9NUk6nuOIjURdp1c9QvkuEKC2XfLPvnQwDtFZyk80vTKbPhqkejYe7EK
Ud5iN/3jFsMt2HPfOpsFidC6FmdclO9ng9KRibpIV+v85nn+0kVabLg/dT2zesHs
PQIDAQAB
-----END PUBLIC KEY-----
"""


def main():
    program, build = sys.argv[1:]
    listener = socket.create_server(("127.0.0.1", 0))
    seen = []
    threading.Thread(target=database, args=(listener, seen), daemon=True).start()
    with tempfile.TemporaryDirectory() as folder:
        key = Path(folder, "public.pem")
        key.write_text(KEY)
        good = {"PORT": "0", "DATABASE_POOL_SIZE": "2",
                "DATABASE_URL": f"postgresql://me:{IN_URL}@127.0.0.1:{listener.getsockname()[1]}/fruits",
                "TOKEN_ISSUER": "https://issuer", "TOKEN_AUDIENCE": "fruits", "TOKEN_PUBLIC_KEY_FILE": str(key),
                "OTEL_EXPORTER_OTLP_ENDPOINT": "http://127.0.0.1:9", "OTEL_SERVICE_NAME": "fruits", "OTEL_TRACES_SAMPLER_ARG": "0.1"}
        for missing in good:
            for settings in ({k: v for k, v in good.items() if k != missing}, good | {missing: ""}):
                code, output = run(program, settings)
                assert code != 0 and missing in output, (missing, code, output)
        if build == "without-token-check":
            code, output = run(program, good)
            assert code != 0 and "no token check" in output, (code, output)
            print("the service has no token check, and refuses to start")
            return
        for name, wrong, said in (("DATABASE_POOL_SIZE", "many", "maximum-pool-size"), ("OTEL_TRACES_SAMPLER_ARG", "2", "otel.traces.sampler.arg"),
                                  ("OTEL_EXPORTER_OTLP_ENDPOINT", "https://me:s3cret@collector", "otel.exporter.otlp.endpoint")):
            code, output = run(program, good | {name: wrong})
            assert code != 0 and said in output, (name, code, output)
            assert not any(text in output for text in (PASSWORD, IN_URL, "s3cret")), output
        Path(folder, "empty.pem").write_text("")
        for wrong in ("empty.pem", "absent.pem"):
            code, output = run(program, good | {"TOKEN_PUBLIC_KEY_FILE": str(Path(folder, wrong))})
            assert code != 0 and "public key" in output, (wrong, code, output)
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
