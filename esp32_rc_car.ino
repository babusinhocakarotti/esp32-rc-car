#include <WiFi.h>
#include <WiFiUdp.h>

// ================= AĞ AYARLARI (AP MODU) =================
const char* AP_SSID = "ESP32_RC_CAR";
const char* AP_PASS = "12345678"; // En az 8 karakter
const unsigned int UDP_PORT = 4210;

WiFiUDP udp;
char incomingPacket[64];

// ================= PIN TANIMLAMALARI =================
// Motor Sürücü (L298N / TB6612FNG - İleri/Geri ve Sağ/Sol)
const int PIN_MOTOR_FWD = 26;  // İleri (IN1)
const int PIN_MOTOR_BWD = 27;  // Geri  (IN2)
const int PIN_STEER_L   = 14;  // Sol   (IN3)
const int PIN_STEER_R   = 12;  // Sağ   (IN4)

// Aydınlatma & Buzzer
const int PIN_LED_FRONT = 25;  // Ön Beyaz LED (Far & Selektör)
const int PIN_LED_STOP  = 33;  // Arka Kırmızı LED (Stop / Fren)
const int PIN_BUZZER    = 32;  // Pasif veya Aktif Buzzer

// 3 Pinli IR Engel Sensörü (VCC -> 3.3V, GND -> GND, OUT -> GPIO 18)
const int PIN_IR_SENSOR = 18;
// Çoğu IR sensör engel görünce LOW verir. Tersi çalışırsa HIGH yap.
const int IR_OBSTACLE_STATE = LOW;

// ================= DURUM DEĞİŞKENLERİ =================
bool cmdW = false, cmdS = false, cmdA = false, cmdD = false;
bool cmdBrake = false, cmdHeadlight = false, cmdFlash = false, cmdHorn = false;

bool wasMoving = false;
unsigned long autoBrakeTimer = 0;
unsigned long lastPacketTime = 0;
const unsigned long FAILSAFE_TIMEOUT = 500; // 500ms veri gelmezse dur

// Sensör ve Zamanlayıcılar
bool obstacleDetected = false;

unsigned long lastFlashToggle = 0;
bool flashState = false;

unsigned long lastBeepToggle = 0;
bool beepState = false;

void setup() {
  Serial.begin(115200);

  // Pin Modları
  pinMode(PIN_MOTOR_FWD, OUTPUT);
  pinMode(PIN_MOTOR_BWD, OUTPUT);
  pinMode(PIN_STEER_L, OUTPUT);
  pinMode(PIN_STEER_R, OUTPUT);
  pinMode(PIN_LED_FRONT, OUTPUT);
  pinMode(PIN_LED_STOP, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_IR_SENSOR, INPUT);

  stopAllMotors();

  // Wi-Fi Access Point Başlatma
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress IP = WiFi.softAPIP();
  Serial.print("AP Baslatildi. IP Adresi: ");
  Serial.println(IP); // Varsayılan: 192.168.4.1

  udp.begin(UDP_PORT);
  Serial.printf("UDP Port %d dinleniyor...\n", UDP_PORT);
}

void loop() {
  unsigned long now = millis();

  // 1. UDP Paketlerini Dinle ve Ayrıştır
  handleUDP(now);

  // 2. Failsafe (Bağlantı koptuysa motorları durdur)
  if (now - lastPacketTime > FAILSAFE_TIMEOUT) {
    resetCommands();
  }

  // 3. IR Engel Sensörünü Oku
  obstacleDetected = (digitalRead(PIN_IR_SENSOR) == IR_OBSTACLE_STATE);

  // 4. Alt Sistemleri Güncelle
  updateMotors(now);
  updateLights(now);
  updateBuzzer(now);
}

// ================= UDP İŞLEME =================
// Paket Formatı: "W,S,A,D,SPACE,F,G,H" -> Örn: "1,0,0,1,0,1,0,0"
void handleUDP(unsigned long now) {
  int packetSize = udp.parsePacket();
  if (packetSize) {
    int len = udp.read(incomingPacket, sizeof(incomingPacket) - 1);
    if (len > 0) {
      incomingPacket[len] = '\0';
      int w, s, a, d, brk, f, g, h;
      if (sscanf(incomingPacket, "%d,%d,%d,%d,%d,%d,%d,%d", &w, &s, &a, &d, &brk, &f, &g, &h) == 8) {
        cmdW = (w == 1);
        cmdS = (s == 1);
        cmdA = (a == 1);
        cmdD = (d == 1);
        cmdBrake = (brk == 1);
        cmdHeadlight = (f == 1);
        cmdFlash = (g == 1);
        cmdHorn = (h == 1);
        lastPacketTime = now;
      }
    }
  }
}

// ================= MOTOR KONTROLÜ =================
void updateMotors(unsigned long now) {
  // Aktif Fren (Space) basılıysa motorları durdur
  if (cmdBrake) {
    digitalWrite(PIN_MOTOR_FWD, LOW);
    digitalWrite(PIN_MOTOR_BWD, LOW);
    wasMoving = false;
  } else if (cmdW && !cmdS) {
    digitalWrite(PIN_MOTOR_FWD, HIGH);
    digitalWrite(PIN_MOTOR_BWD, LOW);
    wasMoving = true;
  } else if (cmdS && !cmdW) {
    digitalWrite(PIN_MOTOR_FWD, LOW);
    digitalWrite(PIN_MOTOR_BWD, HIGH);
    wasMoving = true;
  } else {
    // Gazdan ayak çekildiğinde 400ms otomatik stop lambası yak
    if (wasMoving) {
      autoBrakeTimer = now + 400;
      wasMoving = false;
    }
    digitalWrite(PIN_MOTOR_FWD, LOW);
    digitalWrite(PIN_MOTOR_BWD, LOW);
  }

  // Direksiyon Kontrolü (Sağ / Sol)
  if (cmdA && !cmdD) {
    digitalWrite(PIN_STEER_L, HIGH);
    digitalWrite(PIN_STEER_R, LOW);
  } else if (cmdD && !cmdA) {
    digitalWrite(PIN_STEER_L, LOW);
    digitalWrite(PIN_STEER_R, HIGH);
  } else {
    digitalWrite(PIN_STEER_L, LOW);
    digitalWrite(PIN_STEER_R, LOW);
  }
}

// ================= AYDINLATMA KONTROLÜ =================
void updateLights(unsigned long now) {
  // Stop Lambası: Space basılıysa VEYA gazdan yeni çekildiyse yanar
  if (cmdBrake || now < autoBrakeTimer) {
    digitalWrite(PIN_LED_STOP, HIGH);
  } else {
    digitalWrite(PIN_LED_STOP, LOW);
  }

  // Ön Farlar ve Selektör (G tuşu basılıysa 100ms aralıkla çakar yapar)
  if (cmdFlash) {
    if (now - lastFlashToggle >= 100) {
      lastFlashToggle = now;
      flashState = !flashState;
      digitalWrite(PIN_LED_FRONT, flashState ? HIGH : LOW);
    }
  } else {
    digitalWrite(PIN_LED_FRONT, cmdHeadlight ? HIGH : LOW);
  }
}

// ================= BUZZER ÖNCELİK YÖNETİMİ =================
void updateBuzzer(unsigned long now) {
  // ÖNCELİK 1: Manuel Korna (H tuşu)
  if (cmdHorn) {
    tone(PIN_BUZZER, 650); // Kalın korna tonu
    return;
  }

  // ÖNCELİK 2: IR Engel Sensörü (Hızlı ve tiz acil uyarı bipi)
  if (obstacleDetected) {
    if (now - lastBeepToggle >= 120) {
      lastBeepToggle = now;
      beepState = !beepState;
      if (beepState) tone(PIN_BUZZER, 1800);
      else noTone(PIN_BUZZER);
    }
    return;
  }

  // ÖNCELİK 3: Geri Vites Uyarısı (S tuşu - daha yavaş ve kalın ton)
  if (cmdS && !cmdBrake) {
    if (now - lastBeepToggle >= 350) {
      lastBeepToggle = now;
      beepState = !beepState;
      if (beepState) tone(PIN_BUZZER, 1100);
      else noTone(PIN_BUZZER);
    }
    return;
  }

  // Hiçbiri aktif değilse sustur
  noTone(PIN_BUZZER);
}

void stopAllMotors() {
  digitalWrite(PIN_MOTOR_FWD, LOW);
  digitalWrite(PIN_MOTOR_BWD, LOW);
  digitalWrite(PIN_STEER_L, LOW);
  digitalWrite(PIN_STEER_R, LOW);
}

void resetCommands() {
  cmdW = cmdS = cmdA = cmdD = cmdBrake = cmdFlash = cmdHorn = false;
}