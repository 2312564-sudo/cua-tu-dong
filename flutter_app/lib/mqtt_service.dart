import 'dart:async';
import 'dart:convert';
import 'dart:typed_data';

import 'package:mqtt_client/mqtt_client.dart';
import 'package:mqtt_client/mqtt_server_client.dart';

import 'config.dart';

class MqttMsg {
  MqttMsg(this.topic, this.bytes);
  final String topic;
  final Uint8List bytes;
  String get text => utf8.decode(bytes, allowMalformed: true);
}

/// Kết nối EMQX Cloud qua TLS (cổng 8883). Chứng chỉ máy chủ được kiểm tra bằng
/// kho chứng chỉ của Android (khác ESP32 đang dùng setInsecure).
class MqttService {
  MqttServerClient? _c;
  StreamSubscription<List<MqttReceivedMessage<MqttMessage>>>? _sub;
  final StreamController<MqttMsg> _msgs = StreamController<MqttMsg>.broadcast();

  /// Gọi khi trạng thái kết nối đổi (true = đã nối).
  void Function(bool up)? onConnection;

  Stream<MqttMsg> get messages => _msgs.stream;

  bool get connected =>
      _c?.connectionStatus?.state == MqttConnectionState.connected;

  /// Trả về null nếu thành công, ngược lại là câu báo lỗi để hiện cho người dùng.
  Future<String?> connect(String user, String pass) async {
    disconnect();
    final id = 'app-${DateTime.now().millisecondsSinceEpoch.toRadixString(16)}';
    final c = MqttServerClient.withPort(Cfg.mqttHost, id, Cfg.mqttPort);
    c.secure = true;
    c.keepAlivePeriod = 30;
    c.connectTimeoutPeriod = 8000;
    c.autoReconnect = true;
    c.resubscribeOnAutoReconnect = true;
    c.logging(on: false);
    c.setProtocolV311();
    c.connectionMessage =
        MqttConnectMessage().withClientIdentifier(id).startClean();
    c.onConnected = () => onConnection?.call(true);
    c.onDisconnected = () => onConnection?.call(false);
    c.onAutoReconnect = () => onConnection?.call(false);
    c.onAutoReconnected = () => onConnection?.call(true);
    _c = c;

    const authMsg = 'Sai tên đăng nhập hoặc mật khẩu';
    try {
      await c.connect(user, pass);
    } catch (e) {
      final s = '$e';
      c.disconnect();
      _c = null;
      if (s.contains('badUsernameOrPassword') || s.contains('notAuthorized')) {
        return authMsg;
      }
      return 'Không kết nối được EMQX. Kiểm tra Internet.';
    }

    final st = c.connectionStatus;
    if (st == null || st.state != MqttConnectionState.connected) {
      final code = st?.returnCode;
      c.disconnect();
      _c = null;
      if (code == MqttConnectReturnCode.badUsernameOrPassword ||
          code == MqttConnectReturnCode.notAuthorized) {
        return authMsg;
      }
      return 'Không kết nối được EMQX';
    }

    _sub = c.updates!.listen(_onUpdates);
    return null;
  }

  void _onUpdates(List<MqttReceivedMessage<MqttMessage>> list) {
    for (final m in list) {
      final p = m.payload;
      if (p is MqttPublishMessage) {
        _msgs.add(MqttMsg(m.topic, Uint8List.fromList(p.payload.message)));
      }
    }
  }

  void subscribe(Iterable<String> topics) {
    for (final t in topics) {
      _c?.subscribe(t, MqttQos.atMostOnce);
    }
  }

  void unsubscribe(Iterable<String> topics) {
    for (final t in topics) {
      _c?.unsubscribe(t);
    }
  }

  /// qos1 = true: đảm bảo ESP32 nhận ít nhất một lần (lệnh cửa, WiFi...).
  void publish(String topic, String text, {bool qos1 = true}) {
    final c = _c;
    if (c == null || !connected) return;
    final b = MqttClientPayloadBuilder()..addUTF8String(text);
    c.publishMessage(
      topic,
      qos1 ? MqttQos.atLeastOnce : MqttQos.atMostOnce,
      b.payload!,
    );
  }

  void disconnect() {
    _sub?.cancel();
    _sub = null;
    _c?.disconnect();
    _c = null;
  }
}
