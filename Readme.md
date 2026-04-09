# GSM Module Secure Relay (ESP32 + SIM800L)

Minimal reference project for sending a message from PC to ESP32 over USB, then forwarding it to a remote server over GSM with mTLS.

## What this does

- PC encrypts plaintext with ChaCha20-Poly1305 and sends one packet line over USB.
- ESP32 validates that packet format, wraps it in a second ChaCha20-Poly1305 layer, and posts it to the server through SIM800L.
- Server verifies the ESP32 client certificate (mTLS), decrypts both layers, and prints the original plaintext.

Packet format:

v1|nonce_base64|ciphertext_base64|tag_base64

## Project files

- Sender script: pc_usb_sender.js
- Listener server: server_chacha.js
- ESP32 firmware: IDE_code/IDE_code.ino

Certificates and keys used by mTLS are in this folder as PEM files.

## Quick start

1. Install dependencies

     npm install

2. Start listener server (PowerShell)

     $env:PC_TO_ESP_KEY_HEX="ff112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
     $env:ESP_TO_SERVER_KEY_HEX="ffeeddccbbaa9988776655aa33221100ffeeddccccaa99117766554433221100"
     node .\server_chacha.js

3. Start ngrok tunnel on receiver machine

     ngrok tcp 4433

4. Update and flash ESP32 firmware

     - Set tunnel_host and tunnel_port in IDE_code/IDE_code.ino to the current ngrok endpoint.
     - Keep esp_to_server_key_hex in firmware equal to ESP_TO_SERVER_KEY_HEX on the server.
     - Upload firmware.

5. Send a message from sender machine

     $env:PC_TO_ESP_KEY_HEX="ff112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
     node .\pc_usb_sender.js COM3 "hello"

## Expected logs

- On sender: packet sent, then ESP32 serial output.
- On server: success/auth lines and decrypted message.

## Common issues

- mTLS connect failed on ESP32:
    - Check CA/server/client certificate chain.
    - Confirm firmware x509 time is inside certificate validity period.
    - Regenerate cert if ngrok host/SAN mismatch exists.

- No plaintext visible on listener:
    - Use server_chacha.js (not server.js).
    - Restart server after code changes.
    - Ensure both key env vars are set before starting server.

- Intermittent serial failures:
    - Verify correct COM port and stable USB connection.
    - Increase SERIAL_OPEN_DELAY_MS if board resets on serial open.

## Security notes

- Never share private key files (ca-key.pem, server-key.pem, client-key.pem).
- Rotate both ChaCha keys before any production use.
- This repository is best treated as a learning/prototype setup.

