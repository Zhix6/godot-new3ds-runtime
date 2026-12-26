"""Embed the launcher verification key and TLS roots from the build host."""
from pathlib import Path
import json

certs = Path("/etc/ssl/certs")
roots = ["ISRG_Root_X1", "ISRG_Root_X2", "GTS_Root_R1", "GTS_Root_R3",
         "GTS_Root_R4", "DigiCert_Global_Root_G2", "DigiCert_Global_Root_G3"]
bundle = "".join((certs / (root + ".pem")).read_text() for root in roots)
print("static const char tls_roots[] = " + json.dumps(bundle) + ";")
key = Path(__file__).with_name("launcher-public.pem").read_text()
print("static const char public_key[] = " + json.dumps(key) + ";")
