#!/usr/bin/env python3
"""Provision a factory identity without exporting its private key from the device."""

import argparse
import base64
import binascii
import json
import os
import re
import secrets
import ssl
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid

import serial
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils


class ProvisioningError(Exception):
    pass


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def decode_base64url(value, expected_length):
    if not re.fullmatch(r"[A-Za-z0-9_-]+", value):
        raise ProvisioningError("Device returned invalid base64url data")
    try:
        decoded = base64.b64decode(value + "=" * (-len(value) % 4), altchars=b"-_", validate=True)
    except (ValueError, binascii.Error) as exc:
        raise ProvisioningError("Device returned invalid base64url data") from exc
    if len(decoded) != expected_length or base64.urlsafe_b64encode(decoded).rstrip(b"=").decode() != value:
        raise ProvisioningError("Device returned invalid base64url data")
    return decoded


def command(connection, text):
    data = (text + "\n").encode("ascii")
    if connection.write(data) != len(data):
        raise ProvisioningError("Serial write was incomplete")
    connection.flush()
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        response = connection.readline(512)
        if not response:
            continue
        if not response.endswith(b"\n"):
            raise ProvisioningError("Device returned an incomplete or oversized response")
        try:
            result = response.decode("ascii").strip()
        except UnicodeDecodeError as exc:
            raise ProvisioningError("Device returned a non-ASCII response") from exc
        if result.startswith("ERR "):
            reason = result[4:]
            if not re.fullmatch(r"[a-z-]+", reason):
                reason = "unknown"
            raise ProvisioningError("Device rejected the request: " + reason)
        return result
    raise ProvisioningError("Device did not respond; check the port and provisioning firmware")


def parse_identity(response):
    if response == "OK EMPTY":
        return None
    parts = response.split(" ")
    if len(parts) != 4 or parts[:2] != ["OK", "PRESENT"]:
        raise ProvisioningError("Device returned an invalid identity response")
    factory_id, encoded_key = parts[2:]
    if not re.fullmatch(r"[A-Za-z0-9_.-]{1,128}", factory_id):
        raise ProvisioningError("Device returned an invalid factory ID")
    key = decode_base64url(encoded_key, 65)
    if key[0] != 4:
        raise ProvisioningError("Device returned an invalid P-256 public key")
    try:
        public_key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), key)
    except ValueError as exc:
        raise ProvisioningError("Device returned an invalid P-256 public key") from exc
    return factory_id, encoded_key, public_key


def verify_device(connection, factory_id, public_key):
    nonce = secrets.token_hex(32)
    response = command(connection, "PROVE " + nonce)
    parts = response.split(" ")
    if len(parts) != 3 or parts[:2] != ["OK", "PROOF"]:
        raise ProvisioningError("Device returned an invalid proof response")
    signature = decode_base64url(parts[2], 64)
    r = int.from_bytes(signature[:32], "big")
    s = int.from_bytes(signature[32:], "big")
    message = ("factory-provision-v1\n" + factory_id + "\n" + nonce).encode("ascii")
    try:
        public_key.verify(utils.encode_dss_signature(r, s), message, ec.ECDSA(hashes.SHA256()))
    except InvalidSignature as exc:
        raise ProvisioningError("Device proof did not match its public key") from exc


def validate_backend_url(url):
    try:
        parsed = urllib.parse.urlsplit(url)
        port = parsed.port
    except ValueError as exc:
        raise ProvisioningError("Backend URL has an invalid port") from exc
    if (parsed.scheme != "https" or not parsed.hostname or parsed.username is not None or
            parsed.password is not None or parsed.query or parsed.fragment or port == 0):
        raise ProvisioningError("Backend URL must be an HTTPS endpoint without credentials, query, or fragment")


def register_device(url, token, factory_id, public_key, context):
    body = json.dumps({"factory_id": factory_id, "public_key": public_key}).encode("utf-8")
    request = urllib.request.Request(
        url, data=body, method="POST",
        headers={"Authorization": "Bearer " + token, "Content-Type": "application/json",
                 "Accept": "application/json", "Cache-Control": "no-store"},
    )
    opener = urllib.request.build_opener(NoRedirect(), urllib.request.HTTPSHandler(context=context))
    try:
        with opener.open(request, timeout=60) as response:
            if response.status != 201:
                raise ProvisioningError("Backend did not confirm registration; reconcile before retrying")
            data = response.read(8193)
    except urllib.error.HTTPError as exc:
        if exc.code == 409:
            raise ProvisioningError("Backend reports a duplicate identity; reconcile it before retrying") from exc
        raise ProvisioningError(f"Backend rejected registration (HTTP {exc.code})") from exc
    except (urllib.error.URLError, TimeoutError, OSError) as exc:
        raise ProvisioningError("Registration outcome is unknown; reconcile with the backend before retrying") from exc
    if len(data) > 8192:
        raise ProvisioningError("Backend response is too large; reconcile before retrying")
    try:
        result = json.loads(data)
    except (ValueError, UnicodeDecodeError) as exc:
        raise ProvisioningError("Backend returned invalid JSON; reconcile before retrying") from exc
    if (not isinstance(result, dict) or result.get("factory_id") != factory_id or
            not isinstance(result.get("device_id"), str) or not result["device_id"]):
        raise ProvisioningError("Backend response did not confirm the identity; reconcile before retrying")
    return result["device_id"]


def provision(connection, url, token, context, resume=False):
    identity = parse_identity(command(connection, "STATUS"))
    if identity is None:
        if resume:
            raise ProvisioningError("Device is empty; omit --resume to create an identity")
        factory_id = str(uuid.uuid4())
        print("Creating factory identity:", factory_id, flush=True)
        identity = parse_identity(command(connection, "INIT " + factory_id))
        if identity is None or identity[0] != factory_id:
            raise ProvisioningError("Device did not confirm the requested factory ID")
    elif not resume:
        raise ProvisioningError("Device already has an identity; use --resume only after reconciliation")
    factory_id, encoded_key, public_key = identity
    verify_device(connection, factory_id, public_key)
    device_id = register_device(url, token, factory_id, encoded_key, context)
    return factory_id, device_id


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="USB serial port, e.g. COM3")
    parser.add_argument("--backend-url", required=True, help="HTTPS factory-device registration endpoint")
    parser.add_argument("--ca-file", help="Trusted CA bundle for the backend")
    parser.add_argument("--resume", action="store_true", help="Register an already-provisioned identity")
    args = parser.parse_args(argv)
    try:
        token = os.environ.get("FACTORY_ADMIN_TOKEN", "")
        if not token or any(ord(c) < 33 or ord(c) > 126 for c in token):
            raise ProvisioningError("Set FACTORY_ADMIN_TOKEN to a valid administrator bearer token")
        validate_backend_url(args.backend_url)
        context = ssl.create_default_context(cafile=args.ca_file)
        with serial.Serial(args.port, 115200, timeout=1, write_timeout=5) as connection:
            time.sleep(2)
            connection.reset_input_buffer()
            factory_id, device_id = provision(connection, args.backend_url, token, context, args.resume)
        print(f"Registered factory ID {factory_id}; device ID {device_id}")
        return 0
    except (ProvisioningError, serial.SerialException, OSError) as exc:
        print(f"Provisioning failed: {exc}", file=sys.stderr)
        print("Do not erase the device. Inspect its identity and backend registration before retrying.",
              file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
