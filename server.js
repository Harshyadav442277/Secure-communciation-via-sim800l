const https = require('https');
const fs = require('fs');

const options = {
  key: fs.readFileSync('server-key.pem'),
  cert: fs.readFileSync('server-cert.pem'),
  ca: fs.readFileSync('ca-cert.pem'), 
  requestCert: true, 
  rejectUnauthorized: true 
};

const server = https.createServer(options, (req, res) => {
  console.log(`\n[SUCCESS] Secure mTLS connection established!`);
  
  let body = '';
  req.on('data', chunk => { body += chunk.toString(); });
  
  req.on('end', () => {
    console.log(`[Message from SIM800L]: ${body}`);
    res.writeHead(200);
    res.end('Hello ESP32, Server verified your identity and received your data!\n');
  });
});

// --- THIS WILL TELL US WHY IT IS FAILING ---
server.on('tlsClientError', (err, tlsSocket) => {
    console.log('\n[TLS HANDSHAKE FAILED]:', err.message);
});

server.listen(4433, () => {
  console.log('mTLS Server is listening on port 4433...');
});