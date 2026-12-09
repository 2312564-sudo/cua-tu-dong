import 'dart:convert';

import 'package:material_ui/material_ui.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:webview_flutter/webview_flutter.dart';

import '../controller.dart';

/// Quét mặt: nhúng trang web Vercel (cùng bộ nhận diện khuôn mặt như web).
/// Tự đưa tài khoản đã đăng nhập vào trang, nên không phải đăng nhập lần nữa.
class FacePage extends StatefulWidget {
  const FacePage(this.c, {required this.active, super.key});
  final AppController c;
  final bool active;

  @override
  State<FacePage> createState() => _FacePageState();
}

class _FacePageState extends State<FacePage> {
  final _url = TextEditingController();
  WebViewController? _wc;
  String _base = '';
  bool _injected = false;
  bool _started = false;
  bool _loading = true;
  String _err = '';

  @override
  void didUpdateWidget(FacePage old) {
    super.didUpdateWidget(old);
    if (widget.active && !_started && widget.c.webUrl.isNotEmpty) _start();
  }

  @override
  void initState() {
    super.initState();
    _url.text = widget.c.webUrl;
  }

  @override
  void dispose() {
    _url.dispose();
    super.dispose();
  }

  String _norm(String s) {
    var v = s.trim();
    if (v.isEmpty) return '';
    if (!v.startsWith('http')) v = 'https://$v';
    v = v.replaceAll(RegExp(r'/(index|login)\.html.*$'), '').replaceAll(RegExp(r'/+$'), '');
    return v;
  }

  Future<void> _save() async {
    final v = _norm(_url.text);
    if (v.isEmpty) return;
    await widget.c.saveWebUrl(v);
    _started = false;
    _start();
  }

  Future<void> _start() async {
    _started = true;
    _base = widget.c.webUrl;
    _injected = false;
    final st = await Permission.camera.request();
    if (!st.isGranted) {
      setState(() => _err = 'Chưa cấp quyền camera cho app. Vào Cài đặt > Ứng dụng > Cho phép Camera.');
      return;
    }
    final wc = WebViewController(
      onPermissionRequest: (r) => r.grant(),
    )
      ..setJavaScriptMode(JavaScriptMode.unrestricted)
      ..setNavigationDelegate(NavigationDelegate(
        onPageFinished: (url) async {
          if (!_injected && url.contains('login.html')) {
            _injected = true;
            final u = jsonEncode(widget.c.curUser);
            final p = jsonEncode(widget.c.curPass);
            await _wc!.runJavaScript(
                "try{localStorage.setItem('mq_user',$u);localStorage.setItem('mq_pass',$p);}catch(e){}location.replace('index.html?app=1');");
            return;
          }
          if (mounted) setState(() => _loading = false);
        },
        onWebResourceError: (e) {
          if (e.isForMainFrame ?? true) {
            if (mounted) setState(() => _err = 'Không mở được trang: ${e.description}');
          }
        },
      ))
      ..loadRequest(Uri.parse('$_base/login.html'));
    setState(() {
      _wc = wc;
      _err = '';
      _loading = true;
    });
  }

  @override
  Widget build(BuildContext context) {
    if (widget.c.webUrl.isEmpty || _wc == null) {
      return ListView(
        padding: const EdgeInsets.all(16),
        children: [
          const Text('Quét mặt mở cửa', style: TextStyle(fontSize: 20, fontWeight: FontWeight.w600)),
          const SizedBox(height: 8),
          const Text('Nhập địa chỉ trang web Vercel của bạn (ví dụ cua-tu-dong.vercel.app). '
              'App sẽ mở trang quét mặt ngay trong app, dùng camera điện thoại.'),
          const SizedBox(height: 12),
          TextField(
            controller: _url,
            keyboardType: TextInputType.url,
            decoration: const InputDecoration(border: OutlineInputBorder(), labelText: 'Địa chỉ trang web'),
            onSubmitted: (_) => _save(),
          ),
          const SizedBox(height: 12),
          FilledButton(onPressed: _save, child: const Text('Mở trang quét mặt')),
          if (_err.isNotEmpty) Padding(padding: const EdgeInsets.only(top: 12), child: Text(_err, style: const TextStyle(color: Colors.red))),
        ],
      );
    }
    return Stack(children: [
      WebViewWidget(controller: _wc!),
      if (_loading) const LinearProgressIndicator(),
      if (_err.isNotEmpty)
        Positioned(
          left: 8, right: 8, bottom: 8,
          child: Card(child: Padding(padding: const EdgeInsets.all(12), child: Text(_err))),
        ),
      Positioned(
        right: 8, top: 8,
        child: IconButton.filledTonal(
          tooltip: 'Đổi địa chỉ / tải lại',
          icon: const Icon(Icons.settings),
          onPressed: () => setState(() {
            _wc = null;
            _started = false;
          }),
        ),
      ),
    ]);
  }
}
