import base64
import io
import json
import pathlib
import sys
import unittest
import urllib.error
from unittest import mock

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import provision


def encode(value):
    return base64.urlsafe_b64encode(value).rstrip(b"=").decode("ascii")


class Device:
    def __init__(self, factory_id=None, bad_proof=False):
        self.factory_id = factory_id
        self.key = ec.generate_private_key(ec.SECP256R1())
        self.bad_proof = bad_proof
        self.commands = []
        self.response = b""

    def write(self, data):
        text = data.decode("ascii").strip()
        self.commands.append(text)
        if text == "STATUS":
            response = self.identity()
        elif text.startswith("INIT "):
            self.factory_id = text[5:]
            response = self.identity()
        elif text.startswith("PROVE "):
            nonce = text[6:]
            message = f"factory-provision-v1\n{self.factory_id}\n{nonce}".encode("ascii")
            if self.bad_proof:
                message += b"tampered"
            der = self.key.sign(message, ec.ECDSA(hashes.SHA256()))
            r, s = utils.decode_dss_signature(der)
            response = "OK PROOF " + encode(r.to_bytes(32, "big") + s.to_bytes(32, "big"))
        else:
            response = "ERR command"
        self.response = (response + "\n").encode("ascii")
        return len(data)

    def identity(self):
        if self.factory_id is None:
            return "OK EMPTY"
        public = self.key.public_key().public_bytes(
            serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint
        )
        return f"OK PRESENT {self.factory_id} {encode(public)}"

    def flush(self):
        pass

    def readline(self, size):
        result, self.response = self.response, b""
        return result


class Response(io.BytesIO):
    status = 201


class ProvisionTests(unittest.TestCase):
    def test_provisions_verifies_and_registers_public_key(self):
        device = Device()

        def register(url, token, factory_id, public_key, context):
            self.assertTrue(device.commands[-1].startswith("PROVE "))
            self.assertEqual(factory_id, device.factory_id)
            self.assertEqual(public_key, device.identity().split(" ")[3])
            self.assertEqual(token, "test-token")
            return "device-1"

        with mock.patch.object(provision, "register_device", side_effect=register):
            factory_id, device_id = provision.provision(device, "https://example.test/factory", "test-token", None)
        self.assertEqual(factory_id, device.factory_id)
        self.assertEqual(device_id, "device-1")
        self.assertEqual(len(device.commands), 3)
        self.assertTrue(device.commands[1].startswith("INIT "))

    def test_existing_identity_requires_explicit_resume(self):
        device = Device("existing-id")
        with mock.patch.object(provision, "register_device") as register:
            with self.assertRaisesRegex(provision.ProvisioningError, "--resume"):
                provision.provision(device, "https://example.test/factory", "test-token", None)
        self.assertEqual(device.commands, ["STATUS"])
        register.assert_not_called()

    def test_resume_uses_existing_key_without_initializing(self):
        device = Device("existing-id")
        with mock.patch.object(provision, "register_device", return_value="device-1"):
            result = provision.provision(device, "https://example.test/factory", "test-token", None, resume=True)
        self.assertEqual(result, ("existing-id", "device-1"))
        self.assertEqual(len(device.commands), 2)
        self.assertTrue(device.commands[1].startswith("PROVE "))

    def test_resume_rejects_empty_device(self):
        with self.assertRaisesRegex(provision.ProvisioningError, "empty"):
            provision.provision(Device(), "https://example.test/factory", "test-token", None, resume=True)

    def test_bad_device_proof_never_registers(self):
        device = Device(bad_proof=True)
        with mock.patch.object(provision, "register_device") as register:
            with self.assertRaisesRegex(provision.ProvisioningError, "proof"):
                provision.provision(device, "https://example.test/factory", "test-token", None)
        register.assert_not_called()

    def test_register_sends_only_identity_and_public_key(self):
        response = Response(json.dumps({"factory_id": "id-1", "device_id": "device-1"}).encode())
        opener = mock.Mock()
        opener.open.return_value = response
        with mock.patch.object(provision.urllib.request, "build_opener", return_value=opener):
            result = provision.register_device("https://example.test/factory", "test-token", "id-1", "public", None)
        self.assertEqual(result, "device-1")
        request = opener.open.call_args.args[0]
        self.assertEqual(json.loads(request.data), {"factory_id": "id-1", "public_key": "public"})
        self.assertEqual(request.get_header("Authorization"), "Bearer test-token")

    def test_duplicate_registration_is_not_treated_as_success(self):
        opener = mock.Mock()
        opener.open.side_effect = urllib.error.HTTPError(
            "https://example.test/factory", 409, "conflict", {}, None
        )
        with mock.patch.object(provision.urllib.request, "build_opener", return_value=opener):
            with self.assertRaisesRegex(provision.ProvisioningError, "reconcile"):
                provision.register_device("https://example.test/factory", "test-token", "id-1", "public", None)

    def test_timeout_reports_ambiguous_registration(self):
        opener = mock.Mock()
        opener.open.side_effect = urllib.error.URLError("timeout")
        with mock.patch.object(provision.urllib.request, "build_opener", return_value=opener):
            with self.assertRaisesRegex(provision.ProvisioningError, "outcome is unknown"):
                provision.register_device("https://example.test/factory", "test-token", "id-1", "public", None)

    def test_redirect_is_not_followed(self):
        handler = provision.NoRedirect()
        self.assertIsNone(handler.redirect_request(None, None, 307, "", {}, "https://other.test"))

    def test_backend_url_requires_https_without_embedded_credentials(self):
        for url in ("http://example.test", "https://user:pass@example.test",
                    "https://example.test/?token=x", "https://[invalid"):
            with self.subTest(url=url), self.assertRaises(provision.ProvisioningError):
                provision.validate_backend_url(url)
        provision.validate_backend_url("https://example.test/api/factory")

    def test_rejects_malformed_or_noncanonical_public_key(self):
        for key in ("bad=", "not-valid!", encode(b"\x04" + bytes(64))):
            with self.subTest(key=key), self.assertRaises(provision.ProvisioningError):
                provision.parse_identity("OK PRESENT id-1 " + key)


if __name__ == "__main__":
    unittest.main()
