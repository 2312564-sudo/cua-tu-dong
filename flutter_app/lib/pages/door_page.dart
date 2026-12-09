import 'package:material_ui/material_ui.dart';

import '../controller.dart';
import '../models.dart';
import '../widgets.dart';

class DoorPage extends StatelessWidget {
  const DoorPage(this.c, {super.key});
  final AppController c;

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: c,
      builder: (context, _) {
        final theme = Theme.of(context);
        return ListView(
          padding: const EdgeInsets.all(14),
          children: [
            Section(
              title: 'Kết nối',
              children: [
                StatusRow(
                  c.netUp
                      ? 'Internet (EMQX): đã đăng nhập'
                      : c.loggingIn
                          ? 'Internet (EMQX): đang đăng nhập...'
                          : 'Internet (EMQX): chưa đăng nhập',
                  c.netUp ? Lv.ok : (c.loggingIn ? Lv.warn : Lv.bad),
                ),
                StatusRow(
                  !c.netUp
                      ? 'ESP32: chưa rõ'
                      : c.espOnline
                          ? 'ESP32 online${c.ssid.isNotEmpty ? ', WiFi "${c.ssid}"' : ''}${c.ip.isNotEmpty ? ' (${c.ip})' : ''}'
                          : 'ESP32 offline qua Internet (mất điện hoặc mất mạng)',
                  !c.netUp ? Lv.idle : (c.espOnline ? Lv.ok : Lv.bad),
                ),
                StatusRow(
                  c.bleUp
                      ? 'Bluetooth: đã nối'
                      : c.bleBusy
                          ? 'Bluetooth: đang nối...'
                          : 'Bluetooth: chưa nối',
                  c.bleUp ? Lv.ok : (c.bleBusy ? Lv.warn : Lv.bad),
                ),
                OutlinedButton(
                  onPressed: c.bleBusy ? null : c.toggleBle,
                  child: Text(c.bleUp ? 'Ngắt Bluetooth' : 'Kết nối Bluetooth'),
                ),
                TextButton(onPressed: c.logout, child: const Text('Đăng xuất')),
              ],
            ),
            Section(
              title: 'Trạng thái cửa',
              children: [
                Text(
                  c.doorText,
                  textAlign: TextAlign.center,
                  style: theme.textTheme.headlineMedium?.copyWith(fontWeight: FontWeight.w600),
                ),
                Row(
                  children: [
                    Expanded(
                      child: FilledButton(
                        style: FilledButton.styleFrom(
                          backgroundColor: kOk,
                          padding: const EdgeInsets.symmetric(vertical: 16),
                        ),
                        onPressed: c.canSend ? () => c.setDoor(true) : null,
                        child: const Text('Mở cửa'),
                      ),
                    ),
                    const SizedBox(width: 10),
                    Expanded(
                      child: FilledButton(
                        style: FilledButton.styleFrom(
                          backgroundColor: kBad,
                          padding: const EdgeInsets.symmetric(vertical: 16),
                        ),
                        onPressed: c.canSend ? () => c.setDoor(false) : null,
                        child: const Text('Đóng cửa'),
                      ),
                    ),
                  ],
                ),
                Text(c.via, style: theme.textTheme.bodySmall),
              ],
            ),
            Section(
              title: 'Nhật ký',
              children: [
                SelectableText(
                  c.logs.isEmpty ? '(chưa có)' : c.logs.take(15).join('\n'),
                  style: const TextStyle(fontFamily: 'monospace', fontSize: 12),
                ),
              ],
            ),
          ],
        );
      },
    );
  }
}
