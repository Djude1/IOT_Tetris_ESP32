#define MQTT_MAX_PACKET_SIZE 512

#include <MD_MAX72xx.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>

#include "start.h"
#include "happy.h"
#include "waiting.h"
#include "sad.h"
#include "welcome.h"

#define SDA_PIN 21
#define SCL_PIN 22
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

enum AnimationState {
  ANIM_START,
  ANIM_PLAYING,
  ANIM_HAPPY,
  ANIM_WAITING,
  ANIM_SAD,
  ANIM_WELCOME
};

AnimationState currentAnimState = ANIM_START;
AnimationState targetAnimState = ANIM_START;
uint8_t currentFrame = 0;
unsigned long lastFrameTime = 0;
const AnimatedGIF* currentGIF = nullptr;
bool animationChanged = false;
bool playOnce = false;
bool animationFinished = false;
AnimationState returnState = ANIM_PLAYING;

const char* ssid = "REMOVED";
const char* password = "REMOVED";

const char* mqtt_server = "MQTTGO.io";
const int mqtt_port = 1883;
const char* mqtt_client_id = "MQTTGO-9345814340";
const char* mqtt_topic_score = "Tetris/Score";

WiFiClient espClient;
PubSubClient mqttClient(espClient);

#define BLE_SERVICE_UUID        "b1d2f000-7c1a-4b4a-9b2f-111111111111"
#define BLE_CHAR_CMD_UUID       "b1d2f001-7c1a-4b4a-9b2f-111111111111"
#define BLE_CHAR_NAME_UUID      "b1d2f002-7c1a-4b4a-9b2f-111111111111"
#define BLE_CHAR_STATUS_UUID    "b1d2f003-7c1a-4b4a-9b2f-111111111111"

BLEServer* pServer = nullptr;
BLECharacteristic* pCharCmd = nullptr;
BLECharacteristic* pCharName = nullptr;
BLECharacteristic* pCharStatus = nullptr;
bool bleConnected = false;

#define HARDWARE_TYPE MD_MAX72XX::FC16_HW
#define CS_PIN 5
#define NUM_MODULES 4
MD_MAX72XX mx = MD_MAX72XX(HARDWARE_TYPE, CS_PIN, NUM_MODULES);

bool gamePaused = false;
bool gameOver = false;
bool gameStarted = false;
int gameScore = 0;
String playerName = "Player";

unsigned long lastScoreUpdate = 0;
const unsigned long SCORE_UPDATE_INTERVAL = 1000;

const int SCREEN_W = 8;
const int SCREEN_H = SCREEN_W * NUM_MODULES;

uint8_t field[SCREEN_H];
unsigned long lastDrop = 0;
unsigned long dropInterval = 500;
const unsigned long refreshInterval = 33;
unsigned long lastRefresh = 0;

uint8_t prevBuf[NUM_MODULES][SCREEN_W];

String mqttCommand = "";
bool newCommand = false;

unsigned long lastWifiCheck = 0;
const unsigned long wifiCheckInterval = 30000;

struct Block {
  const int (*shape)[2];
  int len;
  int x, y;
  int rotation;
  char type;
} current;

const int I_SHAPE[2][4][2] = {
  { { 0, 0 }, { 0, 1 }, { 0, 2 }, { 0, 3 } },
  { { -1, 1 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }
};
const int O_SHAPE[1][4][2] = {
  { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } }
};
const int T_SHAPE[4][4][2] = {
  { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },
  { { 1, 0 }, { 1, 1 }, { 1, 2 }, { 0, 1 } },
  { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 1, 2 } },
  { { 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 1 } }
};
const int L_SHAPE[4][4][2] = {
  { { 0, 0 }, { 0, 1 }, { 0, 2 }, { 1, 2 } },
  { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 0, 1 } },
  { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 1, 2 } },
  { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }
};
const int J_SHAPE[4][4][2] = {
  { { 1, 0 }, { 1, 1 }, { 1, 2 }, { 0, 2 } },
  { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },
  { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 2 } },
  { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 } }
};
const int S_SHAPE[2][4][2] = {
  { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } },
  { { 1, 0 }, { 1, 1 }, { 2, 1 }, { 2, 2 } }
};
const int Z_SHAPE[2][4][2] = {
  { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } },
  { { 2, 0 }, { 1, 1 }, { 2, 1 }, { 1, 2 } }
};

static const uint8_t PAT_G[8] = { 0x3C, 0x42, 0x40, 0x4E, 0x42, 0x42, 0x3C, 0x00 };
static const uint8_t PAT_A[8] = { 0x18, 0x24, 0x42, 0x7E, 0x42, 0x42, 0x42, 0x00 };
static const uint8_t PAT_M[8] = { 0x42, 0x66, 0x5A, 0x5A, 0x42, 0x42, 0x42, 0x00 };
static const uint8_t PAT_E[8] = { 0x7E, 0x40, 0x5C, 0x40, 0x40, 0x40, 0x7E, 0x00 };
static const uint8_t PAT_O[8] = { 0x3C, 0x42, 0x42, 0x42, 0x42, 0x42, 0x3C, 0x00 };
static const uint8_t PAT_V[8] = { 0x42, 0x42, 0x42, 0x42, 0x42, 0x24, 0x18, 0x00 };
static const uint8_t PAT_R[8] = { 0x7C, 0x42, 0x42, 0x7C, 0x48, 0x44, 0x42, 0x00 };
static const uint8_t PAT_P[8] = { 0x7C, 0x42, 0x42, 0x7C, 0x40, 0x40, 0x40, 0x00 };

void printMemoryInfo() {
  Serial.println("[Memory] ========================================");
  Serial.print("[Memory] Free heap: ");
  Serial.print(ESP.getFreeHeap());
  Serial.println(" bytes");
  Serial.print("[Memory] Largest free block: ");
  Serial.print(ESP.getMaxAllocHeap());
  Serial.println(" bytes");
  Serial.print("[Memory] Min free heap: ");
  Serial.print(ESP.getMinFreeHeap());
  Serial.println(" bytes");
  Serial.println("[Memory] ========================================");
}

void bleSendStatus(const String& s) {
  if (!bleConnected || pCharStatus == nullptr) return;
  pCharStatus->setValue(s);
  pCharStatus->notify();
}

void sendScoreToBLE() {
  if (!bleConnected || pCharStatus == nullptr) return;

  String scoreMsg = "SCORE:" + String(gameScore);
  pCharStatus->setValue(scoreMsg);
  pCharStatus->notify();

  Serial.print("[BLE] 📊 已發送分數: ");
  Serial.println(gameScore);
}

class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    (void)pServer;
    bleConnected = true;
    bleSendStatus("BLE 已連線");
    Serial.println("[BLE] ✓ 裝置已連線");
  }
  void onDisconnect(BLEServer* pServer) override {
    bleConnected = false;
    Serial.println("[BLE] ✗ 裝置已斷線，重新開始廣播");
    pServer->startAdvertising();
  }
};

class CmdCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String v = pCharacteristic->getValue();
    if (v.length() == 0) return;

    String cmd = v;
    cmd.trim();
    cmd.toLowerCase();

    mqttCommand = cmd;
    newCommand = true;
  }
};

class NameCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String v = pCharacteristic->getValue();
    if (v.length() == 0) return;

    String name = v;
    name.trim();

    if (name.length() >= 1 && name.length() <= 60) {
      playerName = name;
      bleSendStatus("姓名已設定: " + playerName);
      Serial.print("[BLE] 姓名已更新: ");
      Serial.println(playerName);
    } else {
      bleSendStatus("錯誤: 姓名須為 1-20 字元");
    }
  }
};

void setAnimation(AnimationState newState, bool once = false, AnimationState nextState = ANIM_PLAYING) {
  if (targetAnimState != newState || playOnce != once) {
    targetAnimState = newState;
    animationChanged = true;
    playOnce = once;
    returnState = nextState;
    animationFinished = false;

    Serial.print("[OLED] 動畫切換請求: ");
    switch(newState) {
      case ANIM_START: Serial.print("START"); break;
      case ANIM_PLAYING: Serial.print("PLAYING (停止動畫)"); break;
      case ANIM_HAPPY: Serial.print("HAPPY"); break;
      case ANIM_WAITING: Serial.print("WAITING"); break;
      case ANIM_SAD: Serial.print("SAD"); break;
      case ANIM_WELCOME: Serial.print("WELCOME"); break;
    }
    if (once) Serial.println(" (單次播放)");
    else Serial.println(" (循環播放)");
  }
}

void initAnimation() {
  currentAnimState = targetAnimState;
  currentFrame = 0;
  lastFrameTime = millis();
  animationChanged = false;
  animationFinished = false;

  switch(currentAnimState) {
    case ANIM_START:
      currentGIF = &start_gif;
      Serial.println("[OLED] ✓ 載入 START 動畫");
      break;
    case ANIM_HAPPY:
      currentGIF = &happy_gif;
      Serial.println("[OLED] ✓ 載入 HAPPY 動畫");
      break;
    case ANIM_WAITING:
      currentGIF = &waiting_gif;
      Serial.println("[OLED] ✓ 載入 WAITING 動畫");
      break;
    case ANIM_SAD:
      currentGIF = &sad_gif;
      Serial.println("[OLED] ✓ 載入 SAD 動畫");
      break;
    case ANIM_WELCOME:
      currentGIF = &welcome_gif;
      Serial.println("[OLED] ✓ 載入 WELCOME 動畫");
      break;
    case ANIM_PLAYING:
      currentGIF = nullptr;
      display.clearDisplay();
      display.display();
      Serial.println("[OLED] ✓ 清空顯示（遊戲中）");
      break;
  }
}

void updateOLEDAnimation() {
  if (animationChanged) initAnimation();

  if (currentGIF == nullptr || currentAnimState == ANIM_PLAYING) return;

  if (playOnce && animationFinished) {
    Serial.println("[OLED] ✓ 單次動畫播放完成");
    setAnimation(returnState, false);
    return;
  }

  unsigned long now = millis();
  uint16_t frameDelay = currentGIF->delays[currentFrame];

  if (now - lastFrameTime >= frameDelay) {
    display.clearDisplay();

    for (uint16_t y = 0; y < currentGIF->height; y++) {
      for (uint16_t x = 0; x < currentGIF->width; x++) {
        uint16_t byteIndex = (y * currentGIF->width + x) / 8;
        uint8_t bitIndex = 7 - ((y * currentGIF->width + x) % 8);

        if (currentGIF->frames[currentFrame][byteIndex] & (1 << bitIndex)) {
          display.drawPixel(x, y, SSD1306_WHITE);
        }
      }
    }

    display.display();

    currentFrame++;
    if (currentFrame >= currentGIF->frame_count) {
      if (playOnce) {
        animationFinished = true;
        currentFrame = currentGIF->frame_count - 1;
      } else {
        currentFrame = 0;
      }
    }
    lastFrameTime = now;
  }
}

void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.println("========================================");
  Serial.print("[WiFi] 連接到 WiFi SSID: ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("[WiFi] ✓ WiFi 已連接成功！");
    Serial.print("[WiFi] IP 位址: ");
    Serial.println(WiFi.localIP());
    Serial.print("[WiFi] 訊號強度: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
    
    setAnimation(ANIM_WELCOME, true, ANIM_START);
  } else {
    Serial.println();
    Serial.println("[WiFi] ✗ WiFi 連接失敗！");
  }
  Serial.println("========================================");
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  (void)topic;
  (void)payload;
  (void)length;
}

void reconnectMQTT() {
  int attempts = 0;
  while (!mqttClient.connected() && attempts < 3) {
    Serial.println("[MQTT] ----------------------------------------");
    Serial.print("[MQTT] 嘗試連接 MQTT Broker (");
    Serial.print(attempts + 1);
    Serial.println("/3)...");

    if (mqttClient.connect(mqtt_client_id)) {
      Serial.println("[MQTT] ✓ MQTT 連接成功");
      Serial.println("[MQTT] ----------------------------------------");
      return;
    } else {
      int state = mqttClient.state();
      Serial.print("[MQTT] ✗ 連接失敗！錯誤碼: ");
      Serial.println(state);
      attempts++;
      if (attempts < 3) {
        Serial.println("[MQTT] 2 秒後重試...");
        delay(2000);
      }
    }
  }

  if (!mqttClient.connected()) {
    Serial.println("[MQTT] ✗ 無法連接 MQTT");
  }
  Serial.println("[MQTT] ----------------------------------------");
}

void checkWiFiConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    unsigned long now = millis();
    if (now - lastWifiCheck > wifiCheckInterval) {
      Serial.println("[WiFi] ⚠ 斷線，嘗試重連...");
      WiFi.reconnect();
      lastWifiCheck = now;
    }
  }
}

void publishScore() {
  if (!mqttClient.connected()) {
    Serial.println("[MQTT] ✗ 未連接，無法發送最終成績");
    bleSendStatus("MQTT 未連線，成績未上傳");
    return;
  }

  char scoreStr[150];
  sprintf(scoreStr, "{\"玩家\":\"%s\",\"分數\":%d,\"時間\":%lu}",
          playerName.c_str(), gameScore, millis()/1000);

  if (mqttClient.publish(mqtt_topic_score, scoreStr, true)) {
    Serial.println("[MQTT] ========================================");
    Serial.print("[MQTT] ✓ 最終成績已發送: ");
    Serial.println(scoreStr);
    Serial.println("[MQTT] ========================================");
    bleSendStatus(String("遊戲結束，已上傳分數: ") + gameScore);
  } else {
    Serial.println("[MQTT] ✗ 最終成績發送失敗！");
    bleSendStatus("成績上傳失敗");
  }
}

void clearAll() {
  mx.clear();
}

void showPauseScreen() {
  Serial.println("[Display] 顯示暫停畫面");
  clearAll();

  const uint8_t* pat = PAT_P;
  uint8_t rot[8] = {};

  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      if (pat[y] & (1 << x)) {
        int nx = 7 - y;
        int ny = x;
        rot[ny] |= (1 << nx);
      }
    }
  }

  for (int m = 1; m <= 2; m++) {
    for (int row = 0; row < 8; row++) {
      mx.setRow(m, row, rot[row]);
    }
  }

  for (int m = 0; m < NUM_MODULES; m++)
    for (int r = 0; r < SCREEN_W; r++)
      prevBuf[m][r] = 0;

  setAnimation(ANIM_WAITING, false);
}

const uint8_t* letterPattern(char c) {
  switch (c) {
    case 'G': return PAT_G;
    case 'A': return PAT_A;
    case 'M': return PAT_M;
    case 'E': return PAT_E;
    case 'O': return PAT_O;
    case 'V': return PAT_V;
    case 'R': return PAT_R;
    case 'P': return PAT_P;
    default: return PAT_E;
  }
}

void gameOverSequence() {
  Serial.println("");
  Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║         🎮 遊 戲 結 束 🎮            ║");
  Serial.println("╠════════════════════════════════════════╣");
  Serial.print("║  玩家: ");
  Serial.print(playerName);
  for (int i = playerName.length(); i < 32; i++) Serial.print(" ");
  Serial.println("║");
  Serial.print("║  最終分數: ");
  Serial.print(gameScore);
  for (int i = String(gameScore).length(); i < 26; i++) Serial.print(" ");
  Serial.println("║");
  Serial.println("╚════════════════════════════════════════╝");

  gameOver = true;
  gameStarted = false;

  setAnimation(ANIM_SAD, true, ANIM_START);
  bleSendStatus(String("遊戲結束，分數: ") + gameScore);
  publishScore();

  for (int i = 0; i < 3; i++) {
    clearAll();
    delay(500);
    for (int m = 0; m < NUM_MODULES; m++)
      for (int r = 0; r < SCREEN_W; r++)
        mx.setRow(m, r, 0xFF);
    delay(500);
  }

  const char* w1 = "GAME";
  for (int seg = 0; seg < 4; seg++) {
    const uint8_t* pat = letterPattern(w1[seg]);
    uint8_t rot[8] = {};
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 8; x++) {
        if (pat[y] & (1 << x)) {
          int nx = 7 - y;
          int ny = x;
          rot[ny] |= (1 << nx);
        }
      }
    }
    int module = NUM_MODULES - 1 - seg;
    for (int row = 0; row < 8; row++) {
      mx.setRow(module, row, rot[row]);
    }
  }
  delay(1000);

  const char* w2 = "OVER";
  for (int seg = 0; seg < 4; seg++) {
    const uint8_t* pat = letterPattern(w2[seg]);
    uint8_t rot[8] = {};
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 8; x++) {
        if (pat[y] & (1 << x)) {
          int nx = 7 - y;
          int ny = x;
          rot[ny] |= (1 << nx);
        }
      }
    }
    int module = NUM_MODULES - 1 - seg;
    for (int row = 0; row < 8; row++) {
      mx.setRow(module, row, rot[row]);
    }
  }
  delay(2000);

  Serial.println("[Game] 💡 透過 BLE 發送 'start' 或 'reset' 開始新遊戲");
}

void spawnBlock() {
  int r = random(7);
  int sx = SCREEN_W / 2 - 2;
  current.rotation = 0;

  char blockType = ' ';
  switch (r) {
    case 0:
      current = { I_SHAPE[0], 4, sx, 0, 0, 'I' };
      blockType = 'I';
      break;
    case 1:
      current = { O_SHAPE[0], 4, sx, 0, 0, 'O' };
      blockType = 'O';
      break;
    case 2:
      current = { T_SHAPE[0], 4, sx, 0, 0, 'T' };
      blockType = 'T';
      break;
    case 3:
      current = { L_SHAPE[0], 4, sx, 0, 0, 'L' };
      blockType = 'L';
      break;
    case 4:
      current = { J_SHAPE[0], 4, sx, 0, 0, 'J' };
      blockType = 'J';
      break;
    case 5:
      current = { S_SHAPE[0], 4, sx, 0, 0, 'S' };
      blockType = 'S';
      break;
    case 6:
      current = { Z_SHAPE[0], 4, sx, 0, 0, 'Z' };
      blockType = 'Z';
      break;
  }

  Serial.print("[Game] 🎲 新方塊: ");
  Serial.println(blockType);
}

void resetGame() {
  Serial.println("");
  Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║       🎮 遊 戲 重 新 開 始 🎮         ║");
  Serial.println("╠════════════════════════════════════════╣");
  Serial.print("║  玩家: ");
  Serial.print(playerName);
  for (int i = playerName.length(); i < 32; i++) Serial.print(" ");
  Serial.println("║");
  Serial.println("║  分數: 0                               ║");
  Serial.println("╚════════════════════════════════════════╝");

  memset(field, 0, sizeof(field));
  clearAll();
  for (int m = 0; m < NUM_MODULES; m++)
    for (int r = 0; r < SCREEN_W; r++)
      prevBuf[m][r] = 0;

  gameScore = 0;
  gamePaused = false;
  gameOver = false;
  gameStarted = true;
  lastScoreUpdate = millis();

  setAnimation(ANIM_PLAYING, false);

  spawnBlock();
  lastDrop = millis();
  lastRefresh = millis();

  sendScoreToBLE();
  bleSendStatus(playerName + " 開始新遊戲");
}

void writeBuffer() {
  uint8_t buf[NUM_MODULES][SCREEN_W] = {};

  for (int y = 0; y < SCREEN_H; y++) {
    uint8_t row = field[y];
    if (!row) continue;
    int mod = NUM_MODULES - 1 - (y / SCREEN_W);
    int bit = 1 << (7 - (y % SCREEN_W));
    for (int x = 0; x < SCREEN_W; x++) {
      if (row & (1 << x)) buf[mod][x] |= bit;
    }
  }

  for (int i = 0; i < current.len; i++) {
    int xx = current.x + current.shape[i][0];
    int yy = current.y + current.shape[i][1];
    if (xx < 0 || xx >= SCREEN_W || yy < 0 || yy >= SCREEN_H) continue;
    int mod = NUM_MODULES - 1 - (yy / SCREEN_W);
    int bit = 1 << (7 - (yy % SCREEN_W));
    buf[mod][xx] |= bit;
  }

  for (int m = 0; m < NUM_MODULES; m++) {
    for (int r = 0; r < SCREEN_W; r++) {
      if (buf[m][r] != prevBuf[m][r]) {
        mx.setRow(m, r, buf[m][r]);
        prevBuf[m][r] = buf[m][r];
      }
    }
  }
}

bool checkCollision(int nx, int ny) {
  for (int i = 0; i < current.len; i++) {
    int xx = nx + current.shape[i][0];
    int yy = ny + current.shape[i][1];
    if (xx < 0 || xx >= SCREEN_W || yy >= SCREEN_H) return true;
    if (yy >= 0 && (field[yy] & (1 << xx))) return true;
  }
  return false;
}

void placeBlock() {
  for (int i = 0; i < current.len; i++) {
    int xx = current.x + current.shape[i][0];
    int yy = current.y + current.shape[i][1];
    if (yy >= 0 && yy < SCREEN_H) field[yy] |= (1 << xx);
  }

  int linesCleared = 0;
  for (int y = 0; y < SCREEN_H; y++) {
    if (field[y] == 0xFF) {
      linesCleared++;
      for (int j = y; j > 0; j--) field[j] = field[j - 1];
      field[0] = 0;
    }
  }

  if (linesCleared > 0) {
    gameScore += linesCleared * 100;
    Serial.print("[Game] 🎉 消除 ");
    Serial.print(linesCleared);
    Serial.print(" 行！目前分數: ");
    Serial.println(gameScore);

    sendScoreToBLE();
    setAnimation(ANIM_HAPPY, true, ANIM_PLAYING);
  }
}

void rotateBlock() {
  int limit = (current.type == 'I' || current.type == 'S' || current.type == 'Z') ? 2
              : (current.type == 'O' ? 1 : 4);

  int nr = (current.rotation + 1) % limit;
  const int(*ns)[2] = nullptr;

  if (current.type == 'I') ns = I_SHAPE[nr];
  else if (current.type == 'O') ns = O_SHAPE[0];
  else if (current.type == 'T') ns = T_SHAPE[nr];
  else if (current.type == 'L') ns = L_SHAPE[nr];
  else if (current.type == 'J') ns = J_SHAPE[nr];
  else if (current.type == 'S') ns = S_SHAPE[nr];
  else if (current.type == 'Z') ns = Z_SHAPE[nr];

  Block bak = current;
  current.shape = ns;
  current.rotation = nr;

  if (checkCollision(current.x, current.y)) {
    current = bak;
    Serial.println("[Game] ↻ 旋轉失敗（碰撞）");
  } else {
    Serial.println("[Game] ↻ 方塊旋轉");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n\n");
  Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║   ESP32 俄羅斯方塊 (ESP32核心BLE版)   ║");
  Serial.println("║   - BLE 控制/姓名/即時分數           ║");
  Serial.println("║   - MQTT 只上傳 Tetris/Score         ║");
  Serial.println("║   - OLED 動畫（已移除 OLED2）        ║");
  Serial.println("╚════════════════════════════════════════╝");

  printMemoryInfo();

  randomSeed(analogRead(0));

  Wire.begin(SDA_PIN, SCL_PIN);
  Serial.print("[I2C] 初始化 I2C (SDA:");
  Serial.print(SDA_PIN);
  Serial.print(", SCL:");
  Serial.print(SCL_PIN);
  Serial.println(")");

  Serial.println("[OLED] 初始化 OLED1（動畫）...");
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("[OLED] ✗ OLED1 初始化失敗！");
  } else {
    Serial.println("[OLED] ✓ OLED1 初始化成功 (0x3C)");
    display.clearDisplay();
    display.display();
  }

  Serial.println("[Display] 初始化 LED 矩陣...");
  mx.begin();
  mx.control(MD_MAX72XX::INTENSITY, MAX_INTENSITY / 2);
  mx.clear();
  Serial.println("[Display] ✓ MAX7219 初始化成功");

  for (int m = 0; m < NUM_MODULES; m++) {
    for (int r = 0; r < SCREEN_W; r++)
      prevBuf[m][r] = 0;
  }

  Serial.println("[BLE] 初始化 BLE (ESP32 Core)...");
  BLEDevice::init("Tetris-ESP32");
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  BLEService* pService = pServer->createService(BLE_SERVICE_UUID);

  pCharCmd = pService->createCharacteristic(
    BLE_CHAR_CMD_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );
  pCharCmd->setCallbacks(new CmdCallbacks());

  pCharName = pService->createCharacteristic(
    BLE_CHAR_NAME_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );
  pCharName->setCallbacks(new NameCallbacks());

  pCharStatus = pService->createCharacteristic(
    BLE_CHAR_STATUS_UUID,
    BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ
  );
  pCharStatus->addDescriptor(new BLE2902());

  pService->start();
  BLEDevice::startAdvertising();
  Serial.println("[BLE] ✓ BLE 已啟動（Tetris-ESP32）");
  Serial.println("[BLE] ✓ Service UUID: " BLE_SERVICE_UUID);

  setup_wifi();

  Serial.println("[MQTT] 初始化 MQTT...");
  mqttClient.setBufferSize(512);
  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setKeepAlive(60);
  mqttClient.setSocketTimeout(15);

  if (WiFi.status() == WL_CONNECTED) {
    reconnectMQTT();
  }

  printMemoryInfo();

  Serial.println("[System] ✓ 初始化完成！");
  Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║  BLE 指令列表:                        ║");
  Serial.println("║  - start/reset: 開始新遊戲            ║");
  Serial.println("║  - left/right: 左右移動               ║");
  Serial.println("║  - down: 向下移動                     ║");
  Serial.println("║  - rotate: 旋轉方塊                   ║");
  Serial.println("║  - superdown: 快速下降                ║");
  Serial.println("║  - pause: 暫停/繼續                   ║");
  Serial.println("║                                        ║");
  Serial.println("║  即時分數透過 BLE 傳送給 APP！        ║");
  Serial.println("╚════════════════════════════════════════╝");
}

void loop() {
  updateOLEDAnimation();

  unsigned long now = millis();
  if (gameStarted && !gamePaused && !gameOver) {
    if (now - lastScoreUpdate >= SCORE_UPDATE_INTERVAL) {
      lastScoreUpdate = now;
      sendScoreToBLE();
    }
  }

  checkWiFiConnection();

  if (WiFi.status() == WL_CONNECTED) {
    if (!mqttClient.connected()) {
      static unsigned long lastReconnectAttempt = 0;
      if (now - lastReconnectAttempt > 10000) {
        lastReconnectAttempt = now;
        Serial.println("[MQTT] ⚠ 連線中斷，嘗試重新連接...");
        reconnectMQTT();
      }
    } else {
      mqttClient.loop();
    }
  }

  if (newCommand) {
    newCommand = false;
    mqttCommand.trim();
    mqttCommand.toLowerCase();

    Serial.print("[CTRL] 🎯 執行指令: ");
    Serial.println(mqttCommand);

    if (mqttCommand == "reset" || mqttCommand == "start") {
      Serial.println("[Game] 🔄 收到 reset/start 指令");
      resetGame();
      return;
    }
    else if (mqttCommand == "pause") {
      if (!gameOver && gameStarted) {
        gamePaused = !gamePaused;
        if (gamePaused) {
          Serial.println("[Game] ⏸ 遊戲已暫停");
          showPauseScreen();
          bleSendStatus("遊戲已暫停");
        } else {
          Serial.println("[Game] ▶ 遊戲繼續");
          clearAll();
          for (int m = 0; m < NUM_MODULES; m++)
            for (int r = 0; r < SCREEN_W; r++)
              prevBuf[m][r] = 0;
          writeBuffer();
          setAnimation(ANIM_PLAYING, false);
          bleSendStatus("遊戲繼續");
        }
      }
      return;
    }
    else if (!gamePaused && !gameOver && gameStarted) {
      if (mqttCommand == "left") {
        if (!checkCollision(current.x - 1, current.y)) {
          current.x--;
          Serial.println("[Input] ← 向左移動");
        }
      }
      else if (mqttCommand == "right") {
        if (!checkCollision(current.x + 1, current.y)) {
          current.x++;
          Serial.println("[Input] → 向右移動");
        }
      }
      else if (mqttCommand == "down") {
        if (!checkCollision(current.x, current.y + 1)) {
          current.y++;
          Serial.println("[Input] ↓ 向下移動");
        }
      }
      else if (mqttCommand == "rotate") {
        rotateBlock();
      }
      else if (mqttCommand == "superdown") {
        Serial.println("[Input] ⚡ SUPERDOWN 啟動！");
        int steps = 0;
        while (!checkCollision(current.x, current.y + 1)) {
          current.y++;
          steps++;
          writeBuffer();
          delay(30);
        }
        Serial.print("[Input] ⚡ SuperDown 完成！下降了 ");
        Serial.print(steps);
        Serial.println(" 格");
        lastDrop = millis();
        bleSendStatus(String("SuperDown 下降 ") + steps + " 格");
      }
      else {
        Serial.print("[Input] ⚠ 未知指令: ");
        Serial.println(mqttCommand);
        bleSendStatus("未知指令: " + mqttCommand);
      }
    }
  }

  if (gameOver || gamePaused || !gameStarted) {
    return;
  }

  if (now - lastDrop > dropInterval) {
    lastDrop = now;
    if (!checkCollision(current.x, current.y + 1)) {
      current.y++;
    } else {
      bool hitTop = false;
      for (int i = 0; i < current.len; i++) {
        if (current.y + current.shape[i][1] == 0) {
          hitTop = true;
          break;
        }
      }
      if (hitTop) {
        gameOverSequence();
        return;
      } else {
        placeBlock();
        spawnBlock();
      }
    }
  }

  if (now - lastRefresh >= refreshInterval) {
    writeBuffer();
    lastRefresh = now;
  }
}
