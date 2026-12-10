import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter/foundation.dart';
import 'package:flutter_secure_storage/flutter_secure_storage.dart';

import 'ble_service.dart';
import 'config.dart';
import 'models.dart';
import 'mqtt_service.dart';

/// Thông báo dạng hộp thoại cho giao diện.
class UiEvent {
  const UiEvent(this.title, this.text);
  final String title;
  final String text;
}

/// Gom MQTT + Bluetooth lại. Logic chọn đường đi giống trang web:
/// Internet nếu ESP32 online, không thì Bluetooth.
class AppController extends ChangeNotifier {
  final MqttService mqtt = MqttService();
  final BleService ble = BleService();
  final FlutterSecureStorage _store = const FlutterSecureStorage();
  String curUser = '';
  String curPass = '';
  String webUrl = '';

  Future<void> loadWebUrl() async {
    try {
      webUrl = await _store.read(key: 'web_url') ?? '';
    } catch (_) {}
  }

  Future<void> saveWebUrl(String v) async {
    webUrl = v;
    try {
      await _store.write(key: 'web_url', value: v);
    } catch (_) {}
    notifyListeners();
  }
  // Quét mặt: danh sách người dùng chung với web (topic faces), số liệu mặt của app (topic faces2)
  static const int faceDim = 192;
  List<String> faceNames = [];
  final Map<String, List<List<double>>> faceVecs = {}; // đã gộp: mặt lưu trên điện thoại + mặt lấy từ ESP32
  final Map<String, List<List<double>>> _espVecs = {};
  final Map<String, List<List<double>>> _localVecs = {};

  /// Tên hiển thị: danh sách chung trên ESP32 + người đã đăng ký trên điện thoại này.
  List<String> get allFaceNames => {...faceNames, ..._localVecs.keys}.toList();

  void _mergeVecs() {
    faceVecs
      ..clear()
      ..addAll(_espVecs)
      ..addAll(_localVecs);
  }

  Future<void> _loadLocalFaces() async {
    try {
      final raw = await _store.read(key: 'faces_local');
      if (raw == null || raw.isEmpty) return;
      final d = jsonDecode(raw);
      if (d is! Map) return;
      _localVecs.clear();
      d.forEach((k, v) {
        if (v is! List) return;
        final nums = [for (final x in v) (x as num).toDouble()];
        final vs = <List<double>>[];
        for (var i = 0; i + faceDim <= nums.length; i += faceDim) {
          vs.add(nums.sublist(i, i + faceDim));
        }
        if (vs.isNotEmpty) _localVecs['$k'] = vs;
      });
      _mergeVecs();
    } catch (_) {}
  }

  Future<void> _saveLocalFaces() async {
    try {
      final m = {for (final e in _localVecs.entries) e.key: e.value.expand((v) => v).map((x) => double.parse(x.toStringAsFixed(4))).toList()};
      await _store.write(key: 'faces_local', value: jsonEncode(m));
    } catch (_) {}
  }
  final StreamController<Uint8List> _frames = StreamController<Uint8List>.broadcast();
  Stream<Uint8List> get frames => _frames.stream;
  Timer? _camTimer;

  final StreamController<UiEvent> _events = StreamController<UiEvent>.broadcast();
  Stream<UiEvent> get events => _events.stream;

  // Đăng nhập
  bool loggedIn = false; // chỉ khi true mới vào được trang chủ
  bool loggingIn = false;
  String loginError = '';
  String savedUser = '';
  String savedPass = '';
  bool remember = false;

  // Trạng thái ESP32
  bool espOnline = false;
  String door = '';
  String ssid = '';
  String ip = '';
  bool bleBusy = false;

  // WiFi
  List<WifiNet> nets = [];
  bool scanningWifi = false;
  String scanNote = '';
  String wantSsid = '';
  bool wifiStopped = false; // ESP32 đã được bảo dừng tự thử nối WiFi nhà
  Timer? _scanTimer;
  Timer? _wantTimer;

  final List<String> logs = [];

  bool get netUp => mqtt.connected;
  bool get bleUp => ble.connected;
  bool get mqttOn => mqtt.connected && espOnline;
  bool get canSend => mqttOn || bleUp;

  String get doorText => (espOnline || bleUp)
      ? (doorNames[door] ?? (door.isEmpty ? '?' : door))
      : 'Không rõ';

  String get via => mqttOn
      ? 'Lệnh đi qua Internet (EMQX).'
      : bleUp
          ? 'Lệnh đi qua Bluetooth.'
          : 'Chưa có đường nối tới ESP32. Đăng nhập hoặc nối Bluetooth.';

  bool get _wifiOk =>
      ip.isNotEmpty && ssid.isNotEmpty && (wantSsid.isEmpty || ssid == wantSsid);
  bool get _wifiTry => wantSsid.isNotEmpty || ssid.isNotEmpty;
  bool get _wifiStop => wifiStopped && wantSsid.isEmpty && ssid.isNotEmpty && ip.isEmpty;

  /// Nút Dừng / Thử lại hiện khi ESP32 có WiFi đã lưu nhưng chưa nối được. Bấm được khi đã nối Bluetooth.
  bool get showStopWifi => ssid.isNotEmpty && ip.isEmpty;

  String get wifiText => _wifiOk
      ? 'Đã kết nối "$ssid" (IP $ip)'
      : _wifiStop
          ? 'Đã dừng thử kết nối "$ssid"'
          : _wifiTry
          ? 'Đang thử kết nối "${wantSsid.isNotEmpty ? wantSsid : ssid}"...'
          : 'Không có kết nối';
  Lv get wifiLevel => _wifiOk ? Lv.ok : _wifiStop ? Lv.idle : (_wifiTry ? Lv.warn : Lv.bad);

  void _log(String m) {
    final t = DateTime.now().toString().substring(11, 19);
    logs.insert(0, '$t  $m');
    if (logs.length > 60) logs.removeLast();
    notifyListeners();
  }

  // ---------------- Khởi động ----------------
  Future<void> init() async {
    mqtt.onConnection = (up) {
      if (!up) espOnline = false;
      notifyListeners();
    };
    mqtt.messages.listen(_onMqtt);
    ble.onState = _onBleState;
    ble.onConnection = (up) {
      _log(up ? 'Đã nối Bluetooth' : 'Bluetooth ngắt kết nối');
    };
    try {
      webUrl = await _store.read(key: 'web_url') ?? '';
      await _loadLocalFaces();
      savedUser = await _store.read(key: 'mq_user') ?? '';
      savedPass = await _store.read(key: 'mq_pass') ?? '';
    } catch (_) {}
    remember = savedUser.isNotEmpty && savedPass.isNotEmpty;
    if (remember) unawaited(login(savedUser, savedPass, true));
  }

  // ---------------- Internet (EMQX) ----------------
  Future<void> login(String user, String pass, bool rem) async {
    final u = user.trim();
    if (u.isEmpty || pass.isEmpty) {
      loginError = 'Nhập tên đăng nhập và mật khẩu';
      notifyListeners();
      return;
    }
    loggingIn = true;
    loginError = '';
    notifyListeners();
    final err = await mqtt.connect(u, pass);
    loggingIn = false;
    if (err != null) {
      loginError = err;
      _log(err);
      return;
    }
    try {
      if (rem) {
        await _store.write(key: 'mq_user', value: u);
        await _store.write(key: 'mq_pass', value: pass);
      } else {
        await _store.delete(key: 'mq_user');
        await _store.delete(key: 'mq_pass');
      }
    } catch (_) {}
    curUser = u;
    curPass = pass;
    remember = rem;
    savedUser = rem ? u : '';
    savedPass = rem ? pass : '';
    mqtt.subscribe([Cfg.tState, Cfg.tScan, Cfg.tReply, Cfg.tFaces, Cfg.tFaces2]);
    loggedIn = true;
    _log('Đã đăng nhập EMQX');
    notifyListeners();
  }

  // ---------------- Quét mặt ----------------
  String _nums(List<List<double>> vs) =>
      vs.expand((v) => v).map((x) => x.toStringAsFixed(3)).join(',');

  /// Lưu mặt của app lên ESP32 (cùng danh sách người với web). Trả về chuỗi rỗng nếu đã gửi.
  String registerFace(String pin, String name, List<List<double>> vecs) {
    final n = name.trim();
    if (n.isEmpty) return 'Nhập tên';
    // Lưu ngay trên điện thoại để quét được liền, rồi gửi lên ESP32 nếu có thể (để dùng chung danh sách với web)
    _localVecs[n] = vecs;
    _mergeVecs();
    unawaited(_saveLocalFaces());
    notifyListeners();
    if (!mqtt.connected || !espOnline) return 'Cần Internet và ESP32 online để gửi lên ESP32';
    mqtt.publish(Cfg.tCmd, 'FACE2ADD:$pin|$n|${_nums(vecs)}');
    _log('Đã gửi mặt "$n" lên ESP32');
    return '';
  }

  String deleteFace(String pin, String name) {
    _localVecs.remove(name);
    _espVecs.remove(name);
    _mergeVecs();
    unawaited(_saveLocalFaces());
    notifyListeners();
    if (!mqtt.connected || !espOnline) return 'Đã xóa trên điện thoại. Cần Internet và ESP32 online để xóa trên ESP32';
    mqtt.publish(Cfg.tCmd, 'FACEDEL:$pin|$name');
    _log('Đã gửi lệnh xóa "$name"');
    return '';
  }

  Future<void> unlockFace(String name) async {
    final w = await send('UNLOCK:$name');
    _log(w.isEmpty ? 'Nhận ra $name nhưng chưa nối được ESP32' : 'Nhận ra $name, đã gửi lệnh mở cửa');
  }

  void seenFace() {
    unawaited(send('SEEN'));
  }

  /// Xin ảnh camera cửa (ESP32 gửi 1 ảnh/giây qua Internet khi được xin).
  void startEspCam() {
    mqtt.subscribe([Cfg.tFrame]);
    unawaited(send('CAM', allowBle: false));
    _camTimer?.cancel();
    _camTimer = Timer.periodic(const Duration(seconds: 4), (_) {
      unawaited(send('CAM', allowBle: false));
    });
  }

  void stopEspCam() {
    _camTimer?.cancel();
    _camTimer = null;
    mqtt.unsubscribe([Cfg.tFrame]);
  }

  /// Đăng xuất: ngắt Internet và Bluetooth, xoá mật khẩu đã nhớ, quay về trang đăng nhập.
  Future<void> logout() async {
    stopEspCam();
    faceNames = [];
    _espVecs.clear();
    _mergeVecs();
    mqtt.disconnect();
    if (ble.connected) await ble.disconnect();
    espOnline = false;
    door = '';
    ssid = '';
    ip = '';
    loggedIn = false;
    curUser = '';
    curPass = '';
    remember = false;
    savedPass = '';
    loginError = '';
    try {
      await _store.delete(key: 'mq_pass');
    } catch (_) {}
    _log('Đã đăng xuất');
    notifyListeners();
  }

  dynamic _json(String s) {
    try {
      return jsonDecode(s);
    } catch (_) {
      return null;
    }
  }

  void _onMqtt(MqttMsg m) {
    if (m.topic == Cfg.tFrame) {
      _frames.add(m.bytes);
      return;
    }
    final s = m.text;
    if (m.topic == Cfg.tState) {
      final d = _json(s);
      if (d is! Map) return;
      espOnline = d['online'] == true;
      door = '${d['door'] ?? ''}';
      ssid = '${d['ssid'] ?? ''}';
      ip = '${d['ip'] ?? ''}';
      _checkWifi();
      notifyListeners();
    } else if (m.topic == Cfg.tScan) {
      final d = _json(s);
      if (d is List) {
        _log('Nhận kết quả quét WiFi qua Internet');
        _setNets(parseWifiJson(d));
      } else if (d is Map) {
        _scanFail('${d['error'] ?? 'Quét WiFi lỗi'}');
      }
    } else if (m.topic == Cfg.tFaces) {
      final d = _json(s);
      if (d is List) {
        faceNames = [
          for (final x in d)
            if (x is Map && '${x['name'] ?? ''}'.isNotEmpty) '${x['name']}'
        ];
        notifyListeners();
      }
    } else if (m.topic == Cfg.tFaces2) {
      final d = _json(s);
      if (d is List) {
        _espVecs.clear();
        for (final x in d) {
          if (x is! Map) continue;
          final n = '${x['name'] ?? ''}';
          final raw = x['d'];
          if (n.isEmpty || raw is! List) continue;
          final nums = [for (final v in raw) (v as num).toDouble()];
          final vs = <List<double>>[];
          for (var i = 0; i + faceDim <= nums.length; i += faceDim) {
            vs.add(nums.sublist(i, i + faceDim));
          }
          if (vs.isNotEmpty) _espVecs[n] = vs;
        }
        _mergeVecs();
        notifyListeners();
      }
    } else if (m.topic == Cfg.tReply) {
      final d = _json(s);
      _log(d is Map ? '${d['msg'] ?? s}' : s);
    }
  }

  // ---------------- Bluetooth ----------------
  Future<void> toggleBle() async {
    if (ble.connected) {
      await ble.disconnect();
      _log('Đã ngắt Bluetooth');
      return;
    }
    bleBusy = true;
    notifyListeners();
    final err = await ble.connect();
    bleBusy = false;
    if (err != null) _log(err);
    notifyListeners();
  }

  void _onBleState(String raw) {
    final i = BleInfo.parse(raw);
    door = i.door;
    wifiStopped = i.stopped;
    if (!mqttOn) {
      ssid = i.ssid;
      ip = i.ip;
    }
    _checkWifi();
    notifyListeners();
  }

  // ---------------- Gửi lệnh ----------------
  /// Trả về 'net' (Internet), 'ble' (Bluetooth) hoặc '' nếu không gửi được.
  Future<String> send(String cmd, {bool allowBle = true}) async {
    if (mqtt.connected && (espOnline || !(allowBle && ble.connected))) {
      mqtt.publish(Cfg.tCmd, cmd, qos1: !(cmd == 'CAM' || cmd == 'SEEN'));
      return 'net';
    }
    if (allowBle && ble.connected) {
      if (await ble.send(cmd)) return 'ble';
    }
    return '';
  }

  Future<void> setDoor(bool open) async {
    final w = await send(open ? 'OPEN' : 'CLOSE');
    _log(w.isNotEmpty
        ? '${open ? 'Mở' : 'Đóng'} cửa qua ${w == 'net' ? 'Internet' : 'Bluetooth'}'
        : 'Chưa nối được ESP32');
  }

  // ---------------- WiFi của ESP32 ----------------
  void _scanFail(String msg) {
    _scanTimer?.cancel();
    scanningWifi = false;
    scanNote = msg;
    _log(msg);
  }

  void _setNets(List<WifiNet> l) {
    _scanTimer?.cancel();
    scanningWifi = false;
    nets = l;
    scanNote = l.isEmpty ? 'Không thấy WiFi 2.4 GHz nào.' : 'Chọn WiFi:';
    notifyListeners();
  }

  Future<void> _scanViaBle() async {
    _log('Quét WiFi qua Bluetooth');
    final l = await ble.scanWifi();
    if (l == null) {
      _scanFail('Quét qua Bluetooth lỗi');
      return;
    }
    _setNets(l);
  }

  /// ESP32 online qua Internet thì quét qua Internet, không thì qua Bluetooth.
  Future<void> scanWifi() async {
    scanningWifi = true;
    scanNote = 'ESP32 đang quét, khoảng 3-5 giây...';
    notifyListeners();
    if (mqttOn) {
      mqtt.publish(Cfg.tCmd, 'SCAN');
      _log('Quét WiFi qua Internet');
      _scanTimer?.cancel();
      _scanTimer = Timer(const Duration(seconds: 15), () async {
        if (!scanningWifi) return;
        if (ble.connected && ble.hasScanChar) {
          _log('Không nhận được kết quả qua Internet, thử Bluetooth');
          await _scanViaBle();
        } else {
          _scanFail('Không nhận được kết quả quét qua Internet. Bấm quét lại, hoặc nối Bluetooth.');
        }
      });
      return;
    }
    if (ble.connected && ble.hasScanChar) {
      await _scanViaBle();
      return;
    }
    _scanFail(ble.connected
        ? 'ESP32 chưa có chức năng quét qua Bluetooth. Nạp lại code mới.'
        : 'Chưa nối được ESP32. ESP32 phải online qua Internet, hoặc bấm Kết nối Bluetooth.');
  }

  Future<void> sendWifi(String name, String pass) async {
    final s = name.trim();
    if (s.isEmpty) {
      _log('Chọn hoặc nhập tên WiFi');
      return;
    }
    final w = await send('WIFI:$s|$pass');
    if (w.isEmpty) {
      _log('Chưa nối được ESP32');
      return;
    }
    wantSsid = s;
    wifiStopped = false;
    _wantTimer?.cancel();
    _wantTimer = Timer(const Duration(seconds: 40), () {
      if (wantSsid.isEmpty) return;
      _events.add(UiEvent('Chưa kết nối được',
          'ESP32 không vào được WiFi "$wantSsid" sau 40 giây. Kiểm tra mật khẩu, hoặc mạng phải là 2.4 GHz.'));
      wantSsid = '';
      notifyListeners();
    });
    _log('Đã gửi WiFi "$s" qua ${w == 'net' ? 'Internet' : 'Bluetooth'}');
  }

  void _checkWifi() {
    if (wantSsid.isNotEmpty && ip.isNotEmpty && ssid == wantSsid) {
      _events.add(UiEvent('Kết nối thành công', 'ESP32 đã vào WiFi "$ssid" (IP $ip).'));
      wantSsid = '';
      _wantTimer?.cancel();
    }
  }

  /// ESP32 quên WiFi nhà. Qua Internet thì ESP32 rời Internet; qua Bluetooth thì Bluetooth vẫn nối.
  /// Dừng tự động thử nối WiFi nhà (hoặc thử lại). Đi qua Bluetooth vì lúc này ESP32 chưa online.
  Future<void> toggleWifiTry() async {
    final stop = !wifiStopped;
    wantSsid = '';
    _wantTimer?.cancel();
    String via = '';
    if (ble.connected && await ble.send(stop ? 'WIFISTOP' : 'WIFIGO')) {
      via = 'Bluetooth';
    } else if (await _httpPost(stop ? '/wifi/stop' : '/wifi/go')) {
      via = 'WiFi CuaThongMinh';
    }
    if (via.isEmpty) {
      _log('Chưa gửi được lệnh. Nối Bluetooth, hoặc nối điện thoại vào WiFi "CuaThongMinh" (mật khẩu 12345678) rồi bấm lại.');
    } else {
      wifiStopped = stop;
      _log('${stop ? 'Đã dừng thử kết nối WiFi' : 'Đã bảo thử kết nối lại WiFi'} (qua $via)');
    }
    notifyListeners();
  }

  /// Gửi lệnh trực tiếp tới ESP32 khi điện thoại đang nối WiFi CuaThongMinh (địa chỉ cố định 192.168.4.1).
  Future<bool> _httpPost(String path) async {
    final c = HttpClient()..connectionTimeout = const Duration(seconds: 3);
    try {
      final req = await c.postUrl(Uri.parse('http://192.168.4.1$path')).timeout(const Duration(seconds: 4));
      final res = await req.close().timeout(const Duration(seconds: 4));
      await res.drain<void>();
      return res.statusCode == 200;
    } catch (_) {
      return false;
    } finally {
      c.close(force: true);
    }
  }

  Future<void> resetWifi() async {
    final viaNet = mqttOn;
    wantSsid = '';
    wifiStopped = false;
    String w = '';
    if (viaNet) {
      mqtt.publish(Cfg.tCmd, 'WIFIRESET');
      w = 'net';
    } else if (ble.connected && await ble.send('WIFIRESET')) {
      w = 'ble';
    }
    if (w.isEmpty) {
      _log('Chưa nối được ESP32');
      return;
    }
    nets = [];
    scanNote = '';
    ssid = '';
    ip = '';
    if (w == 'net') espOnline = false;
    _log('Đã gửi lệnh reset WiFi qua ${w == 'net' ? 'Internet' : 'Bluetooth'}');
    _events.add(w == 'net'
        ? const UiEvent('Đã reset WiFi, đã ngắt kết nối',
            'ESP32 đã quên WiFi nhà và rời Internet. Muốn dùng lại từ xa: đứng gần cửa, bấm Kết nối Bluetooth, vào tab WiFi gửi lại WiFi nhà.')
        : const UiEvent('Đã reset WiFi',
            'ESP32 đã quên WiFi nhà, giờ chỉ dùng WiFi CuaThongMinh (192.168.4.1). Bluetooth vẫn đang nối.'));
  }
}
