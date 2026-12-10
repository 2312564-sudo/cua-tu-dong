#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <esp_camera.h>
#include <esp_http_server.h>
#include <LittleFS.h>
#include "face_page.h"
#include "main_page.h"
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "secrets.h"

// =====================================================================
// Cua thong minh: servo 360 do, dieu khien bang 3 duong doc lap:
//   1. Nut nhan GPIO1 (luon chay, khong can mang)
//   2. WiFi: trang web tren ESP32
//        - Diem phat rieng "CuaThongMinh" (luon bat) -> http://192.168.4.1
//        - Neu da luu WiFi nha: http://cuathongminh.local hoac IP in tren Serial
//        - Mat WiFi nha: tu ket noi lai moi 10 giay, diem phat rieng van chay
//   3. Bluetooth BLE "CuaThongMinh-BLE": lenh "OPEN", "CLOSE", "TOGGLE",
//        "WIFI:ten|matkhau" (luu WiFi nha qua Bluetooth), "STATUS",
//        "WIFIRESET" (quen WiFi nha, chi dung diem phat CuaThongMinh)
//   Reset WiFi: web POST /wifi/reset, BLE "WIFIRESET", MQTT "WIFIRESET".
//        ESP32 xoa WiFi nha da luu, ngat khoi WiFi nha; diem phat CuaThongMinh va Bluetooth van chay.
// =====================================================================

// ----- Chan -----
constexpr int SERVO_PIN = 21;
constexpr int SERVO_PIN2 = 47;   // xuat them o 47 phong khi day vang cam lech 1 lo
constexpr int BUTTON_PIN = 1;

// ----- Servo 360: chinh 3 so nay tren servo that -----
// Servo 360 do KHONG biet goc hien tai. ESP32 dieu khien kieu "xoay n do":
// quay theo mot chieu trong mot khoang thoi gian roi dung.
constexpr int OPEN_PULSE_US = 1800;          // chieu mo cua (doi voi CLOSE neu quay sai chieu)
constexpr int CLOSE_PULSE_US = 1200;         // chieu dong cua
constexpr unsigned long OPEN_MS = 300;       // thoi gian quay mo (~90 do)
constexpr unsigned long CLOSE_MS = 300;      // thoi gian quay dong; chinh rieng vi 2 chieu quay khac toc do
constexpr unsigned long MOVE_MS = OPEN_MS;   // giu ten cu cho cac cho khac

// Cong tac hanh trinh o vi tri DONG (tuy chon). Noi 1 chan vao GPIO2, chan kia vao GND.
// Co cong tac: moi lan dong va moi lan cap dien, servo quay chieu dong den khi cham cong tac roi dung
// -> luon ve dung goc dong, mo tu goc dong nen goc mo cung dung, khong lech dan.
constexpr bool USE_HOME_SWITCH = false;      // doi thanh true sau khi lap cong tac
constexpr int HOME_PIN = 2;
constexpr unsigned long HOME_TIMEOUT_MS = 2500;  // quay dong qua lau ma chua cham cong tac thi dung (an toan)
constexpr unsigned long NUDGE_MS = 40;           // nhich tay ~10 do de chinh goc

// ----- Quet mat -----
const char* ADMIN_PIN = "1234";            // PIN de dang ky/xoa guong mat, nen doi
constexpr unsigned long FACE_HOLD_MS = 10000; // mo cua bang mat: 10 giay khong thay mat dung thi tu dong lai
const char* FACES2_FILE = "/faces2.txt";     // mat nhan dien tren app Flutter: ten<TAB>cac so cach nhau dau phay
const char* FACES_FILE = "/faces.txt";       // moi dong: ten<TAB>128 so cach nhau dau phay

// Chan camera cua board ESP32-S3 WROOM CAM (giong Freenove / ESP32-S3-EYE)
#define CAM_PWDN  -1
#define CAM_RESET -1
#define CAM_XCLK  15
#define CAM_SIOD  4
#define CAM_SIOC  5
#define CAM_Y9    16
#define CAM_Y8    17
#define CAM_Y7    18
#define CAM_Y6    12
#define CAM_Y5    10
#define CAM_Y4    8
#define CAM_Y3    9
#define CAM_Y2    11
#define CAM_VSYNC 6
#define CAM_HREF  7
#define CAM_PCLK  13

// ----- Mang -----
const char* AP_SSID = "CuaThongMinh";
const char* AP_PASS = "12345678";       // toi thieu 8 ky tu
const char* HOSTNAME = "cuathongminh";
const char* BLE_NAME = "CuaThongMinh-BLE";
constexpr unsigned long WIFI_RETRY_MS = 10000;

#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define CMD_UUID     "6e400002-b5a3-f393-e0a9-e50e24dcca9e"  // dien thoai ghi lenh
#define STATE_UUID   "6e400003-b5a3-f393-e0a9-e50e24dcca9e"  // ESP32 bao trang thai
#define SCAN_UUID    "6e400004-b5a3-f393-e0a9-e50e24dcca9e"  // ket qua quet WiFi (ten<TAB>song<TAB>khoa, moi dong 1 mang)

constexpr int PWM_CHANNEL = 0;
constexpr int PWM_FREQ = 50;
constexpr int PWM_BITS = 14;
constexpr int PERIOD_US = 1000000 / PWM_FREQ;

WebServer server(80);
Preferences prefs;
BLECharacteristic* stateChar = nullptr;

bool doorOpen = false;
bool moving = false;
unsigned long moveStartedAt = 0;
int lastReading = HIGH;
unsigned long lastToggleAt = 0;

String staSsid, staPass;
bool staWasConnected = false;
bool wifiAuto = true;                   // false: nguoi dung da bam "Dung thu ket noi" -> khong tu thu noi WiFi nha nua (van giu WiFi da luu)
unsigned long lastWifiTry = 0;
bool bleConnected = false;
bool cameraOk = false;                  // camera co tren board (kiem tra luc khoi dong)
bool cameraOn = false;                  // camera dang chay
volatile unsigned long lastCaptureAt = 0;
SemaphoreHandle_t camLock = nullptr;   // khoa: chi 1 noi dung camera mot luc (task anh va vong lap chinh)
constexpr unsigned long CAMERA_IDLE_MS = 30000;  // khong ai xem 20 giay thi tat camera cho do nong
bool fsOk = false;
unsigned long autoCloseAt = 0;          // >0: thoi diem tu dong dong cua sau khi mo bang mat
volatile int pendingCmd = 0;            // lenh tu BLE: 1 mo, 2 dong, 3 dao
String pendingWifi;                     // "ten|matkhau" tu BLE

// ---------------- Servo ----------------
void writeDuty(uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(SERVO_PIN, duty);
  ledcWrite(SERVO_PIN2, duty);
#else
  ledcWrite(PWM_CHANNEL, duty);
#endif
}

void servoPulse(int us) { writeDuty((uint32_t)us * ((1UL << PWM_BITS) - 1) / PERIOD_US); }

String statusText() {
  String s = moving ? (doorOpen ? "DANG MO" : "DANG DONG") : (doorOpen ? "MO" : "DONG");
  return s;
}

// Gia tri BLE gui dien thoai: "TRANGTHAI;WIFI=ip" hoac "TRANGTHAI;WIFI=NONE" / "WIFI=WAIT"
String bleStatus() {
  String w;
  if (WiFi.status() == WL_CONNECTED) w = WiFi.localIP().toString();
  else if (staSsid.isEmpty()) w = "NONE";
  else if (!wifiAuto) w = "STOP";    // da dung thu ket noi
  else w = "WAIT";
  return statusText() + ";WIFI=" + w + ";SSID=" + staSsid;   // SSID: WiFi nha dang luu/dang noi
}

void mqttPublishState();   // dieu khien tu xa qua Internet (dinh nghia ben duoi)
bool mqttSendStr(const char* topic, const String& s, bool retain);
extern bool scanForMqtt;
extern const char* TOPIC_SCAN;

void notifyState() {
  mqttPublishState();
  if (stateChar) {
    String s = bleStatus();
    stateChar->setValue(s.c_str());
    if (bleConnected) stateChar->notify();
  }
}

// Tra ve false neu servo dang quay hoac cua da o trang thai do
unsigned long moveDuration = 0;   // thoi gian quay cua lan nay
bool homing = false;              // dang quay ve cong tac dong

bool setDoor(bool open, const char* from) {
  if (moving || open == doorOpen) return false;
  if (strcmp(from, "MAT") != 0) autoCloseAt = 0;
  doorOpen = open;
  servoPulse(open ? OPEN_PULSE_US : CLOSE_PULSE_US);
  moving = true;
  moveStartedAt = millis();
  homing = !open && USE_HOME_SWITCH;
  moveDuration = open ? OPEN_MS : (homing ? HOME_TIMEOUT_MS : CLOSE_MS);
  Serial.printf("[%s] Cua %s\n", from, open ? "MO" : "DONG");
  notifyState();
  return true;
}

void servoStop() {
  writeDuty(0);
  moving = false;
  homing = false;
  notifyState();
}

// Nhich servo mot chut de chinh goc bang tay (khong doi trang thai mo/dong)
bool nudge(bool towardOpen) {
  if (moving) return false;
  servoPulse(towardOpen ? OPEN_PULSE_US : CLOSE_PULSE_US);
  moving = true; homing = false;
  moveStartedAt = millis();
  moveDuration = NUDGE_MS;
  Serial.printf("Nhich servo ve phia %s\n", towardOpen ? "MO" : "DONG");
  return true;
}

// Cap dien: neu co cong tac thi quay ve vi tri dong chinh xac
void homeOnBoot() {
  if (!USE_HOME_SWITCH) { Serial.println("Chua lap cong tac hanh trinh: coi vi tri hien tai la DONG"); return; }
  if (digitalRead(HOME_PIN) == LOW) { Serial.println("Cua da o vi tri DONG (cham cong tac)"); return; }
  Serial.println("Dang dua cua ve vi tri DONG...");
  doorOpen = true;            // de setDoor(false) chay
  setDoor(false, "KHOI DONG");
}

// ---------------- WiFi ----------------
void startSta() {
  if (staSsid.isEmpty() || !wifiAuto) return;
  Serial.printf("WiFi: dang ket noi \"%s\"...\n", staSsid.c_str());
  WiFi.begin(staSsid.c_str(), staPass.c_str());
  lastWifiTry = millis();
}

void saveWifi(const String& ssid, const String& pass) {
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  staSsid = ssid;
  staPass = pass;
  wifiAuto = true;                 // luu WiFi moi thi tu thu noi lai
  prefs.putBool("wauto", true);
  WiFi.setAutoReconnect(true);
  WiFi.disconnect();
  startSta();
}

// Dung tu dong thu ket noi WiFi nha (giu nguyen WiFi da luu). Chi dung khi chua noi duoc.
bool wifiStop() {
  if (WiFi.status() == WL_CONNECTED) return false;
  wifiAuto = false;
  prefs.putBool("wauto", false);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, false);   // dung thu noi, khong tat diem phat CuaThongMinh
  Serial.println("WiFi: da DUNG tu dong thu ket noi WiFi nha (van giu WiFi da luu)");
  return true;
}

// Thu ket noi lai WiFi nha da luu
void wifiGo() {
  wifiAuto = true;
  prefs.putBool("wauto", true);
  WiFi.setAutoReconnect(true);
  Serial.println("WiFi: thu ket noi lai WiFi nha");
  startSta();
}

// Reset WiFi: hen gio quen WiFi nha (tre mot chut de kip tra loi web / MQTT truoc khi ngat mang)
unsigned long wifiResetAt = 0;    // >0: thoi diem se quen WiFi nha
void scheduleWifiReset(unsigned long delayMs) {
  wifiResetAt = millis() + delayMs;
  if (wifiResetAt == 0) wifiResetAt = 1;
}

// ---------------- Quet WiFi xung quanh (chi thay mang 2.4 GHz vi ESP32-S3 chi co 2.4 GHz) ----------------
BLECharacteristic* scanChar = nullptr;
bool scanning = false;
volatile bool pendingScan = false;
String scanJson = "[]";       // cho trang web
String scanText = "";         // cho Bluetooth
bool scanMqttReady = false;   // co ket qua quet dang cho gui len trang tong (MQTT)
bool scanMqttErr = false;     // lan quet do bi loi
unsigned long scanMqttAt = 0;

String jsonEsc(const String& in) {
  String o;
  for (unsigned i = 0; i < in.length(); i++) { char ch = in[i]; if (ch == '"' || ch == '\\') o += '\\'; if ((uint8_t)ch >= 32) o += ch; }
  return o;
}

void startScan() {
  if (scanning) return;
  scanning = true;
  WiFi.scanDelete();
  WiFi.scanNetworks(true, false);   // quet ngam, khong chan chuong trinh
  Serial.println("Dang quet WiFi xung quanh...");
}

void handleScan() {
  if (pendingScan) { pendingScan = false; startScan(); }
  if (!scanning) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  scanning = false;
  if (n < 0) {
    Serial.println("Quet WiFi loi");
    if (scanForMqtt) { scanForMqtt = false; scanMqttReady = true; scanMqttErr = true; scanMqttAt = millis(); }  // van bao trang tong
    return;
  }
  // Sap xep theo do manh song, bo ten trung, lay toi da 12 mang
  int idx[40]; int m = 0;
  for (int i = 0; i < n && m < 40; i++) {
    if (WiFi.SSID(i).isEmpty() || WiFi.SSID(i) == AP_SSID) continue;
    bool dup = false;
    for (int k = 0; k < m; k++) if (WiFi.SSID(idx[k]) == WiFi.SSID(i)) { dup = true; if (WiFi.RSSI(i) > WiFi.RSSI(idx[k])) idx[k] = i; break; }
    if (!dup) idx[m++] = i;
  }
  for (int a = 0; a < m; a++) for (int b = a + 1; b < m; b++) if (WiFi.RSSI(idx[b]) > WiFi.RSSI(idx[a])) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }
  if (m > 12) m = 12;
  scanJson = "["; scanText = "";
  for (int k = 0; k < m; k++) {
    int i = idx[k];
    bool lock = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    if (k) scanJson += ",";
    scanJson += "{\"s\":\"" + jsonEsc(WiFi.SSID(i)) + "\",\"r\":" + String(WiFi.RSSI(i)) + ",\"k\":" + (lock ? "true" : "false") + "}";
    String line = WiFi.SSID(i) + "\t" + String(WiFi.RSSI(i)) + "\t" + (lock ? "1" : "0") + "\n";
    if (scanText.length() + line.length() < 500) scanText += line;
  }
  scanJson += "]";
  WiFi.scanDelete();
  Serial.printf("Quet xong: %d mang WiFi\n", m);
  // Khong gui MQTT ngay luc nay (ket noi MQTT co the vua bi gian doan khi quet): de handleMqtt gui sau
  if (scanForMqtt) { scanForMqtt = false; scanMqttReady = true; scanMqttErr = false; scanMqttAt = millis(); }
  if (scanChar) {
    scanChar->setValue(scanText.c_str());
    if (bleConnected) scanChar->notify();
  }
}

// ---------------- Dieu khien tu xa qua Internet: MQTT EMQX Cloud ----------------
// Trang tong tren Vercel noi toi EMQX. ESP32 cung noi toi EMQX. Khong can chung WiFi.
// Kenh (topic):
//   cuathongminh/cmd    trang -> ESP32: OPEN, CLOSE, TOGGLE, SCAN, WIFI:ten|mk, CAM (xin anh), FACES,
//                       FACEADD:pin|ten|so,so,..., FACEDEL:pin|ten, UNLOCK:ten, SEEN,
//                       WIFIRESET (quen WiFi nha: ESP32 se roi Internet)
//   cuathongminh/state  ESP32 -> trang: trang thai (JSON, giu lai tren may chu)
//   cuathongminh/frame  ESP32 -> trang: anh JPEG 320x240, 1 anh/giay, chi khi trang dang xin
//   cuathongminh/faces  ESP32 -> trang: danh sach mat da dang ky (giu lai tren may chu)
//   cuathongminh/scan   ESP32 -> trang: danh sach WiFi quet duoc
//   cuathongminh/reply  ESP32 -> trang: ket qua lenh (vd sai PIN, da luu)
const char* TOPIC_CMD = "cuathongminh/cmd";
const char* TOPIC_STATE = "cuathongminh/state";
const char* TOPIC_FRAME = "cuathongminh/frame";
const char* TOPIC_FACES = "cuathongminh/faces";
const char* TOPIC_FACES2 = "cuathongminh/faces2";   // ESP32 -> app: du lieu mat cua app
const char* TOPIC_SCAN = "cuathongminh/scan";
const char* TOPIC_REPLY = "cuathongminh/reply";
constexpr unsigned long REMOTE_CAM_MS = 15000;   // trang khong xin anh 15 giay thi ngung gui (tiet kiem du lieu)
constexpr unsigned long REMOTE_FRAME_MS = 1000;  // 1 anh moi giay

WiFiClientSecure mqttNet;
PubSubClient mqtt(mqttNet);
unsigned long lastMqttTry = 0, lastMqttState = 0, remoteCamUntil = 0, lastRemoteFrame = 0;
String mqttInbox;              // lenh nhan duoc, xu ly ngoai callback (callback khong duoc publish)
bool scanForMqtt = false;      // ket qua quet WiFi gui ve trang tong

// Khai bao truoc: cac ham nay nam o phan camera / danh sach mat ben duoi
bool setupCamera();
String facesJson();
String readFaces();
void writeFaces(const String& s);
String removeFace(const String& all, const String& name);
String readFaces2();
void writeFaces2(const String& s);
String faces2Json();

String stateJson(bool online) {
  bool sta = WiFi.status() == WL_CONNECTED;
  return String("{\"online\":") + (online ? "true" : "false") + ",\"door\":\"" + statusText() +
         "\",\"ssid\":\"" + jsonEsc(staSsid) + "\",\"ip\":\"" + (sta && online ? WiFi.localIP().toString() : "") +
         "\",\"cam\":" + (cameraOk ? "true" : "false") + "}";
}

// Gui chuoi dai theo kieu "phat tung doan" de khong bi gioi han bo dem cua PubSubClient
bool mqttSend(const char* topic, const uint8_t* data, size_t len, bool retain) {
  if (!mqtt.connected()) return false;
  if (!mqtt.beginPublish(topic, len, retain)) return false;
  size_t done = 0;
  while (done < len) {
    size_t n = mqtt.write(data + done, min((size_t)1024, len - done));
    if (n == 0) break;
    done += n;
  }
  return mqtt.endPublish() && done == len;
}
bool mqttSendStr(const char* topic, const String& s, bool retain) {
  return mqttSend(topic, (const uint8_t*)s.c_str(), s.length(), retain);
}

void mqttPublishState() {
  if (!mqtt.connected()) return;
  mqttSendStr(TOPIC_STATE, stateJson(true), true);
  lastMqttState = millis();
}
void mqttPublishFaces() {
  mqttSendStr(TOPIC_FACES, facesJson(), true);
  mqttSendStr(TOPIC_FACES2, faces2Json(), true);
}
void mqttReply(const String& s) { mqttSendStr(TOPIC_REPLY, s, false); }

void mqttOnMessage(char* topic, byte* payload, unsigned int len) {
  if (mqttInbox.length()) return;   // lenh truoc chua xu ly xong: bo qua
  mqttInbox.reserve(len + 1);
  for (unsigned i = 0; i < len; i++) mqttInbox += (char)payload[i];
}

void faceUnlock(const String& who, const char* from) {
  if (moving) return;
  if (!doorOpen) setDoor(true, "MAT");
  autoCloseAt = millis() + OPEN_MS + FACE_HOLD_MS;
  Serial.printf("Mo cua bang guong mat (%s): %s\n", from, who.c_str());
}

void handleMqttCommand(String v) {
  v.trim();
  if (v.equalsIgnoreCase("OPEN")) setDoor(true, "TU XA");
  else if (v.equalsIgnoreCase("CLOSE")) setDoor(false, "TU XA");
  else if (v.equalsIgnoreCase("TOGGLE")) setDoor(!doorOpen, "TU XA");
  else if (v.equalsIgnoreCase("CAM")) remoteCamUntil = millis() + REMOTE_CAM_MS;
  else if (v.equalsIgnoreCase("FACES")) mqttPublishFaces();
  else if (v.equalsIgnoreCase("FLIP")) {      // xoay anh camera 180 do, luu lai
    bool f = !prefs.getBool("flip", false);
    prefs.putBool("flip", f);
    if (cameraOn) { sensor_t* sn = esp_camera_sensor_get(); if (sn) { sn->set_vflip(sn, f); sn->set_hmirror(sn, f); } }
    mqttReply(String("{\"ok\":true,\"msg\":\"Da xoay anh camera ") + (f ? "180 do" : "ve binh thuong") + "\"}");
  }
  else if (v.equalsIgnoreCase("SCAN")) { scanForMqtt = true; startScan(); }
  else if (v.equalsIgnoreCase("WIFIRESET")) {
    Serial.println("TU XA: lenh reset WiFi");
    mqttReply("{\"ok\":true,\"msg\":\"ESP32 da quen WiFi nha va se ngat Internet\"}");
    scheduleWifiReset(500);
  }
  else if (v.equalsIgnoreCase("WIFISTOP")) {
    if (wifiStop()) mqttReply("{\"ok\":true,\"msg\":\"ESP32 da dung thu ket noi WiFi nha\"}");
    else mqttReply("{\"ok\":false,\"msg\":\"ESP32 dang noi WiFi, khong can dung\"}");
  }
  else if (v.equalsIgnoreCase("WIFIGO")) { wifiGo(); mqttReply("{\"ok\":true,\"msg\":\"ESP32 dang thu ket noi lai WiFi nha\"}"); }
  else if (v.equalsIgnoreCase("SEEN")) { if (autoCloseAt && doorOpen) autoCloseAt = millis() + FACE_HOLD_MS; }
  else if (v.startsWith("UNLOCK:")) faceUnlock(v.substring(7), "TU XA");
  else if (v.startsWith("WIFI:")) {
    String w = v.substring(5); int sep = w.indexOf('|');
    String s = sep < 0 ? w : w.substring(0, sep), p = sep < 0 ? "" : w.substring(sep + 1);
    if (s.length()) { Serial.println("TU XA: nhan WiFi moi"); mqttReply("Da nhan WiFi \"" + s + "\", ESP32 dang noi..."); saveWifi(s, p); }
  }
  else if (v.startsWith("FACE2ADD:")) {
    // FACE2ADD:pin|ten|so,so,...  (mat do app Flutter nhan dien, cung danh sach nguoi voi web)
    String rest = v.substring(9);
    int a = rest.indexOf('|');
    String pin = a < 0 ? "" : rest.substring(0, a);
    if (pin != ADMIN_PIN) { mqttReply("{\"ok\":false,\"msg\":\"Sai ma PIN\"}"); return; }
    String r2 = rest.substring(a + 1);
    int b = r2.indexOf('|');
    String name = b < 0 ? "" : r2.substring(0, b);
    name.replace("\t", " "); name.replace("\n", " "); name.replace("\"", "");
    String d = b < 0 ? "" : r2.substring(b + 1);
    if (name.isEmpty() || d.length() < 400) { mqttReply("{\"ok\":false,\"msg\":\"Thieu ten hoac du lieu mat\"}"); return; }
    writeFaces2(removeFace(readFaces2(), name) + name + "\t" + d + "\n");
    Serial.printf("Da dang ky guong mat (app): %s\n", name.c_str());
    mqttPublishFaces();
    mqttReply(String("{\"ok\":true,\"msg\":\"Da luu ") + name + "\"}");
  }
  else if (v.startsWith("FACEADD:") || v.startsWith("FACEDEL:")) {
    bool add = v.startsWith("FACEADD:");
    String rest = v.substring(8);
    int a = rest.indexOf('|');
    String pin = a < 0 ? "" : rest.substring(0, a);
    if (pin != ADMIN_PIN) { mqttReply("{\"ok\":false,\"msg\":\"Sai ma PIN\"}"); return; }
    String r2 = rest.substring(a + 1);
    int b = r2.indexOf('|');
    String name = add ? (b < 0 ? "" : r2.substring(0, b)) : r2;
    name.replace("\t", " "); name.replace("\n", " "); name.replace("\"", "");
    if (add) {
      String d = r2.substring(b + 1);
      if (name.isEmpty() || d.length() < 200) { mqttReply("{\"ok\":false,\"msg\":\"Thieu ten hoac du lieu mat\"}"); return; }
      writeFaces(removeFace(readFaces(), name) + name + "\t" + d + "\n");
      Serial.printf("Da dang ky guong mat (tu xa): %s\n", name.c_str());
    } else {
      writeFaces(removeFace(readFaces(), name));
      writeFaces2(removeFace(readFaces2(), name));   // xoa nguoi nay o ca web lan app
    }
    mqttPublishFaces();
    mqttReply(String("{\"ok\":true,\"msg\":\"") + (add ? "Da luu " : "Da xoa ") + name + "\"}");
  }
}

// Gui 1 anh camera len trang tong (chi khi trang dang xin, toi da 1 anh/giay)
void sendRemoteFrame() {
  if (!cameraOk || millis() > remoteCamUntil || millis() - lastRemoteFrame < REMOTE_FRAME_MS) return;
  lastRemoteFrame = millis();
  if (xSemaphoreTake(camLock, pdMS_TO_TICKS(500)) != pdTRUE) return;
  lastCaptureAt = millis();
  if (!cameraOn) {
    cameraOn = setupCamera();
    cameraOk = cameraOn;
    if (!cameraOn) { xSemaphoreGive(camLock); return; }
    Serial.println("Camera bat (trang tong tu xa)");
  }
  camera_fb_t* fb = esp_camera_fb_get();             // anh cu nam san trong bo dem tu lan truoc: bo di
  if (fb) esp_camera_fb_return(fb);
  fb = esp_camera_fb_get();                          // anh moi chup luc nay
  if (fb) { mqttSend(TOPIC_FRAME, fb->buf, fb->len, false); esp_camera_fb_return(fb); }
  xSemaphoreGive(camLock);
}

void handleMqtt() {
  if (strlen(MQTT_PASS) == 0) return;                       // chua dien mat khau: tat tinh nang tu xa
  if (WiFi.status() != WL_CONNECTED || scanning) return;    // can WiFi nha co Internet
  if (!mqtt.connected()) {
    if (millis() - lastMqttTry < 15000) return;             // thu lai moi 15 giay
    lastMqttTry = millis();
    mqttNet.setInsecure();      // ma hoa TLS nhung chua kiem tra chung chi may chu
    mqttNet.setTimeout(5);
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setCallback(mqttOnMessage);
    mqtt.setKeepAlive(30);
    mqtt.setBufferSize(8192);   // du cho lenh dang ky mat (5 mau x 128 so)
    String id = "cua-esp32-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    String lwt = stateJson(false);
    Serial.println("MQTT: dang noi EMQX Cloud...");
    if (mqtt.connect(id.c_str(), MQTT_USER, MQTT_PASS, TOPIC_STATE, 1, true, lwt.c_str())) {
      mqtt.subscribe(TOPIC_CMD, 1);
      Serial.println("MQTT: da noi. Dieu khien tu xa san sang.");
      mqttPublishState();
      mqttPublishFaces();
    } else {
      Serial.printf("MQTT: noi loi (ma %d). Kiem tra mat khau trong include/secrets.h\n", mqtt.state());
    }
    return;
  }
  mqtt.loop();
  if (mqttInbox.length()) { String v = mqttInbox; mqttInbox = ""; handleMqttCommand(v); }
  // Gui ket qua quet WiFi cho trang tong (sau khi quet xong va MQTT con/da noi lai). Qua 30 giay thi bo.
  if (scanMqttReady && !scanning) {
    scanMqttReady = false;
    if (millis() - scanMqttAt < 30000) {
      bool ok = mqttSendStr(TOPIC_SCAN, scanMqttErr ? String("{\"error\":\"Quet WiFi loi, bam quet lai\"}") : scanJson, false);
      Serial.printf("MQTT: gui ket qua quet WiFi %s\n", ok ? "OK" : "LOI");
    }
  }
  sendRemoteFrame();
  if (millis() - lastMqttState > 60000) mqttPublishState();  // bao trang thai dinh ky moi phut
}

// Thuc hien reset WiFi: xoa WiFi nha da luu, bao trang tong la offline, ngat WiFi nha.
// Diem phat CuaThongMinh (192.168.4.1) va Bluetooth van chay binh thuong.
void handleWifiReset() {
  if (!wifiResetAt || (long)(millis() - wifiResetAt) < 0) return;
  wifiResetAt = 0;
  Serial.println("Reset WiFi: da quen WiFi nha. Chi con diem phat CuaThongMinh: http://192.168.4.1");
  prefs.remove("ssid");
  prefs.remove("pass");
  staSsid = "";
  staPass = "";
  wifiAuto = true;
  prefs.putBool("wauto", true);
  WiFi.setAutoReconnect(true);
  if (mqtt.connected()) {
    // Ngat dung cach thi may chu khong gui LWT, nen tu bao "offline" truoc khi ngat
    mqttSendStr(TOPIC_STATE, stateJson(false), true);
    mqtt.disconnect();
  }
  mqttNet.stop();
  WiFi.disconnect(false, true);   // ngat WiFi nha + xoa cau hinh trong driver; khong tat diem phat
  staWasConnected = false;
  notifyState();                  // Bluetooth: WIFI=NONE
}

void handleWifi() {
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !staWasConnected) {
    Serial.printf("WiFi nha OK. IP: %s  (http://%s.local)\n",
                  WiFi.localIP().toString().c_str(), HOSTNAME);
  }
  if (!connected && staWasConnected) {
    Serial.println("WiFi nha mat ket noi. Van dieu khien duoc qua diem phat CuaThongMinh va Bluetooth.");
  }
  if (connected != staWasConnected) notifyState();   // bao dien thoai qua Bluetooth
  staWasConnected = connected;
  // WiFi va Bluetooth dung chung 1 anten. Khi WiFi nha tat / sai mat khau, ESP32 cu quet tim WiFi lien tuc
  // lam Bluetooth bi rot ket noi. Nen khi co dien thoai dang noi Bluetooth thi TAM DUNG tu thu WiFi
  // (ca tu thu cua driver); dien thoai ngat Bluetooth thi tu thu lai nhu cu.
  WiFi.setAutoReconnect(wifiAuto && !bleConnected);
  if (!connected && wifiAuto && !bleConnected && !scanning && !staSsid.isEmpty() && millis() - lastWifiTry > WIFI_RETRY_MS) {
    WiFi.disconnect();
    startSta();
  }
}

// ---------------- Trang web ----------------

void sendJson(int code, const String& body) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(code, "application/json", body);
}

void doorRoute(bool open) {
  bool ok = setDoor(open, "WEB");
  String msg = ok ? "" : (moving ? "Servo dang quay" : (open ? "Cua da mo" : "Cua da dong"));
  sendJson(200, String("{\"ok\":") + (ok ? "true" : "false") + ",\"msg\":\"" + msg + "\"}");
}

// ---------------- Camera ----------------
bool setupCamera() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_2;   // kenh 0 dang dung cho servo
  c.ledc_timer = LEDC_TIMER_2;
  c.pin_d0 = CAM_Y2; c.pin_d1 = CAM_Y3; c.pin_d2 = CAM_Y4; c.pin_d3 = CAM_Y5;
  c.pin_d4 = CAM_Y6; c.pin_d5 = CAM_Y7; c.pin_d6 = CAM_Y8; c.pin_d7 = CAM_Y9;
  c.pin_xclk = CAM_XCLK; c.pin_pclk = CAM_PCLK; c.pin_vsync = CAM_VSYNC; c.pin_href = CAM_HREF;
  c.pin_sccb_sda = CAM_SIOD; c.pin_sccb_scl = CAM_SIOC;
  c.pin_pwdn = CAM_PWDN; c.pin_reset = CAM_RESET;
  c.xclk_freq_hz = 10000000;        // 10 MHz: camera it nong hon 20 MHz
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = FRAMESIZE_QVGA;     // 320x240 co dinh cho moi trang (khong doi co anh luc dang chay: doi se lam anh nhoe)
  c.jpeg_quality = 15;
  c.fb_count = 1;                    // 1 bo dem: ESP32 chi lay anh khi duoc xin (1 anh/giay)
  c.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  if (!psramFound()) c.frame_size = FRAMESIZE_QVGA;
  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("Camera LOI 0x%x: kiem tra cap camera da cam chat, dung chieu.\n", err);
    return false;
  }
  sensor_t* sn = esp_camera_sensor_get();
  Serial.printf("Camera OK, cam bien PID 0x%x (OV5640 = 0x5640, OV2640 = 0x26)\n", sn->id.PID);
  bool flip = prefs.getBool("flip", false);   // xoay 180 do, chinh tu trang /face
  sn->set_vflip(sn, flip);
  sn->set_hmirror(sn, flip);
  // Chong nhap nhay: giu tu dong sang nhung han che tang/giam gain dot ngot
  sn->set_exposure_ctrl(sn, 1);
  sn->set_aec2(sn, 1);
  sn->set_gain_ctrl(sn, 1);
  sn->set_gainceiling(sn, GAINCEILING_8X);
  sn->set_whitebal(sn, 1);
  sn->set_awb_gain(sn, 1);
  return true;
}

// OV5640: bit 6 cua thanh ghi 0x3008 = che do nghi (software standby). Nghi thi cam bien khong chup, it nong.
// Che do nghi cam bien da thu: OV5640 tra anh den sau khi thuc day, nen tat.
void sensorSleep(bool) {}

// ---------------- Luong video MJPEG o cong 81 (chay tren task rieng, khong chan web chinh) ----------------
volatile bool streamActive = false;
httpd_handle_t streamHttpd = nullptr;
#define PART_BOUNDARY "frame"
static const char* STREAM_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;

esp_err_t streamHandler(httpd_req_t* req) {
  if (!cameraOn) {
    cameraOn = setupCamera();          // do lai camera moi lan xin hinh: cam lai cap khong can RESET
    cameraOk = cameraOn;
    if (!cameraOn) {
      httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
      httpd_resp_set_status(req, "503 Service Unavailable");
      httpd_resp_sendstr(req, "khong thay camera");
      return ESP_OK;
    }
    Serial.println("Camera bat (luong video)");
  }
  httpd_resp_set_type(req, STREAM_TYPE);
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  streamActive = true;
  sensorSleep(false);
  char head[80];
  esp_err_t res = ESP_OK;
  while (res == ESP_OK) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) { res = ESP_FAIL; break; }
    lastCaptureAt = millis();
    size_t hl = snprintf(head, sizeof(head),
                         "\r\n--" PART_BOUNDARY "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", fb->len);
    res = httpd_resp_send_chunk(req, head, hl);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char*)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    vTaskDelay(pdMS_TO_TICKS(500));   // gioi han 2 khung/giay
  }
  streamActive = false;
  sensorSleep(true);
  return res;
}

// Chup 1 anh JPEG (trang quet mat goi 2 lan/giay): danh thuc cam bien, chup, roi cho nghi lai.
esp_err_t jpgHandler(httpd_req_t* req) {
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  lastCaptureAt = millis();
  if (xSemaphoreTake(camLock, pdMS_TO_TICKS(3000)) != pdTRUE) {
    httpd_resp_set_status(req, "503 Service Unavailable"); httpd_resp_sendstr(req, "camera ban"); return ESP_OK;
  }
  esp_err_t r = ESP_OK;
  if (!cameraOn) {
    cameraOn = setupCamera();
    cameraOk = cameraOn;
    if (!cameraOn) { xSemaphoreGive(camLock); httpd_resp_set_status(req, "503 Service Unavailable"); httpd_resp_sendstr(req, "khong thay camera"); return ESP_OK; }
    Serial.println("Camera bat (trang quet mat)");
    for (int i = 0; i < 3; i++) { camera_fb_t* w = esp_camera_fb_get(); if (w) esp_camera_fb_return(w); }  // bo vai anh dau (toi)
  }
  sensorSleep(false);
  camera_fb_t* fb = esp_camera_fb_get();     // anh cu trong bo dem: bo di
  if (fb) esp_camera_fb_return(fb);
  fb = esp_camera_fb_get();                  // anh moi
  if (!fb) {
    xSemaphoreGive(camLock);
    httpd_resp_set_status(req, "503 Service Unavailable"); httpd_resp_sendstr(req, "khong chup duoc"); return ESP_OK;
  }
  lastCaptureAt = millis();
  httpd_resp_set_type(req, "image/jpeg");
  r = httpd_resp_send(req, (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
  xSemaphoreGive(camLock);
  return r;
}

void startStreamServer() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.server_port = 81;
  cfg.ctrl_port = 32769;
  httpd_uri_t uri = { .uri = "/stream", .method = HTTP_GET, .handler = streamHandler, .user_ctx = nullptr };
  if (httpd_start(&streamHttpd, &cfg) == ESP_OK) {
    httpd_uri_t juri = { .uri = "/jpg", .method = HTTP_GET, .handler = jpgHandler, .user_ctx = nullptr };
    httpd_register_uri_handler(streamHttpd, &juri);
    Serial.println("Anh camera: http://<IP>:81/jpg (2 anh/giay)");
  }
}

void cameraOff() {
  if (!cameraOn) return;
  if (xSemaphoreTake(camLock, 0) != pdTRUE) return;   // task anh dang chup: de lan sau
  if (millis() - lastCaptureAt < CAMERA_IDLE_MS) { xSemaphoreGive(camLock); return; }
  esp_camera_deinit();
  cameraOn = false;
  xSemaphoreGive(camLock);
  Serial.println("Camera tat (khong ai xem) de do nong");
}

void handleCapture() {
  server.send(410, "text/plain", "dung http://<IP>:81/jpg");   // tat duong cu de tranh tranh camera
  return;
  if (!cameraOk) { server.send(503, "text/plain", "camera loi"); return; }
  lastCaptureAt = millis();
  if (!cameraOn) {
    cameraOn = setupCamera();
    if (!cameraOn) { server.send(503, "text/plain", "camera loi"); return; }
    Serial.println("Camera bat (co nguoi mo trang quet mat)");
  }
  sensorSleep(false);
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { sensorSleep(true); server.send(503, "text/plain", "khong chup duoc"); return; }
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.setContentLength(fb->len);
  server.send(200, "image/jpeg", "");
  server.client().write(fb->buf, fb->len);
  esp_camera_fb_return(fb);
  sensorSleep(true);
}

// ---------------- Danh sach guong mat (LittleFS) ----------------
String readFaces() {
  if (!fsOk || !LittleFS.exists(FACES_FILE)) return "";
  File f = LittleFS.open(FACES_FILE, "r");
  String s = f.readString();
  f.close();
  return s;
}

void writeFaces(const String& s) {
  File f = LittleFS.open(FACES_FILE, "w");
  f.print(s);
  f.close();
}

bool hasFaceName(const String& all, const String& name) {
  return all.startsWith(name + "\t") || all.indexOf("\n" + name + "\t") >= 0;
}

String readFaces2() {
  if (!fsOk || !LittleFS.exists(FACES2_FILE)) return "";
  File f = LittleFS.open(FACES2_FILE, "r");
  String s = f.readString();
  f.close();
  return s;
}

void writeFaces2(const String& s) {
  File f = LittleFS.open(FACES2_FILE, "w");
  f.print(s);
  f.close();
}

// Danh sach cho web: mat cua web (co so lieu) + nguoi chi dang ky tren app (d rong) de hai ben thay chung 1 danh sach
String facesJson() {
  String all = readFaces(), out = "[";
  int start = 0; bool first = true;
  while (start < (int)all.length()) {
    int end = all.indexOf('\n', start);
    if (end < 0) end = all.length();
    String line = all.substring(start, end);
    int tab = line.indexOf('\t');
    if (tab > 0) {
      if (!first) out += ",";
      out += "{\"name\":\"" + line.substring(0, tab) + "\",\"d\":[" + line.substring(tab + 1) + "]}";
      first = false;
    }
    start = end + 1;
  }
  String all2 = readFaces2();
  start = 0;
  while (start < (int)all2.length()) {
    int end = all2.indexOf('\n', start);
    if (end < 0) end = all2.length();
    String line = all2.substring(start, end);
    int tab = line.indexOf('\t');
    if (tab > 0) {
      String nm = line.substring(0, tab);
      if (!hasFaceName(all, nm)) {
        if (!first) out += ",";
        out += "{\"name\":\"" + nm + "\",\"d\":[]}";
        first = false;
      }
    }
    start = end + 1;
  }
  return out + "]";
}

// Danh sach cho app: so lieu mat cua app (khong gui so lieu cua web)
String faces2Json() {
  String all = readFaces2(), out = "[";
  int start = 0; bool first = true;
  while (start < (int)all.length()) {
    int end = all.indexOf('\n', start);
    if (end < 0) end = all.length();
    String line = all.substring(start, end);
    int tab = line.indexOf('\t');
    if (tab > 0) {
      if (!first) out += ",";
      out += "{\"name\":\"" + line.substring(0, tab) + "\",\"d\":[" + line.substring(tab + 1) + "]}";
      first = false;
    }
    start = end + 1;
  }
  return out + "]";
}

String removeFace(const String& all, const String& name) {
  String out; int start = 0;
  while (start < (int)all.length()) {
    int end = all.indexOf('\n', start);
    if (end < 0) end = all.length();
    String line = all.substring(start, end);
    if (line.length() && !line.startsWith(name + "\t")) out += line + "\n";
    start = end + 1;
  }
  return out;
}

bool checkPin() {
  if (server.arg("pin") != ADMIN_PIN) { sendJson(200, "{\"ok\":false,\"msg\":\"Sai ma PIN\"}"); return false; }
  return true;
}

void setupWeb() {
  server.on("/", []() { server.sendHeader("Cache-Control", "no-store"); server.send_P(200, "text/html", PAGE); });
  server.on("/status", []() {
    bool sta = WiFi.status() == WL_CONNECTED;
    String b = "{\"door\":\"" + statusText() + "\",\"sta\":" + (sta ? "true" : "false") +
               ",\"ip\":\"" + (sta ? WiFi.localIP().toString() : "") + "\",\"ap\":\"" + AP_SSID +
               "\",\"ble\":" + (bleConnected ? "true" : "false") +
               ",\"ssid\":\"" + jsonEsc(staSsid) + "\"" +
               ",\"wstop\":" + (!wifiAuto ? "true" : "false") +
               ",\"cam\":" + (cameraOk ? "true" : "false") + "}";
    sendJson(200, b);
  });
  server.on("/scan", []() {
    if (server.hasArg("start")) startScan();
    sendJson(200, String("{\"busy\":") + (scanning ? "true" : "false") + ",\"list\":" + scanJson + "}");
  });
  server.on("/open", HTTP_POST, []() { doorRoute(true); });
  server.on("/close", HTTP_POST, []() { doorRoute(false); });
  server.on("/wifi", HTTP_POST, []() {
    String s = server.arg("ssid");
    if (s.isEmpty()) { sendJson(400, "{\"ok\":false}"); return; }
    saveWifi(s, server.arg("pass"));
    sendJson(200, "{\"ok\":true}");
  });
  // Reset WiFi: tra loi truoc, 0,5 giay sau moi ngat WiFi nha (trang mo qua WiFi nha se mat ket noi)
  server.on("/wifi/reset", HTTP_POST, []() {
    bool had = !staSsid.isEmpty();
    sendJson(200, String("{\"ok\":true,\"had\":") + (had ? "true" : "false") + "}");
    Serial.println("WEB: lenh reset WiFi");
    scheduleWifiReset(500);
  });
  server.on("/wifi/stop", HTTP_POST, []() {
    bool ok = wifiStop();
    sendJson(200, String("{\"ok\":") + (ok ? "true" : "false") + ",\"msg\":\"" + (ok ? "Da dung thu ket noi WiFi nha" : "ESP32 dang noi WiFi, khong can dung") + "\"}");
  });
  server.on("/wifi/go", HTTP_POST, []() {
    wifiGo();
    sendJson(200, "{\"ok\":true}");
  });
  server.on("/face", []() { server.sendHeader("Cache-Control", "no-store"); server.send_P(200, "text/html", FACE_PAGE); });
  server.on("/capture", handleCapture);
  server.on("/pin", HTTP_POST, []() {
    bool ok = server.arg("pin") == ADMIN_PIN;
    sendJson(200, ok ? "{\"ok\":true}" : "{\"ok\":false,\"msg\":\"Sai ma PIN\"}");
  });
  server.on("/flip", HTTP_POST, []() {
    bool f = !prefs.getBool("flip", false);
    prefs.putBool("flip", f);
    if (cameraOn) { sensor_t* sn = esp_camera_sensor_get(); sn->set_vflip(sn, f); sn->set_hmirror(sn, f); }
    Serial.printf("Xoay anh camera: %s\n", f ? "180 do" : "binh thuong");
    sendJson(200, String("{\"flip\":") + (f ? "true" : "false") + "}");
  });
  server.on("/faces", []() { sendJson(200, facesJson()); });
  server.on("/faces/add", HTTP_POST, []() {
    if (!checkPin()) return;
    String name = server.arg("name"); name.replace("\t", " "); name.replace("\n", " "); name.replace("\"", "");
    String d = server.arg("d");
    if (name.isEmpty() || d.length() < 200) { sendJson(200, "{\"ok\":false,\"msg\":\"Thieu ten hoac du lieu mat\"}"); return; }
    writeFaces(removeFace(readFaces(), name) + name + "\t" + d + "\n");
    Serial.printf("Da dang ky guong mat: %s\n", name.c_str());
    sendJson(200, "{\"ok\":true}");
  });
  server.on("/faces/del", HTTP_POST, []() {
    if (!checkPin()) return;
    writeFaces(removeFace(readFaces(), server.arg("name")));
    writeFaces2(removeFace(readFaces2(), server.arg("name")));
    sendJson(200, "{\"ok\":true}");
  });
  server.on("/face/unlock", HTTP_POST, []() {
    String who = server.arg("name");
    if (moving) { sendJson(200, "{\"ok\":false,\"msg\":\"Servo dang quay\"}"); return; }
    if (!doorOpen) setDoor(true, "MAT");
    autoCloseAt = millis() + OPEN_MS + FACE_HOLD_MS;
    Serial.printf("Mo cua bang guong mat: %s\n", who.c_str());
    sendJson(200, "{\"ok\":true}");
  });
  // Trang quet mat goi moi giay khi con thay mat da dang ky: gia han dong cua them 10 giay
  server.on("/face/seen", HTTP_POST, []() {
    if (autoCloseAt && doorOpen) autoCloseAt = millis() + FACE_HOLD_MS;
    sendJson(200, "{\"ok\":true}");
  });
  server.on("/nudge", HTTP_POST, []() {
    bool ok = nudge(server.arg("dir") == "open");
    sendJson(200, ok ? "{\"ok\":true}" : "{\"ok\":false,\"msg\":\"Servo dang quay\"}");
  });
  server.on("/setclosed", HTTP_POST, []() {
    if (moving) { sendJson(200, "{\"ok\":false,\"msg\":\"Servo dang quay\"}"); return; }
    doorOpen = false; autoCloseAt = 0; notifyState();
    Serial.println("Da dat vi tri hien tai la DONG");
    sendJson(200, "{\"ok\":true}");
  });
  server.onNotFound([]() { server.sendHeader("Location", "http://192.168.4.1/"); server.send(302); });
  server.begin();
}

// ---------------- Bluetooth BLE ----------------
class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { bleConnected = true; Serial.println("BLE: dien thoai da noi"); }
  void onDisconnect(BLEServer* s) override {
    bleConnected = false;
    Serial.println("BLE: dien thoai ngat. Quang ba lai.");
    s->getAdvertising()->start();   // mat Bluetooth: tu cho ket noi lai
  }
};

class CmdCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    String v = String(c->getValue().c_str());
    v.trim();
    if (v.equalsIgnoreCase("OPEN")) pendingCmd = 1;
    else if (v.equalsIgnoreCase("CLOSE")) pendingCmd = 2;
    else if (v.equalsIgnoreCase("TOGGLE")) pendingCmd = 3;
    else if (v.startsWith("WIFI:")) pendingWifi = v.substring(5);
    else if (v.equalsIgnoreCase("STATUS")) pendingCmd = 4;
    else if (v.equalsIgnoreCase("WIFIRESET") || v.equalsIgnoreCase("RESETWIFI")) pendingCmd = 5;
    else if (v.equalsIgnoreCase("WIFISTOP")) pendingCmd = 6;
    else if (v.equalsIgnoreCase("WIFIGO")) pendingCmd = 7;
    else if (v.equalsIgnoreCase("SCAN")) pendingScan = true;
  }
};

void setupBle() {
  BLEDevice::init(BLE_NAME);
  BLEServer* srv = BLEDevice::createServer();
  srv->setCallbacks(new ServerCB());
  BLEService* svc = srv->createService(SERVICE_UUID);
  BLECharacteristic* cmd = svc->createCharacteristic(
      CMD_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  cmd->setCallbacks(new CmdCB());
  stateChar = svc->createCharacteristic(
      STATE_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  stateChar->addDescriptor(new BLE2902());
  scanChar = svc->createCharacteristic(
      SCAN_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  scanChar->addDescriptor(new BLE2902());
  svc->start();
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  notifyState();
}

void handleBleCmd() {
  int c = pendingCmd;
  if (c) {
    pendingCmd = 0;
    if (c == 1) setDoor(true, "BLE");
    else if (c == 2) setDoor(false, "BLE");
    else if (c == 3) setDoor(!doorOpen, "BLE");
    else if (c == 5) { Serial.println("BLE: lenh reset WiFi"); scheduleWifiReset(100); }
    else if (c == 6) { Serial.println("BLE: lenh dung thu ket noi WiFi"); wifiStop(); }
    else if (c == 7) { Serial.println("BLE: lenh thu ket noi lai WiFi"); wifiGo(); }
    notifyState();
  }
  if (pendingWifi.length()) {
    String w = pendingWifi;
    pendingWifi = "";
    int sep = w.indexOf('|');
    String s = sep < 0 ? w : w.substring(0, sep);
    String p = sep < 0 ? "" : w.substring(sep + 1);
    if (s.length()) { Serial.println("BLE: nhan WiFi moi"); saveWifi(s, p); }
  }
}

// ---------------- Chuong trinh chinh ----------------
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  if (USE_HOME_SWITCH) pinMode(HOME_PIN, INPUT_PULLUP);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(SERVO_PIN, PWM_FREQ, PWM_BITS);
  ledcAttach(SERVO_PIN2, PWM_FREQ, PWM_BITS);
#else
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_BITS);
  ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
  ledcAttachPin(SERVO_PIN2, PWM_CHANNEL);
#endif
  writeDuty(0);
  lastReading = digitalRead(BUTTON_PIN);

  prefs.begin("cua", false);
  camLock = xSemaphoreCreateMutex();
  fsOk = LittleFS.begin(true);
  Serial.printf("Bo nho guong mat: %s\n", fsOk ? "OK" : "LOI");
  Serial.printf("PSRAM: %s\n", psramFound() ? "co" : "KHONG CO");
  cameraOk = setupCamera();       // kiem tra camera co tren board
  if (cameraOk) { esp_camera_deinit(); Serial.println("Camera tat, se bat khi mo trang /face"); }

  staSsid = prefs.getString("ssid", "");
  staPass = prefs.getString("pass", "");
  wifiAuto = prefs.getBool("wauto", true);

  WiFi.mode(WIFI_AP_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(wifiAuto);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("Diem phat \"%s\" mat khau \"%s\": http://192.168.4.1\n", AP_SSID, AP_PASS);
  startSta();
  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);

  setupWeb();
  startStreamServer();   // luon bat, camera duoc do lai khi co nguoi xem
  setupBle();
  homeOnBoot();
  Serial.printf("Bluetooth \"%s\" san sang. Cua dang DONG.\n", BLE_NAME);
}

void loop() {
  unsigned long now = millis();
  if (moving && homing && digitalRead(HOME_PIN) == LOW) { servoStop(); Serial.println("Cham cong tac: cua DONG dung goc"); }
  if (moving && now - moveStartedAt >= moveDuration) {
    if (homing) Serial.println("Canh bao: quay dong het thoi gian ma chua cham cong tac");
    servoStop();
  }
  if (cameraOn && !streamActive && now - lastCaptureAt > CAMERA_IDLE_MS) cameraOff();
  if (autoCloseAt && !moving && now >= autoCloseAt) {
    autoCloseAt = 0;
    setDoor(false, "TU DONG");
  }

  int reading = digitalRead(BUTTON_PIN);
  if (reading == LOW && lastReading == HIGH && !moving && now - lastToggleAt > 250) {
    lastToggleAt = now;
    setDoor(!doorOpen, "NUT");
  }
  lastReading = reading;

  server.handleClient();
  handleBleCmd();
  handleWifiReset();
  handleWifi();
  handleScan();
  handleMqtt();
  delay(2);
}
