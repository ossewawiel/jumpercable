"""The RSA pair and the tokens of the acceptance tests. `python keys.py FOLDER` writes private.pem and public.pem."""
import base64
import hashlib
import hmac
import json
import sys
import time
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa

PEM = serialization.Encoding.PEM


def make(folder):
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "private.pem").write_bytes(
        key.private_bytes(PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    (folder / "public.pem").write_bytes(public_pem(key))
    return folder / "private.pem"


def load(path):
    return serialization.load_pem_private_key(Path(path).read_bytes(), None)


def public_pem(key):
    return key.public_key().public_bytes(PEM, serialization.PublicFormat.SubjectPublicKeyInfo)


def _part(data):
    return base64.urlsafe_b64encode(data).rstrip(b"=")


def _unpart(text):
    return base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))


class Issuer:
    """Makes the good token and every bad one, and says what is wrong with a token that it is shown."""

    def __init__(self, key, issuer, audience):
        self.key, self.issuer, self.audience = key, issuer, audience

    def token(self, alg="RS256", key=None, **changes):
        now = int(time.time())
        claims = {"iss": self.issuer, "aud": self.audience, "sub": "tests", "iat": now, "exp": now + 3600} | changes
        claims = {name: value for name, value in claims.items() if value is not None}
        text = b".".join(_part(json.dumps(p).encode()) for p in ({"alg": alg, "typ": "JWT"}, claims))
        if alg == "none":
            signature = b""
        elif alg == "HS256":
            signature = hmac.new(public_pem(self.key), text, hashlib.sha256).digest()
        else:
            signature = (key or self.key).sign(text, padding.PKCS1v15(), hashes.SHA256())
        return (text + b"." + _part(signature)).decode()

    def good(self):
        return "Bearer " + self.token()

    def bad(self):
        """Every refused kind with its Authorization header. None means no header."""
        now = int(time.time())
        other = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        kinds = {
            "alg-none": self.token(alg="none"),
            "wrong-issuer": self.token(iss=self.issuer + "-other"),
            "wrong-audience": self.token(aud=self.audience + "-other"),
            "expired": self.token(exp=now - 3600),
            "just-expired": self.token(exp=now - 5),
            "symmetric": self.token(alg="HS256"),
            "no-exp": self.token(exp=None),
            "no-issuer": self.token(iss=None),
            "no-audience": self.token(aud=None),
            "wrong-key": self.token(key=other),
            "garbage": "not.a.token",
        }
        return {kind: "Bearer " + token for kind, token in kinds.items()} | {
            "missing": None, "no-scheme": self.token()}

    def kind(self, header):
        """The kind of a header, as bad() names it, or "good"."""
        if header is None:
            return "missing"
        if not header.startswith("Bearer "):
            return "no-scheme"
        try:
            head, body, signature = header[7:].split(".")
            alg, claims = json.loads(_unpart(head))["alg"], json.loads(_unpart(body))
            if alg != "RS256":
                return {"none": "alg-none", "HS256": "symmetric"}.get(alg, "garbage")
            self.key.public_key().verify(_unpart(signature), f"{head}.{body}".encode(), padding.PKCS1v15(), hashes.SHA256())
        except InvalidSignature:
            return "wrong-key"
        except (ValueError, KeyError, TypeError):
            return "garbage"
        for claim, name, want in (("iss", "issuer", self.issuer), ("aud", "audience", self.audience)):
            if claims.get(claim) != want:
                return ("wrong-" if claim in claims else "no-") + name
        if "exp" not in claims:
            return "no-exp"
        late = time.time() - claims["exp"]
        return "good" if late < 0 else "just-expired" if late < 60 else "expired"


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    print(make(sys.argv[1]))
