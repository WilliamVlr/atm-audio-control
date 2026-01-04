#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>

// Library Audio wajib
#include <AudioGeneratorWAV.h>
#include <AudioOutputI2S.h>
#include <AudioFileSourceHTTPStream.h>
#include <AudioFileSourceBuffer.h> // <--- WAJIB DITAMBAH

/* ================== KONFIGURASI ================== */

const char* WIFI_SSID = "Winresidence 4A";
const char* WIFI_PASS = "6718september8";

const char* MQTT_HOST = "192.168.18.150";
const uint16_t MQTT_PORT = 1883;
const char* MQTT_TOPIC = "atm/text/input";
const char* MQTT_USER  = "root";
const char* MQTT_PASS  = "qwer";

const char* TTS_SERVER = "http://192.168.18.102:8001/convert-text-to-speech";

/* ================== GLOBAL VARIABLES ================== */

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

// Objek Audio Pointer
AudioGeneratorWAV *wav = nullptr;
AudioFileSourceHTTPStream *file = nullptr;
AudioFileSourceBuffer *buff = nullptr; // <--- Buffer Object
AudioOutputI2S *out = nullptr;

bool isPlaying = false;

/* ================== HELPER: URL ENCODE ================== */
// Fungsi untuk mengubah karakter aneh (! , ?) menjadi format URL (%21 %2C)
String urlEncode(String str) {
    String encodedString = "";
    char c;
    char code0;
    char code1;
    for (int i = 0; i < str.length(); i++) {
        c = str.charAt(i);
        if (isalnum(c)) {
            encodedString += c;
        } else {
            code1 = (c & 0xf) + '0';
            if ((c & 0xf) > 9) {
                code1 = (c & 0xf) - 10 + 'A';
            }
            c = (c >> 4) & 0xf;
            code0 = c + '0';
            if (c > 9) {
                code0 = c - 10 + 'A';
            }
            encodedString += '%';
            encodedString += code0;
            encodedString += code1;
        }
    }
    return encodedString;
}

/* ================== AUDIO ENGINE ================== */

void stopPlaying() {
  if (wav) {
    wav->stop();
    delete wav;
    wav = nullptr;
  }
  if (buff) {
    buff->close();
    delete buff;
    buff = nullptr;
  }
  if (file) {
    delete file;
    file = nullptr;
  }
  isPlaying = false;
  Serial.println("--- Audio Berhenti ---");
}

void playTTS(const String& text) {
  // 1. Hentikan audio sebelumnya
  if (isPlaying) stopPlaying();

  Serial.println("+++ Memulai TTS +++");

  // 2. Gunakan URL Encode yang benar (menangani spasi, koma, tanda seru)
  String url = String(TTS_SERVER) + "?text=" + urlEncode(text);
  Serial.print("Stream URL: "); Serial.println(url);

  // 3. Alokasi Memori
  // Urutannya PENTING: File -> Buffer -> Generator
  file = new AudioFileSourceHTTPStream(url.c_str());
  
  // Buat buffer 4KB (4096 bytes) untuk menampung data awal
  // Ini memberi waktu bagi WAV decoder untuk membaca header dengan aman
  // buff = new AudioFileSourceBuffer(file, 4096); 
  
  // wav = new AudioGeneratorWAV();

  // 4. Mulai Playback via BUFFER (bukan file langsung)
  // if (wav->begin(buff, out)) {
  //   Serial.println("Status: Decoding WAV via Buffer...");
  //   isPlaying = true;
  // } else {
  //   Serial.println("Error: Gagal memproses Header WAV! Cek URL di browser.");
  //   stopPlaying();
  // }
}

/* ================== MQTT HANDLER ================== */

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String text;
  for (unsigned int i = 0; i < length; i++) {
    text += (char)payload[i];
  }
  
  Serial.print("Pesan Masuk: ");
  Serial.println(text);
  
  playTTS(text);
}

void ensureMQTT() {
  if (!mqtt.connected()) {
    Serial.print("Menghubungkan MQTT...");
    String clientId = "ESP8266-TTS-" + String(random(0xffff), HEX);

    if (mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS)) {
      Serial.println("Berhasil!");
      mqtt.subscribe(MQTT_TOPIC);
    } else {
      delay(1000);
    }
  }
}

/* ================== SETUP ================== */

void setup() {
  Serial.begin(115200);
  delay(500);

  // Optimasi WiFi untuk Streaming Audio
  WiFi.setSleepMode(WIFI_NONE_SLEEP);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
  }
  Serial.println("\nWiFi Terhubung.");

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(mqttCallback);

  // Setup Audio Output
  out = new AudioOutputI2S();
  out->SetPinout(14, 12, 13); // BCLK=D5, LRC=D6, DIN=D7
  out->SetGain(0.8);          

  Serial.println("Sistem Siap.");
}

/* ================== MAIN LOOP ================== */

void loop() {
  // Logic Loop
  if (isPlaying && wav) {
    if (wav->isRunning()) {
      if (!wav->loop()) {
        stopPlaying(); // Lagu habis
      }
    } else {
      stopPlaying(); // Error atau stop manual
    }
  } else {
    // Hanya cek MQTT jika sedang TIDAK memutar audio
    // Ini mencegah suara putus-putus karena proses network
    if (WiFi.status() == WL_CONNECTED) {
      ensureMQTT();
      mqtt.loop();
    }
  }
}