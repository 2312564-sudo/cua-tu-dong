import 'dart:convert';

import 'package:flutter/services.dart' show rootBundle;
import 'package:material_ui/material_ui.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:webview_flutter/webview_flutter.dart';

import '../controller.dart';

/// Quét mặt ngay trong app: trang quét mặt được đóng gói sẵn trong app (assets/face.html),
/// không cần mở trang web Vercel. Tài khoản đã đăng nhập trong app được dùng luôn.
/// Chọn camera: camera cửa (ESP32), camera điện thoại hoặc từng camera tìm thấy trên máy.
class FacePage extends StatefulWidget {
  const FacePage(this.c, {required this.active, super.key});
  final AppController c;
  final bool active;

  @override
  State<FacePage> createState() => _FacePageState();
}

class _FacePageState extends State<FacePage> {
  WebViewController? _wc;
  bool _started = false;
  bool _loading = true;
  String _err = '';

  @override
  void didUpdateWidget(FacePage old) {
    super.didUpdateWidget(old);
    if (widget.active && !_started) _start();
  }

  // Chỉ giữ phần quét mặt: ẩn tiêu đề, thẻ kết nối, thanh tab, các tab khác (app đã có sẵn).
  static const _css = 'main>div:first-child{display:none!important}'
      'main>.card:not(#pFace){display:none!important}'
      '.tabs{display:none!important}body{padding-top:0!important}';

  Future<void> _start() async {
    _started = true;
    final st = await Permission.camera.request();
    if (!st.isGranted) {
      if (mounted) setState(() => _err = 'Chưa cấp quyền camera cho app. Vào Cài đặt > Ứng dụng > Cửa thông minh > Quyền để bật Camera.');
      _started = false;
      return;
    }
    var html = await rootBundle.loadString('assets/face.html');
    final u = jsonEncode(widget.c.curUser);
    final p = jsonEncode(widget.c.curPass);
    html = html
        .replaceAll("location.replace('login.html')", 'void 0')
        .replaceFirst('<head>', '<head><script>try{localStorage.setItem("mq_user",$u);localStorage.setItem("mq_pass",$p)}catch(e){}</script>')
        .replaceFirst('</style>', '$_css</style>');
    final wc = WebViewController(onPermissionRequest: (r) => r.grant())
      ..setJavaScriptMode(JavaScriptMode.unrestricted)
      ..setNavigationDelegate(NavigationDelegate(
        onPageFinished: (_) async {
          try {
            await _wc?.runJavaScript("if(typeof tab==='function')tab('Face')");
          } catch (_) {}
          if (mounted) setState(() => _loading = false);
        },
        onWebResourceError: (e) {
          if ((e.isForMainFrame ?? true) && mounted) {
            setState(() => _err = 'Không tải được bộ nhận diện mặt (cần Internet): ${e.description}');
          }
        },
      ));
    await wc.loadHtmlString(html, baseUrl: 'https://cuathongminh.app/');
    if (!mounted) return;
    setState(() {
      _wc = wc;
      _err = '';
      _loading = true;
    });
  }

  @override
  Widget build(BuildContext context) {
    if (_wc == null) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(mainAxisSize: MainAxisSize.min, children: [
            if (_err.isEmpty)
              const CircularProgressIndicator()
            else ...[
              Text(_err, textAlign: TextAlign.center),
              const SizedBox(height: 12),
              FilledButton(onPressed: _start, child: const Text('Thử lại')),
            ],
          ]),
        ),
      );
    }
    return Stack(children: [
      WebViewWidget(controller: _wc!),
      if (_loading) const LinearProgressIndicator(),
      if (_err.isNotEmpty)
        Positioned(left: 8, right: 8, bottom: 8, child: Card(child: Padding(padding: const EdgeInsets.all(12), child: Text(_err)))),
    ]);
  }
}
