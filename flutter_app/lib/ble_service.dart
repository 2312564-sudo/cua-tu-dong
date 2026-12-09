import 'dart:async';
import 'dart:convert';
import 'dart:io' show Platform;

import 'package:flutter_blue_plus/flutter_blue_plus.dart';

import 'config.dart';
import 'models.dart';

/// Bluetooth BLE tới ESP32 "CuaThongMinh-BLE".
/// Ghi lệnh vào characteristic CMD, nhận trạng thái ở STATE, danh sách WiFi ở SCAN.
class BleService {
  BluetoothDevice? _dev;
  BluetoothCharacteristic? _cmd;
  BluetoothCharacteristic? _scan;
  StreamSubscription<List<int>>? _stSub;
  StreamSubscription<List<int>>? _scanSub;
  StreamSubscription<BluetoothConnectionState>? _connSub;
  Completer<void>? _scanWait;
  bool _connected = false;
  bool _manual = false;
  int _retry = 0;

  /// Nhận chuỗi trạng thái, ví dụ "MO;WIFI=192.168.1.5;SSID=Nha"
  void Function(String raw)? onState;

  /// Gọi khi kết nối Bluetooth đổi (true = đã nối).
  void Function(bool up)? onConnection;

  bool get connected => _connected;
  bool get hasScanChar => _scan != null;

  /// Trả về null nếu thành công, ngược lại là câu báo lỗi.
  Future<String?> connect() async {
    _manual = false;
    _retry = 0;
    try {
      if (!await FlutterBluePlus.isSupported) {
        return 'Thiết bị không hỗ trợ Bluetooth';
      }
      if (Platform.isAndroid) {
        try {
          await FlutterBluePlus.turnOn();
        } catch (_) {}
      }
      await FlutterBluePlus.adapterState
          .where((s) => s == BluetoothAdapterState.on)
          .first
          .timeout(const Duration(seconds: 10));
      final dev = await _find();
      if (dev == null) {
        return 'Không thấy ${Cfg.bleName}. Đứng gần cửa rồi thử lại.';
      }
      await _open(dev);
      return null;
    } on TimeoutException {
      return 'Hãy bật Bluetooth rồi thử lại.';
    } catch (e) {
      return 'Không nối được Bluetooth: $e';
    }
  }

  Future<BluetoothDevice?> _find() async {
    final done = Completer<BluetoothDevice?>();
    final sub = FlutterBluePlus.onScanResults.listen((list) {
      if (list.isNotEmpty && !done.isCompleted) done.complete(list.last.device);
    });
    try {
      await FlutterBluePlus.startScan(
        withServices: [Guid(Cfg.bleSvc)],
        timeout: const Duration(seconds: 10),
      );
      FlutterBluePlus.isScanning.where((v) => v == false).first.then((_) {
        if (!done.isCompleted) done.complete(null);
      });
      return await done.future;
    } finally {
      await sub.cancel();
      await FlutterBluePlus.stopScan();
    }
  }

  Future<void> _open(BluetoothDevice dev) async {
    _dev = dev;
    _connSub?.cancel();
    _connSub = dev.connectionState.listen((s) {
      // Luồng này phát trạng thái hiện tại ngay khi nghe, nên chỉ xử lý khi đã từng nối xong.
      if (s == BluetoothConnectionState.disconnected && _connected) _onLost();
    });

    // Gói license: dùng cá nhân / học tập là miễn phí (License.nonprofit).
    await dev.connect(license: License.nonprofit);
    final services = await dev.discoverServices();

    BluetoothService? found;
    for (final s in services) {
      if (s.uuid == Guid(Cfg.bleSvc)) found = s;
    }
    if (found == null) throw Exception('Không thấy dịch vụ cửa thông minh');
    final BluetoothService service = found;

    BluetoothCharacteristic? pick(String uuid) {
      for (final c in service.characteristics) {
        if (c.uuid == Guid(uuid)) return c;
      }
      return null;
    }

    final cmd = pick(Cfg.bleCmd);
    final state = pick(Cfg.bleState);
    if (cmd == null || state == null) throw Exception('Thiếu đặc tính BLE');
    _cmd = cmd;
    _scan = pick(Cfg.bleScan);

    _stSub?.cancel();
    _stSub = state.onValueReceived
        .listen((v) => onState?.call(utf8.decode(v, allowMalformed: true)));
    await state.setNotifyValue(true);

    final scan = _scan;
    if (scan != null) {
      _scanSub?.cancel();
      _scanSub = scan.onValueReceived.listen((_) {
        final w = _scanWait;
        if (w != null && !w.isCompleted) w.complete();
      });
      try {
        await scan.setNotifyValue(true);
      } catch (_) {
        _scan = null;
      }
    }

    final first = await state.read();
    onState?.call(utf8.decode(first, allowMalformed: true));
    _connected = true;
    _retry = 0;
    onConnection?.call(true);
  }

  void _onLost() {
    _connected = false;
    _cmd = null;
    _scan = null;
    onConnection?.call(false);
    if (!_manual) _reconnect();
  }

  /// Mất Bluetooth ngoài ý muốn: tự nối lại tối đa 5 lần, cách nhau 2 giây.
  Future<void> _reconnect() async {
    final dev = _dev;
    if (dev == null) return;
    while (!_connected && !_manual && _retry < 5) {
      _retry++;
      await Future<void>.delayed(const Duration(seconds: 2));
      if (_manual || _connected) return;
      try {
        await _open(dev);
        return;
      } catch (_) {}
    }
  }

  Future<void> disconnect() async {
    _manual = true;
    _connected = false;
    _cmd = null;
    _scan = null;
    final d = _dev;
    if (d != null) {
      try {
        await d.disconnect();
      } catch (_) {}
    }
    onConnection?.call(false);
  }

  Future<bool> send(String cmd) async {
    final c = _cmd;
    if (c == null || !_connected) return false;
    try {
      await c.write(utf8.encode(cmd), allowLongWrite: true);
      return true;
    } catch (_) {
      return false;
    }
  }

  /// Quét WiFi qua Bluetooth: gửi SCAN, đợi ESP32 báo xong (tối đa 10 giây) rồi đọc danh sách.
  Future<List<WifiNet>?> scanWifi() async {
    final c = _cmd;
    final s = _scan;
    if (c == null || s == null || !_connected) return null;
    try {
      final done = Completer<void>();
      _scanWait = done;
      await c.write(utf8.encode('SCAN'));
      await done.future.timeout(const Duration(seconds: 10), onTimeout: () {});
      _scanWait = null;
      final v = await s.read();
      return parseWifiText(utf8.decode(v, allowMalformed: true));
    } catch (_) {
      _scanWait = null;
      return null;
    }
  }
}
