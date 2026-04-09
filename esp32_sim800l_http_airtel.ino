/*
  ESP32 + SIM800L Airtel HTTP test

  Purpose:
  - Connect SIM800L to Airtel GPRS
  - Send data to an HTTP endpoint
  - Print server response in Serial Monitor

  IMPORTANT:
  1) SIM800L needs stable 3.7V-4.2V supply with >=2A peak.
  2) Your laptop localhost is not reachable from mobile network directly.
     Use a public URL (for example, ngrok) and set SERVER_URL below.
*/

// ---------- Hardware UART pins ----------
static const int SIM800L_RX = 16; // ESP32 RX2  <- SIM800L TX
static const int SIM800L_TX = 17; // ESP32 TX2  -> SIM800L RX

// ---------- SIM800 settings ----------
static const unsigned long MODEM_BAUD = 115200;

// Airtel APN (India). If this does not work in your circle, try "internet".
static const char APN[] = "airtelgprs.com";
static const char APN_USER[] = "";
static const char APN_PASS[] = "";

// Put your public endpoint here.
// Example: "https://abcd1234.ngrok-free.app/data?message=hello_from_sim800"
// NOTE: Some SIM800L firmware versions fail with modern HTTPS/TLS endpoints.
static const char SERVER_URL[] = "https://f50c-182-66-218-121.ngrok-free.app/data?message=hello_from_sim800";

HardwareSerial sim800(2);

void clearModemRx() {
  while (sim800.available()) {
    sim800.read();
  }
}

String readFor(unsigned long waitMs) {
  String out = "";
  unsigned long start = millis();

  while (millis() - start < waitMs) {
    while (sim800.available()) {
      out += char(sim800.read());
    }
  }

  out.trim();
  return out;
}

String sendAT(const String &cmd, unsigned long waitMs = 1500) {
  clearModemRx();
  sim800.println(cmd);
  String resp = readFor(waitMs);

  Serial.print("> ");
  Serial.println(cmd);
  if (resp.length() == 0) {
    Serial.println("< [NO RESPONSE]");
  } else {
    Serial.println("< " + resp);
  }

  return resp;
}

bool hasOk(const String &resp) {
  return resp.indexOf("OK") != -1;
}

bool modemReady() {
  for (int i = 0; i < 5; i++) {
    if (hasOk(sendAT("AT", 1200))) {
      return true;
    }
    delay(500);
  }
  return false;
}

bool attachGprs() {
  if (!hasOk(sendAT("AT+SAPBR=3,1,\"CONTYPE\",\"GPRS\""))) {
    return false;
  }

  String apnCmd = String("AT+SAPBR=3,1,\"APN\",\"") + APN + "\"";
  if (!hasOk(sendAT(apnCmd))) {
    return false;
  }

  if (String(APN_USER).length() > 0) {
    String userCmd = String("AT+SAPBR=3,1,\"USER\",\"") + APN_USER + "\"";
    if (!hasOk(sendAT(userCmd))) {
      return false;
    }
  }

  if (String(APN_PASS).length() > 0) {
    String passCmd = String("AT+SAPBR=3,1,\"PWD\",\"") + APN_PASS + "\"";
    if (!hasOk(sendAT(passCmd))) {
      return false;
    }
  }

  // Open bearer
  String openResp = sendAT("AT+SAPBR=1,1", 10000);
  if (!hasOk(openResp)) {
    // Sometimes bearer is already open; continue to status check.
    Serial.println("Bearer open returned non-OK, checking bearer status...");
  }

  String statusResp = sendAT("AT+SAPBR=2,1", 3000);
  // +SAPBR: 1,1,"ip"
  return statusResp.indexOf("+SAPBR: 1,1") != -1;
}

bool httpGetAndPrint() {
  // Keep HTTP stack clean
  sendAT("AT+HTTPTERM", 1000);

  if (!hasOk(sendAT("AT+HTTPINIT", 2000))) {
    return false;
  }

  bool useSsl = String(SERVER_URL).startsWith("https://");
  if (useSsl) {
    sendAT("AT+HTTPSSL=1", 2000);
  } else {
    sendAT("AT+HTTPSSL=0", 2000);
  }

  if (!hasOk(sendAT("AT+HTTPPARA=\"CID\",1"))) {
    sendAT("AT+HTTPTERM", 1000);
    return false;
  }

  // Follow HTTP 30x redirects when server responds with a Location header.
  sendAT("AT+HTTPPARA=\"REDIR\",1", 2000);

  String urlCmd = String("AT+HTTPPARA=\"URL\",\"") + SERVER_URL + "\"";
  if (!hasOk(sendAT(urlCmd, 3000))) {
    sendAT("AT+HTTPTERM", 1000);
    return false;
  }

  String actionResp = sendAT("AT+HTTPACTION=0", 9000);
  // Expected async line: +HTTPACTION: 0,<status>,<len>
  if (actionResp.indexOf("+HTTPACTION: 0,") == -1) {
    // Give one more chance to read delayed URC.
    String delayed = readFor(4000);
    if (delayed.length() > 0) {
      Serial.println("< " + delayed);
      actionResp += "\n" + delayed;
    }
  }

  String readResp = sendAT("AT+HTTPREAD", 5000);
  sendAT("AT+HTTPTERM", 1000);

  // Print the server reply block clearly.
  Serial.println("================ SERVER REPLY ================");
  if (readResp.length() == 0) {
    Serial.println("No payload received.");
  } else {
    Serial.println(readResp);
  }
  Serial.println("==============================================");

  return actionResp.indexOf("+HTTPACTION: 0,200") != -1;
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  Serial.println();
  Serial.println("ESP32 + SIM800L Airtel HTTP test starting...");

  sim800.begin(MODEM_BAUD, SERIAL_8N1, SIM800L_RX, SIM800L_TX);
  delay(1000);

  if (!modemReady()) {
    Serial.println("Modem not responding. Check wiring/power/baud.");
    return;
  }

  sendAT("ATE0", 1200);
  sendAT("AT+CPIN?", 2000);
  sendAT("AT+CSQ", 1200);
  sendAT("AT+CREG?", 1200);
  sendAT("AT+COPS?", 3000);

  if (!attachGprs()) {
    Serial.println("GPRS attach failed. Check APN and signal.");
    return;
  }

  if (String(SERVER_URL).indexOf("REPLACE_WITH") != -1) {
    Serial.println("Please edit SERVER_URL with your public URL, then upload again.");
    return;
  }

  bool ok = httpGetAndPrint();
  if (ok) {
    Serial.println("HTTP GET successful.");
  } else {
    Serial.println("HTTP GET failed. Check URL/APN/connectivity.");
  }

  Serial.println("Type 's' in Serial Monitor to send again.");
}

void loop() {
  // Send request again when user types s
  if (Serial.available()) {
    char c = char(Serial.read());
    if (c == 's' || c == 'S') {
      Serial.println("Manual send triggered...");
      if (!attachGprs()) {
        Serial.println("GPRS attach failed.");
      } else {
        bool ok = httpGetAndPrint();
        Serial.println(ok ? "HTTP GET successful." : "HTTP GET failed.");
      }
    }
  }

  // Keep passthrough for debugging AT commands if needed.
  while (sim800.available()) {
    Serial.write(sim800.read());
  }
}
