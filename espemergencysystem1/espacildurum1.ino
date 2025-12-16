/****************
 * ESP32 EMERGENCY SYSTEM – FULLY STABLE
 * - Telegram messaging
 * - Crash / reset reporting
 * - Non-blocking WiFi monitoring
 ****************/

#include <WiFi.h>
#include <HTTPClient.h>
#include "esp_system.h"
#include <time.h>


/* ========================== PINLER ========================== */
const int buttonPin = 12;
const int ledPin    = 14;
const int buzzerPin = 27;
#define LED_PIN 21   // durum LED'i
#define LED_STATUS 2   // ESP32 onboard LED (çoğu kartta)


/* ========================== BUTON ========================== */
int buttonState = HIGH;
int lastButtonState = HIGH;
unsigned long pressStart = 0;

/* ========================== SISTEM ========================== */
bool systemActive = false;

/* ========================== TELEGRAM ========================== */
String BOT_TOKEN = ""; // This place is private
String CHAT_ID   = ""; // This place is private


/* event flagleri */
volatile bool eventSingleClick = false;
volatile bool eventDoubleClick = false;
volatile bool eventSystemActivated = false;
unsigned long lastReportTime = 0;

/* ========================== WIFI ========================== */
const char* WIFI_SSID = "Tenda";
const char* WIFI_PASS = "Bant1970";

bool wifiOK = false;

unsigned long lastWifiCheck = 0;
const unsigned long wifiCheckInterval = 15000;

unsigned long lastBeginAttempt = 0;
const unsigned long beginAttemptInterval = 3000;

byte wifiRetryCount = 0;
const byte wifiRetryMax = 3;


unsigned long wifiLedTimer = 0;
bool wifiLedState = false;


byte fullResetTry = 0;
const byte fullResetMax = 2;
unsigned long lastFullResetAttempt = 0;
const unsigned long fullResetCooldown = 15000;

/* ========================== CRASH / RESET ========================== */
RTC_DATA_ATTR int bootCount = 0;
RTC_DATA_ATTR esp_reset_reason_t lastResetReason;
bool crashReportSent = false;


/* ================== ACIL LED ANIMASYON GLOBAL ================== */
volatile bool emergencyVisual = false;
unsigned long emergencyVisualStart = 0;

/* KIRMIZI LED PINLERI */
const int redLeds[] = {18, 5, 17, 16};
const int redLedCount = 4;
/* =============================================================== */


/* ========================== PROTOTIPLER ========================== */
void emergencyTrigger();
void ledBlink();
void buzzerTest();
void sendMessageTest();
void failSafe();
void checkModes();
String genelBilgi();

void sendCrashReport();

/* =========================================================== */
/*                  RESET SEBEBI STRING                        */
/* =========================================================== */
String resetReasonToString(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "Power On";
    case ESP_RST_EXT:       return "External Reset";
    case ESP_RST_SW:        return "Software Reset";
    case ESP_RST_PANIC:     return "Guru Meditation (Crash)";
    case ESP_RST_INT_WDT:   return "Interrupt WDT";
    case ESP_RST_TASK_WDT:  return "Task WDT";
    case ESP_RST_WDT:       return "Other WDT";
    case ESP_RST_DEEPSLEEP: return "Wake from DeepSleep";
    case ESP_RST_BROWNOUT:  return "Brownout (Voltage Drop)";
    default:                return "Unknown";
  }
}

/* =========================================================== */
/*                  TELEGRAM SEND                              */
/* =========================================================== */
bool telegramSend(const String &text) {
  if (!wifiOK) {
    Serial.println("[TG] WiFi yok, mesaj atilmadi");
    return false;
  }

  HTTPClient http;
  String url = "https://api.telegram.org/bot" + BOT_TOKEN + "/sendMessage";
  http.begin(url);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String msg = text;
  msg.replace("\n", "%0A");

  String body = "chat_id=" + CHAT_ID + "&text=" + msg;

  Serial.println("[TG] Gonderiliyor: " + text);
  int code = http.POST(body);

  if (code > 0) {
    Serial.printf("[TG] HTTP %d\n", code);
    http.end();
    return true;
  } else {
    Serial.println("[TG] GONDERIM HATA");
    http.end();
    return false;
  }
}

/* =========================================================== */
/*                  CRASH RAPOR                                */
/* =========================================================== */
void sendCrashReport() {
  if (crashReportSent) return;
  if (!wifiOK) return;

  String msg = "⚠️ ESP32 RESET RAPORU\n";
  msg += "• Boot: " + String(bootCount) + "\n";
  msg += "• Sebep: " + resetReasonToString(lastResetReason) + "\n";
  msg += "• Heap: " + String(ESP.getFreeHeap()) + " byte";

  telegramSend(msg);
  crashReportSent = true;
}

/* =========================================================== */
/*                  MESAJ MODULU                               */
/* =========================================================== */
void sendMessageTest() {

  // ================== SISTEM AKTIF ==================
  if (eventSystemActivated) {
    eventSystemActivated = false;

    String msg = "🟢 SISTEM AKTIF EDILDI\n\n";
    msg += genelBilgi();

    telegramSend(msg);
  }

  // ================== TEK TIK (ACIL) ==================
  if (eventSingleClick) {
    eventSingleClick = false;

    String msg = "🚨 ACIL DURUM - KUSMA-BULANTI-ATEŞ-BAŞ DÖNMESİ\n";
    msg += "Kullaniciya en kisa sürede ulaşin!\n\n";
    msg += genelBilgi();

    telegramSend(msg);
  }

  // ================== CIFT TIK (BILGI / IPTAL) ==================
  if (eventDoubleClick) {
    eventDoubleClick = false;

    String msg = "⚠️ UYARI kullaici rahatsız hissediyor \n";
    msg += "FMF bacak kilti - hafif grip vb..\n\n";
    msg += "kullaniciyla görüşmeniz en iyisi olacaktir\n";
    msg += genelBilgi();

    telegramSend(msg);
  }

  // ================== SAATLIK RAPOR ==================
  if (millis() - lastReportTime > 3600000UL) {  // 1 saat
    lastReportTime = millis();

    String rep = "📊 SAATLIK SISTEM RAPORU\n\n";
    rep += genelBilgi();

    telegramSend(rep);
  }
}


/* =========================================================== */
/*                  BUTON SISTEMI                              */
/* =========================================================== */
void emergencyTrigger() {
  static int clickCount = 0;
  static unsigned long lastRelease = 0;
  static unsigned long debounceTime = 0;
  static bool longPressDone = false;
  static unsigned long blinkTimer = 0;
  static bool ledState = false;

  buttonState = digitalRead(buttonPin);

  // ======================================================
  // SISTEM PASIF → LED YANIP SONER
  // ======================================================
  if (!systemActive) {
    if (millis() - blinkTimer > 500) {
      ledState = !ledState;
      digitalWrite(LED_PIN, ledState);
      blinkTimer = millis();
    }

    if (buttonState == LOW && lastButtonState == HIGH) {
      pressStart = millis();
      longPressDone = false;
    }

    // 3 sn → SISTEM ON
    if (buttonState == LOW && millis() - pressStart >= 3000 && !longPressDone) {
      longPressDone = true;
      systemActive = true;
      digitalWrite(LED_PIN, HIGH);
      eventSystemActivated = true;
    }

    lastButtonState = buttonState;
    return;
  }

  // ======================================================
  // SISTEM AKTIF → OFF (5 sn uzun basma)
  // ======================================================
  if (buttonState == LOW && lastButtonState == HIGH) {
    pressStart = millis();
  }

  if (buttonState == LOW && millis() - pressStart >= 5000) {
    systemActive = false;
    digitalWrite(LED_PIN, LOW);

    telegramSend("🔴 Sistem KAPATILDI (OFF moda alindi)");

    Serial.println("[BUTON] 5sn basildi -> SISTEM OFF");

    // buton bırakılana kadar bekle (tekrar tetiklenmesin)
    while (digitalRead(buttonPin) == LOW) delay(10);

    lastButtonState = HIGH;
    return;
  }

  // ======================================================
  // SISTEM AKTIF → TIKLAMALAR
  // ======================================================
  if (millis() - debounceTime < 40) {
    lastButtonState = buttonState;
    return;
  }

  if (buttonState == HIGH && lastButtonState == LOW) {
    if (millis() - pressStart < 3000) {
      clickCount++;
      lastRelease = millis();
    }
    debounceTime = millis();
  }

  // ======================================================
  // TIKLAMA KARARI + LED GERI BILDIRIM
  // ======================================================
  if (clickCount > 0 && millis() - lastRelease > 350) {

    if (clickCount == 1) {
      eventSingleClick = true;
      emergencyVisual = true;
      emergencyVisualStart = millis();

      // 🔴 LED 1 kere blink
      digitalWrite(LED_PIN, LOW);
      delay(120);
      digitalWrite(LED_PIN, HIGH);
    }

    else if (clickCount == 2) {
      eventDoubleClick = true;
      emergencyVisual = true;
      emergencyVisualStart = millis();

      // 🔴🔴 LED 2 kere blink
      for (int i = 0; i < 2; i++) {
        digitalWrite(LED_PIN, LOW);
        delay(120);
        digitalWrite(LED_PIN, HIGH);
        delay(120);
      }
    }

    clickCount = 0;
  }

  lastButtonState = buttonState;
}


/* =========================================================== */
/*                  WIFI KONTROL                               */
/* =========================================================== */
bool dnsTest() {
  IPAddress ip;
  return WiFi.hostByName("google.com", ip);
}

bool netTest() {
  WiFiClient c;
  if (c.connect("google.com", 80)) {
    c.stop();
    return true;
  }
  return false;
}

void hardWiFiReset() {
  Serial.println("[WiFi] FULL RESET");
  WiFi.disconnect(true, true);
  delay(200);
  WiFi.mode(WIFI_OFF);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lastBeginAttempt = millis();
}

void checkModes() {
  if (millis() - lastWifiCheck < wifiCheckInterval) return;
  lastWifiCheck = millis();

  Serial.println("=== WIFI CHECK ===");

  if (WiFi.status() == WL_CONNECTED) {
    wifiOK = true;
    wifiRetryCount = 0;
    fullResetTry = 0;

    if (!dnsTest() || !netTest()) wifiOK = false;
  } else {
    wifiOK = false;

    if (millis() - lastBeginAttempt > beginAttemptInterval) {
      lastBeginAttempt = millis();

      if (wifiRetryCount < wifiRetryMax) {
        wifiRetryCount++;
        Serial.printf("[WiFi] begin %d/%d\n", wifiRetryCount, wifiRetryMax);
        WiFi.begin(WIFI_SSID, WIFI_PASS);
      } else if (millis() - lastFullResetAttempt > fullResetCooldown) {
        lastFullResetAttempt = millis();

        if (fullResetTry < fullResetMax) {
          fullResetTry++;
          hardWiFiReset();
        } else {
          ESP.restart();
        }
      }
    }
  }

  // ==================================================
// LED DURUM GOSTERGESI (WiFi)
// SADECE WiFi HATASI VARSA PIN 16 YANAR
// ==================================================
if (!wifiOK) {
  // ❌ WiFi HATALI → LED 16 SABİT YANIK
  digitalWrite(16, HIGH);
} else {
  // ✅ WiFi SAGLAM → LED KAPALI
  digitalWrite(16, LOW);
}
}


/* =========================================================== */
/*                  BOS MODULLER                               */
/* =========================================================== */
int mode = 0;
bool state = false;
int blinkCount = 0;   // kaç kez blink yapıldı

  void ledBlink() {
  static byte mode = 0;                 // animasyon modu
  static unsigned long timer = 0;
  static int index = 0;
  static bool state = false;
  static int direction = 1;

  // Hız (istersen değiştir)
  const unsigned long interval = 180;

  if (millis() - timer < interval) return;
  timer = millis();

  // ❗ sistem aktif değilse tüm kırmızılar kapalı
  if (!systemActive) {
    for (int i = 0; i < redLedCount; i++)
      digitalWrite(redLeds[i], LOW);
    return;
  }

  // ==================================================
// MODE 0 → HEPSİ AYNI ANDA BLINK (3 KEZ)
// ==================================================
if (mode == 0) {

  state = !state;

  for (int i = 0; i < redLedCount; i++) {
    digitalWrite(redLeds[i], state);
  }

  // SADECE SÖNÜŞTE say
  if (state == false) {
    blinkCount++;

    if (blinkCount >= 3) {
      blinkCount = 0;   // sıfırla
      mode = 1;         // diğer moda geç
    }
  }
}

  // ==================================================
  // MODE 1 → DALGALI (→ → →)
  // ==================================================
  else if (mode == 1) {
    for (int i = 0; i < redLedCount; i++)
      digitalWrite(redLeds[i], LOW);

    digitalWrite(redLeds[index], HIGH);
    index++;

    if (index >= redLedCount) {
      index = redLedCount - 1;
      mode = 2;
      direction = -1;
    }
  }

  // ==================================================
  // MODE 2 → PING PONG (← →)
  // ==================================================
  else if (mode == 2) {
    for (int i = 0; i < redLedCount; i++)
      digitalWrite(redLeds[i], LOW);

    digitalWrite(redLeds[index], HIGH);
    index += direction;

    if (index <= 0 || index >= redLedCount - 1) {
      direction *= -1;
    }

    // biraz oynasın sonra başa dönsün
    static byte bounceCount = 0;
    bounceCount++;
    if (bounceCount > 12) {
      bounceCount = 0;
      index = 0;
      mode = 0;
    }
  }
}


void buzzerTest() {}

String genelBilgi() {

  String g = "";

  // ---- Calisma suresi ----
  unsigned long sn = millis() / 1000;
  unsigned long dk = sn / 60;
  unsigned long saat = dk / 60;

  g += "⏱ Calisma: ";
  g += String(saat) + "s ";
  g += String(dk % 60) + "dk\n";

  // ---- Saat / Tarih (Internet) ----
  struct tm timeinfo;
  if (WiFi.status() == WL_CONNECTED && getLocalTime(&timeinfo)) {

    char buf[64];
    strftime(buf, sizeof(buf), "%d.%m.%Y %H:%M:%S", &timeinfo);

    g += "🕒 Tarih/Saat: ";
    g += String(buf) + "\n";

  } else {
    g += "🕒 Tarih/Saat: Alinamadi ❌\n";
  }

  // ---- WiFi ----
  g += "📶 WiFi: ";
  g += wifiOK ? "Bagli ✅\n" : "KOPUK ❌\n";

  // ---- IP ----
  if (wifiOK) {
    g += "🌐 IP: ";
    g += WiFi.localIP().toString() + "\n";
  }

  // ---- Bellek ----
  g += "🧠 Heap: ";
  g += String(ESP.getFreeHeap()) + " byte\n";

  return g;
}




/* =========================================================== */
/*                  SETUP                                     */
/* =========================================================== */
void setup() {
  Serial.begin(115200);
  pinMode(16, OUTPUT);


  // === KIRMIZI ACIL LED PINLERI ===
for (int i = 0; i < redLedCount; i++) {
  pinMode(redLeds[i], OUTPUT);
  digitalWrite(redLeds[i], LOW); // başlangıçta kapalı
}

pinMode(LED_STATUS, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  pinMode(buzzerPin, OUTPUT);
  pinMode(LED_PIN, OUTPUT);

  bootCount++;
  lastResetReason = esp_reset_reason();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lastBeginAttempt = millis();
  // === INTERNET SAAT AYARI (RTC YOK) ===
configTime(3 * 3600, 0, "pool.ntp.org", "time.nist.gov");
Serial.println("[TIME] NTP ayari yapildi");


  Serial.println("=== SISTEM BASLADI ===");
  Serial.println("Reset nedeni: " + resetReasonToString(lastResetReason));
}

/* =========================================================== */
/*                  LOOP                                      */
/* =========================================================== */
void loop() {
  checkModes();
  emergencyTrigger();
  ledBlink();
  buzzerTest();
  sendMessageTest();
  sendCrashReport();
  delay(10);
}
