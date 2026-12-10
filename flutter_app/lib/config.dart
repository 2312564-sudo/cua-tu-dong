/// Cấu hình dùng chung. Khớp với firmware (src/main.cpp) và trang web (vercel-web/index.html).
class Cfg {
  // EMQX Cloud: app dùng MQTT qua TLS (cổng 8883), trang web dùng WebSocket (cổng 8084).
  static const mqttHost = 't98720d7.ala.asia-southeast1.emqxsl.com';
  static const mqttPort = 8883;

  static const tCmd = 'cuathongminh/cmd';
  static const tState = 'cuathongminh/state';
  static const tFrame = 'cuathongminh/frame';
  static const tFaces = 'cuathongminh/faces';
  static const tScan = 'cuathongminh/scan';
  static const tReply = 'cuathongminh/reply';
  static const tFaces2 = 'cuathongminh/faces2'; // dữ liệu mặt của app (ESP32 giữ lại)

  // Bluetooth BLE (cùng UUID với ESP32)
  static const bleName = 'CuaThongMinh-BLE';
  static const bleSvc = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
  static const bleCmd = '6e400002-b5a3-f393-e0a9-e50e24dcca9e'; // điện thoại ghi lệnh
  static const bleState = '6e400003-b5a3-f393-e0a9-e50e24dcca9e'; // ESP32 báo trạng thái
  static const bleScan = '6e400004-b5a3-f393-e0a9-e50e24dcca9e'; // kết quả quét WiFi
}
