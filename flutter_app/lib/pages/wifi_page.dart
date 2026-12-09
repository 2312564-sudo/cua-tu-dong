import 'package:material_ui/material_ui.dart';

import '../controller.dart';
import '../widgets.dart';

class WifiPage extends StatefulWidget {
  const WifiPage(this.c, {super.key});
  final AppController c;

  @override
  State<WifiPage> createState() => _WifiPageState();
}

class _WifiPageState extends State<WifiPage> {
  final _ssid = TextEditingController();
  final _pass = TextEditingController();

  @override
  void dispose() {
    _ssid.dispose();
    _pass.dispose();
    super.dispose();
  }

  Future<void> _reset() async {
    final c = widget.c;
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Reset WiFi?'),
        content: Text(
          'ESP32 sẽ quên WiFi nhà và chỉ dùng WiFi mặc định CuaThongMinh.'
          '${c.mqttOn ? '\n\nĐang điều khiển qua Internet: sau khi reset ESP32 sẽ ngắt Internet, app mất kết nối tới ESP32 cho tới khi cài lại WiFi nhà (đứng gần cửa, dùng Bluetooth).' : ''}',
        ),
        actions: [
          TextButton(onPressed: () => Navigator.pop(ctx, false), child: const Text('Hủy')),
          FilledButton(onPressed: () => Navigator.pop(ctx, true), child: const Text('Tiếp tục')),
        ],
      ),
    );
    if (ok == true) {
      await c.resetWifi();
      if (mounted) _ssid.clear();
    }
  }

  @override
  Widget build(BuildContext context) {
    final c = widget.c;
    return ListenableBuilder(
      listenable: c,
      builder: (context, _) {
        final theme = Theme.of(context);
        return ListView(
          padding: const EdgeInsets.all(14),
          children: [
            Section(
              title: 'WiFi của ESP32',
              children: [
                StatusRow(c.wifiText, c.wifiLevel),
                FilledButton(
                  onPressed: (c.canSend && !c.scanningWifi) ? c.scanWifi : null,
                  child: Text(c.scanningWifi ? 'Đang quét...' : 'Quét WiFi xung quanh ESP32'),
                ),
                if (c.scanNote.isNotEmpty) Text(c.scanNote, style: theme.textTheme.bodySmall),
                for (final n in c.nets)
                  Card(
                    margin: EdgeInsets.zero,
                    color: theme.colorScheme.surfaceContainerHighest,
                    child: ListTile(
                      dense: true,
                      leading: Icon(n.locked ? Icons.lock_outline : Icons.lock_open),
                      title: Text(n.ssid),
                      trailing: Text('${n.strength}\n${n.rssi} dBm', textAlign: TextAlign.end, style: theme.textTheme.bodySmall),
                      onTap: () {
                        _ssid.text = n.ssid;
                        _pass.clear();
                      },
                    ),
                  ),
                TextField(
                  controller: _ssid,
                  autocorrect: false,
                  decoration: const InputDecoration(labelText: 'Tên WiFi', border: OutlineInputBorder()),
                ),
                TextField(
                  controller: _pass,
                  obscureText: true,
                  decoration: const InputDecoration(labelText: 'Mật khẩu WiFi', border: OutlineInputBorder()),
                ),
                FilledButton(
                  style: FilledButton.styleFrom(backgroundColor: kOk),
                  onPressed: c.canSend
                      ? () async {
                          await c.sendWifi(_ssid.text, _pass.text);
                          if (mounted) _pass.clear();
                        }
                      : null,
                  child: const Text('Gửi WiFi cho ESP32'),
                ),
                Text('ESP32 chỉ dùng được WiFi 2.4 GHz.', style: theme.textTheme.bodySmall),
                if (c.showStopWifi) ...[
                  FilledButton(
                    style: FilledButton.styleFrom(backgroundColor: kWarn),
                    onPressed: c.toggleWifiTry,
                    child: Text(c.wifiStopped
                        ? 'Thử kết nối lại "${c.ssid}"'
                        : 'Dừng thử kết nối "${c.ssid}"'),
                  ),
                  Text(
                    'ESP32 chưa lên Internet nên lệnh đi qua Bluetooth (đứng gần cửa) hoặc qua WiFi CuaThongMinh (mật khẩu 12345678).',
                    style: theme.textTheme.bodySmall,
                  ),
                ],
                FilledButton(
                  style: FilledButton.styleFrom(backgroundColor: kBad),
                  onPressed: c.canSend ? _reset : null,
                  child: const Text('Reset WiFi (về WiFi mặc định CuaThongMinh)'),
                ),
                Text(
                  'ESP32 quên WiFi nhà, chỉ còn phát WiFi CuaThongMinh (mật khẩu 12345678). '
                  'Reset qua Internet thì ESP32 rời Internet, muốn dùng lại phải đứng gần cửa cài lại WiFi bằng Bluetooth.',
                  style: theme.textTheme.bodySmall,
                ),
              ],
            ),
          ],
        );
      },
    );
  }
}
