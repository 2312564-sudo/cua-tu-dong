import 'dart:convert';

/// Mức trạng thái để tô màu chấm tròn.
enum Lv { idle, ok, bad, warn }

/// Tên hiển thị cho trạng thái cửa ESP32 gửi về.
const doorNames = <String, String>{
  'MO': 'Cửa đang mở',
  'DONG': 'Cửa đang đóng',
  'DANG MO': 'Đang quay mở...',
  'DANG DONG': 'Đang quay đóng...',
};

class WifiNet {
  const WifiNet(this.ssid, this.rssi, this.locked);
  final String ssid;
  final int rssi;
  final bool locked;

  String get strength => rssi > -55
      ? 'Sóng mạnh'
      : rssi > -70
          ? 'Sóng khá'
          : 'Sóng yếu';
}

/// Kết quả quét WiFi qua Internet: JSON [{"s":"ten","r":-50,"k":true}, ...]
List<WifiNet> parseWifiJson(List<dynamic> list) {
  final out = <WifiNet>[];
  for (final m in list) {
    if (m is! Map) continue;
    out.add(WifiNet('${m['s']}', (m['r'] as num?)?.toInt() ?? -100, m['k'] == true));
  }
  return out;
}

/// Kết quả quét WiFi qua Bluetooth: mỗi dòng `ten TAB song TAB 1|0`
List<WifiNet> parseWifiText(String text) {
  final out = <WifiNet>[];
  for (final line in const LineSplitter().convert(text)) {
    final p = line.split('\t');
    if (p.isEmpty || p[0].isEmpty) continue;
    out.add(WifiNet(
      p[0],
      p.length > 1 ? (int.tryParse(p[1]) ?? -100) : -100,
      p.length > 2 && p[2] == '1',
    ));
  }
  return out;
}

/// Trạng thái ESP32 báo qua Bluetooth: "MO;WIFI=192.168.1.5;SSID=TenWiFi"
/// WIFI có thể là NONE (chưa lưu WiFi), WAIT (đang nối) hoặc STOP (đã dừng thử kết nối).
class BleInfo {
  const BleInfo(this.door, this.ip, this.ssid, [this.stopped = false]);
  final String door;
  final String ip;
  final String ssid;

  /// true: người dùng đã bấm "Dừng thử kết nối" (WIFI=STOP), ESP32 giữ WiFi đã lưu nhưng không tự nối nữa.
  final bool stopped;

  static BleInfo parse(String raw) {
    final parts = raw.trim().split(';');
    String get(String key) {
      for (final p in parts) {
        if (p.startsWith('$key=')) return p.substring(key.length + 1);
      }
      return '';
    }

    final w = get('WIFI');
    final ip = (w.isEmpty || w == 'NONE' || w == 'WAIT' || w == 'STOP') ? '' : w;
    return BleInfo(parts.first, ip, get('SSID'), w == 'STOP');
  }
}
