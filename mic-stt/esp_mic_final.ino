#include <WiFi.h>
#include <ArduinoWebsockets.h>
#include <driver/i2s.h>
#include <PubSubClient.h>

const char* ssid = "Winresidence 4A";
const char* password = "6718september8";

const char* websocket_server_host = "192.168.18.102"; 
const int websocket_server_port = 8000;

const char* mqtt_server = "192.168.18.150";
const int mqtt_port = 1883;
const char* mqtt_topic_pub = "atm/text/output";

#define I2S_WS 25
#define I2S_SCK 33
#define I2S_SD 32
#define I2S_PORT I2S_NUM_0
#define SAMPLE_RATE 16000  
#define BUFFER_LEN 512     

using namespace websockets;
WebsocketsClient wsClient;
WiFiClient espClient; 
PubSubClient mqttClient(espClient);

void setupI2S() {
  i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = BUFFER_LEN,
    .use_apll = false
  };

  i2s_pin_config_t pin_config = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT, &pin_config);
}

void reconnectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Attempting MQTT connection...");
    if (mqttClient.connect("ESP32_Client", "root", "qwer")) { // Use a unique ID
      Serial.println("connected");
    } else {
      Serial.print("failed, rc=");
      Serial.print(mqttClient.state());
      Serial.println(" try again in 5 seconds");
      delay(5000);
    }
  }
}

void onMessageCallback(WebsocketsMessage message) {
  String textData = message.data();
  
  Serial.println("\n-----------------------------");
  Serial.print("Terima dari WebSocket: ");
  Serial.println(textData);
  
  // Publish to MQTT Broker
  if (mqttClient.connected()) {
    if (mqttClient.publish(mqtt_topic_pub, textData.c_str())) {
      Serial.println("Berhasil dikirim ke MQTT!");
    } else {
      Serial.println("Gagal kirim ke MQTT.");
    }
  } else {
    Serial.println("MQTT tidak terkoneksi, gagal publish.");
  }
  Serial.println("-----------------------------");
}

void setup() {
  Serial.begin(115200);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected!");

  mqttClient.setServer(mqtt_server, mqtt_port);

  wsClient.onMessage(onMessageCallback);
  bool connected = wsClient.connect(websocket_server_host, websocket_server_port, "/stream-audio");

  if (connected) {
    Serial.println("Terhubung ke Server WebSocket Python!");
  } else {
    Serial.println("Gagal terhubung ke WebSocket Server!");
  }

  setupI2S();
}

void loop() {
  wsClient.poll();

  if (wsClient.available()) {
    if (!mqttClient.connected()) {
    reconnectMQTT();
    }
    Serial.println("\n=== Mulai Merekam (5 Detik) ===");
    
    unsigned long start_time = millis();
    
    while (millis() - start_time < 5000) { 
      wsClient.poll(); 
      int32_t raw_buffer[BUFFER_LEN];
      size_t bytes_read;
      
      i2s_read(I2S_PORT, &raw_buffer, sizeof(raw_buffer), &bytes_read, portMAX_DELAY);
      
      if (bytes_read > 0) {
        int16_t samples_16bit[BUFFER_LEN];
        int samples_count = bytes_read / 4;
        for (int i = 0; i < samples_count; i++) {
          samples_16bit[i] = (int16_t)(raw_buffer[i] >> 16);
        }
        wsClient.sendBinary((const char*)samples_16bit, samples_count * sizeof(int16_t));
      }
    }

    Serial.println("Selesai Rekam. Mengirim EOS...");
    wsClient.send("EOS");

    Serial.println("Menunggu transkripsi dari server...");
    unsigned long wait_start = millis();
    while (millis() - wait_start < 5000) {
      wsClient.poll();
      mqttClient.loop();
      delay(10);
    }

    Serial.println("Cooldown... Siap merekam lagi dalam 3 detik.");
    delay(500);
    
  } else {
    Serial.println("WebSocket putus, reconnecting...");
    wsClient.connect(websocket_server_host, websocket_server_port, "/stream-audio");
    delay(2000);
  }
}