#!/bin/sh
# Signs the Claude extension $1 (MCP Bundle) with the Developer ID Application certificate and verifies the signature.
# The certificate (PKCS#12 encoded in base64) and its password are given by the environment variables
# DEV_ID_APP_CERT and DEV_ID_PASSWORD.
# The signature is a PKCS#7 block appended to the file (see https://github.com/modelcontextprotocol/mcpb), with
# the signing certificate first and the intermediate certificate of Apple, as expected by Claude.
set -e

MCPB_FILE="$1"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

# OpenSSL 3 (Homebrew) is used if available: LibreSSL (macOS) doesn't support all the required commands
OPENSSL="$(brew --prefix openssl@3 2>/dev/null)/bin/openssl"
if [ ! -x "$OPENSSL" ]; then
    OPENSSL=openssl
fi

# Extracts the certificate and the private key (the PKCS#12 files exported by the Keychain may require the legacy provider)
echo "$DEV_ID_APP_CERT" | base64 --decode > "$TMP_DIR/cert.p12"
p12() {
    "$OPENSSL" pkcs12 -in "$TMP_DIR/cert.p12" -passin env:DEV_ID_PASSWORD "$@" 2>/dev/null || "$OPENSSL" pkcs12 -legacy -in "$TMP_DIR/cert.p12" -passin env:DEV_ID_PASSWORD "$@"
}
p12 -clcerts -nokeys -out "$TMP_DIR/bundle-cert.pem"
p12 -nocerts -nodes -out "$TMP_DIR/bundle-key.pem"
"$OPENSSL" x509 -in "$TMP_DIR/bundle-cert.pem" -out "$TMP_DIR/cert.pem"
"$OPENSSL" pkey -in "$TMP_DIR/bundle-key.pem" -out "$TMP_DIR/key.pem"
rm "$TMP_DIR/cert.p12" "$TMP_DIR/bundle-cert.pem" "$TMP_DIR/bundle-key.pem"
echo "Signing certificate: $("$OPENSSL" x509 -in "$TMP_DIR/cert.pem" -noout -subject)"

# Downloads the intermediate certificate of Apple that issued the signing certificate (G2 or the previous one)
case "$("$OPENSSL" x509 -in "$TMP_DIR/cert.pem" -noout -issuer)" in
    *G2*) CA_URL="https://www.apple.com/certificateauthority/DeveloperIDG2CA.cer" ;;
    *) CA_URL="https://www.apple.com/certificateauthority/DeveloperIDCA.cer" ;;
esac
curl -fsSL "$CA_URL" -o "$TMP_DIR/ca.cer"
"$OPENSSL" x509 -inform DER -in "$TMP_DIR/ca.cer" -out "$TMP_DIR/ca.pem"
# The Developer ID Application certificates contain a critical extension of Apple that OpenSSL doesn't handle
# (1.2.840.113635.100.6.1.13), the complete verification is performed by the Keychain after the signature
"$OPENSSL" verify -ignore_critical -partial_chain -trusted "$TMP_DIR/ca.pem" "$TMP_DIR/cert.pem"

# Signs the extension
npx --yes @anthropic-ai/mcpb@2.1.2 sign "$MCPB_FILE" --cert "$TMP_DIR/cert.pem" --key "$TMP_DIR/key.pem" --intermediate "$TMP_DIR/ca.pem"
rm "$TMP_DIR/key.pem"

# Verifies the signature independently of node-forge (that doesn't implement the verification of PKCS#7 signatures):
# the integrity of the content with OpenSSL and the certificate chain like Claude does on macOS
python3 - "$MCPB_FILE" "$TMP_DIR" <<'EOF'
import sys
data = open(sys.argv[1], 'rb').read()
header = data.rindex(b'MCPB_SIG_V1')
footer = data.rindex(b'MCPB_SIG_END')
start = header + len(b'MCPB_SIG_V1') + 4
size = int.from_bytes(data[header + len(b'MCPB_SIG_V1'):start], 'little')
assert start + size == footer, 'Invalid signature block'
open(sys.argv[2] + '/content.mcpb', 'wb').write(data[:header])
open(sys.argv[2] + '/signature.der', 'wb').write(data[start:footer])
EOF
"$OPENSSL" smime -verify -binary -inform DER -in "$TMP_DIR/signature.der" -content "$TMP_DIR/content.mcpb" -noverify -out /dev/null
"$OPENSSL" pkcs7 -inform DER -in "$TMP_DIR/signature.der" -print_certs | awk '/-----BEGIN CERTIFICATE-----/,/-----END CERTIFICATE-----/' > "$TMP_DIR/chain.pem"
# Claude uses the first certificate as the signing certificate
if [ "$("$OPENSSL" x509 -in "$TMP_DIR/chain.pem" -noout -fingerprint -sha256)" != "$("$OPENSSL" x509 -in "$TMP_DIR/cert.pem" -noout -fingerprint -sha256)" ]; then
    echo "The first certificate of the signature is not the signing certificate"
    exit 1
fi
security verify-cert -c "$TMP_DIR/chain.pem" -p codeSign
echo "The extension $MCPB_FILE is signed"
