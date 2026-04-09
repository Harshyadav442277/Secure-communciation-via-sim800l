const https = require('https');
const fs = require('fs');
const crypto = require('crypto');

function mustGetKeyHex(envName) {
  const keyHex = process.env[envName];
  if (!keyHex) {
    throw new Error(`${envName} is not set. Expected 64 hex chars (32-byte key).`);
  }

  if (!/^[0-9a-fA-F]{64}$/.test(keyHex)) {
    throw new Error(`${envName} must be exactly 64 hex characters.`);
  }

  return Buffer.from(keyHex, 'hex');
}

function decryptChaCha20Poly1305(packet, key) {
  if (!packet || packet.alg !== 'chacha20-poly1305') {
    throw new Error('Invalid packet algorithm.');
  }

  const nonce = Buffer.from(packet.nonce, 'base64');
  const ciphertext = Buffer.from(packet.ciphertext, 'base64');
  const tag = Buffer.from(packet.tag, 'base64');

  const decipher = crypto.createDecipheriv('chacha20-poly1305', key, nonce, {
    authTagLength: 16,
  });

  decipher.setAuthTag(tag);

  const plaintext = Buffer.concat([
    decipher.update(ciphertext),
    decipher.final(),
  ]);

  return plaintext.toString('utf8');
}

function parseLinePacket(line) {
  const trimmed = String(line || '').trim();
  const parts = trimmed.split('|');

  if (parts.length !== 4 || parts[0] !== 'v1') {
    throw new Error('Invalid packet line format. Expected v1|nonce|ciphertext|tag');
  }

  return {
    alg: 'chacha20-poly1305',
    nonce: parts[1],
    ciphertext: parts[2],
    tag: parts[3],
  };
}

const hop1Key = mustGetKeyHex('PC_TO_ESP_KEY_HEX');
const hop2Key = mustGetKeyHex('ESP_TO_SERVER_KEY_HEX');
const maxBodyBytes = 2048;
const verboseLogs = process.env.VERBOSE_LOGS === '1';

const options = {
  key: fs.readFileSync('server-key.pem'),
  cert: fs.readFileSync('server-cert.pem'),
  ca: fs.readFileSync('ca-cert.pem'),
  requestCert: true,
  rejectUnauthorized: true,
};

const server = https.createServer(options, (req, res) => {
  if (req.method !== 'POST' || req.url !== '/api/test') {
    res.writeHead(404, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: false, error: 'Not found' }));
    req.destroy();
    return;
  }

  const contentType = String(req.headers['content-type'] || '');
  if (contentType !== 'text/plain') {
    res.writeHead(415, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: false, error: 'Unsupported content type' }));
    req.destroy();
    return;
  }

  const contentLength = Number(req.headers['content-length'] || 0);
  if (!Number.isInteger(contentLength) || contentLength <= 0 || contentLength > maxBodyBytes) {
    res.writeHead(413, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: false, error: 'Payload too large' }));
    req.destroy();
    return;
  }

  let body = '';
  let bodyBytes = 0;

  req.on('data', (chunk) => {
    bodyBytes += chunk.length;
    if (bodyBytes > maxBodyBytes) {
      res.writeHead(413, { 'Content-Type': 'application/json' });
      res.end(JSON.stringify({ ok: false, error: 'Payload too large' }));
      req.destroy();
      return;
    }

    body += chunk.toString('utf8');
  });

  req.on('end', () => {
    try {
      const outerPacket = parseLinePacket(body);
      const innerLine = decryptChaCha20Poly1305(outerPacket, hop2Key);
      const innerPacket = parseLinePacket(innerLine);
      const plaintext = decryptChaCha20Poly1305(innerPacket, hop1Key);

      console.log('\n[SUCCESS] mTLS + double app-layer decrypt OK');
      console.log('Client authorized:', req.client.authorized);
      console.log('[Decrypted message]:', plaintext);
      if (verboseLogs) {
        console.log('[Inner line from ESP32]:', innerLine);
      }

      res.writeHead(200, { 'Content-Type': 'application/json' });
      if (verboseLogs) {
        res.end(JSON.stringify({ ok: true, innerLine, plaintext }));
      } else {
        res.end(JSON.stringify({ ok: true }));
      }
    } catch (err) {
      console.log('\n[ERROR] Payload decrypt failed:', err.message);
      res.writeHead(400, { 'Content-Type': 'application/json' });
      res.end(JSON.stringify({ ok: false, error: err.message }));
    }
  });
});

server.on('tlsClientError', (err, tlsSocket) => {
  console.log('\n[TLS HANDSHAKE FAILED]:', err.message);
  console.log('[TLS code]:', err.code || 'n/a');
  if (tlsSocket) {
    console.log('[TLS socket authorized]:', tlsSocket.authorized);
    console.log('[TLS authorizationError]:', tlsSocket.authorizationError || 'n/a');
  }
});

server.listen(4433, () => {
  console.log('mTLS + ChaCha20-Poly1305 server listening on port 4433...');
});
