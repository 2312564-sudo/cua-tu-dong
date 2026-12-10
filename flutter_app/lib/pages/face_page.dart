import 'dart:async';
import 'dart:io';
import 'dart:math' as math;
import 'dart:typed_data';

import 'package:camera/camera.dart';
import 'package:face_detection_tflite/face_detection_tflite.dart';
import 'package:material_ui/material_ui.dart';

import '../controller.dart';
import '../models.dart';
import '../widgets.dart';

/// Quét mặt viết thẳng bằng Flutter: nhận diện ngay trên điện thoại (MobileFaceNet 192 số),
/// camera điện thoại chạy mượt theo tốc độ gốc, camera cửa (ESP32) lấy 1 ảnh/giây qua Internet.
/// Danh sách người dùng chung với web (lưu trên ESP32). Số liệu mặt của app lưu riêng (faces2).
class FacePage extends StatefulWidget {
  const FacePage(this.c, {required this.active, super.key});
  final AppController c;
  final bool active;

  @override
  State<FacePage> createState() => _FacePageState();
}

class _FacePageState extends State<FacePage> {
  static const double kThresh = 0.60; // độ giống tối thiểu (cosine)
  static const int kNeed = 3; // số lần liên tiếp nhận ra mới mở cửa
  static const int kCooldownMs = 8000;
  static const int kSamples = 5;

  FaceDetector? _det;
  bool _modelLoading = false;
  List<CameraDescription> _cams = [];
  String _sel = 'esp'; // 'esp' hoặc chỉ số camera điện thoại
  CameraController? _cc;
  Uint8List? _espFrame;
  Uint8List? _lastDone;
  StreamSubscription<Uint8List>? _fsub;

  String _mode = ''; // '' | 'scan' | 'reg'
  bool _looping = false;
  bool _wasActive = false;
  String _info = 'Chưa bắt đầu';
  Lv _lv = Lv.idle;

  final Map<String, int> _hits = {};
  int _lastUnlock = 0;
  int _lastSeen = 0;
  int _lastShot = 0;
  final List<List<double>> _samples = [];
  String _regName = '';
  String _regPin = '';

  @override
  void initState() {
    super.initState();
    if (widget.active) _onActive();
  }

  @override
  void didUpdateWidget(FacePage old) {
    super.didUpdateWidget(old);
    if (widget.active && !_wasActive) {
      _onActive();
    } else if (!widget.active && _wasActive) {
      _onInactive();
    }
  }

  @override
  void dispose() {
    _mode = '';
    _fsub?.cancel();
    _cc?.dispose();
    widget.c.stopEspCam();
    _det?.dispose();
    super.dispose();
  }

  void _say(String t, Lv l) {
    if (!mounted) return;
    setState(() {
      _info = t;
      _lv = l;
    });
  }

  Future<void> _onActive() async {
    _wasActive = true;
    if (_det == null && !_modelLoading) {
      _modelLoading = true;
      _say('Đang tải bộ nhận diện khuôn mặt...', Lv.warn);
      try {
        _det = await FaceDetector.create();
        _say('Sẵn sàng. Chọn camera rồi bấm Quét để mở', Lv.idle);
      } catch (e) {
        _say('Không tải được bộ nhận diện: $e', Lv.bad);
      }
      _modelLoading = false;
    }
    try {
      _cams = await availableCameras();
    } catch (_) {
      _cams = [];
    }
    if (mounted) setState(() {});
    await _openSel();
  }

  Future<void> _onInactive() async {
    _wasActive = false;
    _mode = '';
    await _closeCam();
    if (mounted) setState(() {});
  }

  Future<void> _closeCam() async {
    _fsub?.cancel();
    _fsub = null;
    widget.c.stopEspCam();
    final cc = _cc;
    _cc = null;
    await cc?.dispose();
  }

  Future<void> _openSel() async {
    await _closeCam();
    if (!mounted || !widget.active) return;
    if (_sel == 'esp') {
      _espFrame = null;
      _fsub = widget.c.frames.listen((b) {
        _espFrame = b;
        if (mounted) setState(() {});
      });
      widget.c.startEspCam();
      return;
    }
    final i = int.tryParse(_sel) ?? 0;
    if (i >= _cams.length) {
      _say('Không tìm thấy camera này', Lv.bad);
      return;
    }
    try {
      final cc = CameraController(_cams[i], ResolutionPreset.medium, enableAudio: false);
      await cc.initialize();
      try {
        await cc.setFlashMode(FlashMode.off);
      } catch (_) {}
      if (!mounted || !widget.active) {
        await cc.dispose();
        return;
      }
      _cc = cc;
      setState(() {});
    } catch (e) {
      _say('Không mở được camera (đã cấp quyền camera cho app chưa?): $e', Lv.bad);
    }
  }

  Future<void> _select(String v) async {
    final was = _mode;
    _mode = '';
    setState(() => _sel = v);
    await _openSel();
    if (was.isNotEmpty) {
      _mode = was;
      unawaited(_loop());
    }
  }

  // ---------------- vòng nhận diện ----------------
  Future<void> _loop() async {
    if (_looping) return;
    _looping = true;
    while (mounted && _mode.isNotEmpty && widget.active) {
      try {
        Uint8List? bytes;
        if (_sel == 'esp') {
          final f = _espFrame;
          if (f == null || identical(f, _lastDone)) {
            await Future<void>.delayed(const Duration(milliseconds: 150));
            continue;
          }
          _lastDone = f;
          bytes = f;
        } else {
          final cc = _cc;
          if (cc == null || !cc.value.isInitialized) {
            await Future<void>.delayed(const Duration(milliseconds: 200));
            continue;
          }
          final shot = await cc.takePicture();
          bytes = await shot.readAsBytes();
          try {
            await File(shot.path).delete();
          } catch (_) {}
        }
        await _process(bytes);
      } catch (e) {
        _say('Lỗi: $e', Lv.bad);
        await Future<void>.delayed(const Duration(milliseconds: 600));
      }
    }
    _looping = false;
  }

  List<double> _norm(List<double> v) {
    var s = 0.0;
    for (final x in v) {
      s += x * x;
    }
    s = math.sqrt(s);
    if (s == 0) return v;
    return [for (final x in v) x / s];
  }

  double _dot(List<double> a, List<double> b) {
    var s = 0.0;
    final n = math.min(a.length, b.length);
    for (var i = 0; i < n; i++) {
      s += a[i] * b[i];
    }
    return s;
  }

  List<double> _mean(List<List<double>> l) {
    final m = List<double>.filled(l.first.length, 0);
    for (final v in l) {
      for (var i = 0; i < m.length; i++) {
        m[i] += v[i];
      }
    }
    return _norm(m);
  }

  Future<void> _process(Uint8List bytes) async {
    final det = _det;
    if (det == null) {
      _say('Bộ nhận diện chưa sẵn sàng', Lv.warn);
      await Future<void>.delayed(const Duration(milliseconds: 300));
      return;
    }
    final faces = await det.detectFacesFromBytes(bytes, mode: FaceDetectionMode.full);
    if (!_mode.isNotEmpty) return;
    if (faces.isEmpty) {
      _hits.clear();
      _say(_mode == 'reg' ? 'Nhìn thẳng vào camera' : 'Không thấy mặt', Lv.idle);
      return;
    }
    final sorted = [...faces]..sort((a, b) => b.boundingBox.width.compareTo(a.boundingBox.width));
    final dynamic raw = await det.getFaceEmbedding(sorted.first, bytes);
    final emb = _norm(List<double>.from(raw as List));
    if (_mode.isEmpty) return;
    final now = DateTime.now().millisecondsSinceEpoch;

    if (_mode == 'reg') {
      if (_samples.length < kSamples && now - _lastShot > 900) {
        _samples.add(emb);
        _lastShot = now;
        _say('Đã chụp ${_samples.length}/$kSamples. Nghiêng đầu nhẹ', Lv.warn);
        if (_samples.length >= kSamples) await _finishReg();
      }
      return;
    }

    final c = widget.c;
    if (c.faceVecs.isEmpty) {
      _say('Chưa có mặt nào trên app. Bấm Đăng ký mặt', Lv.warn);
      return;
    }
    String? best;
    var bestS = -1.0;
    c.faceVecs.forEach((name, vs) {
      for (final v in vs) {
        final s = _dot(emb, v);
        if (s > bestS) {
          bestS = s;
          best = name;
        }
      }
    });
    final who = best;
    if (who != null && bestS >= kThresh) {
      _hits.removeWhere((k, _) => k != who);
      _hits[who] = (_hits[who] ?? 0) + 1;
      if (now - _lastSeen > 1000) {
        _lastSeen = now;
        c.seenFace();
      }
      _say('Nhận ra $who (${(bestS * 100).round()}%)', Lv.ok);
      if ((_hits[who] ?? 0) >= kNeed && now - _lastUnlock > kCooldownMs) {
        _hits.clear();
        _lastUnlock = now;
        await c.unlockFace(who);
        _say('Xin chào $who. Đang mở cửa...', Lv.ok);
      }
    } else {
      _hits.clear();
      _say('Không nhận ra gương mặt này', Lv.bad);
    }
  }

  Future<void> _finishReg() async {
    final s = _samples;
    final vecs = <List<double>>[_mean(s), s.first, s[kSamples ~/ 2]];
    _mode = '';
    final err = widget.c.registerFace(_regPin, _regName, vecs);
    if (err.isNotEmpty) {
      _say('Đã lưu "$_regName" trên điện thoại, quét được ngay. Chưa gửi lên ESP32: $err', Lv.warn);
    } else {
      _say('Đã lưu "$_regName" trên điện thoại và gửi lên ESP32. Nếu sai PIN, ESP32 sẽ báo ở nhật ký tab Cửa.', Lv.ok);
    }
    _regPin = '';
    if (mounted) setState(() {});
  }

  // ---------------- giao diện ----------------
  Future<(String, String)?> _ask({required bool needName, String? title}) async {
    final n = TextEditingController();
    final p = TextEditingController();
    final ok = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(title ?? (needName ? 'Đăng ký mặt' : 'Xóa người này')),
        content: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            if (needName) TextField(controller: n, decoration: const InputDecoration(labelText: 'Tên người')),
            TextField(
              controller: p,
              obscureText: true,
              keyboardType: TextInputType.number,
              decoration: const InputDecoration(labelText: 'Mã PIN quản trị'),
            ),
          ],
        ),
        actions: [
          TextButton(onPressed: () => Navigator.pop(ctx, false), child: const Text('Hủy')),
          FilledButton(onPressed: () => Navigator.pop(ctx, true), child: const Text('Tiếp tục')),
        ],
      ),
    );
    if (ok != true) return null;
    return (n.text.trim(), p.text.trim());
  }

  void _toggleScan() {
    if (_mode == 'scan') {
      _mode = '';
      _say('Đã dừng quét', Lv.idle);
    } else {
      if (!widget.c.canSend) {
        _say('Chưa nối được ESP32 (Internet hoặc Bluetooth)', Lv.bad);
        return;
      }
      _hits.clear();
      _mode = 'scan';
      _say('Đang quét... nhìn vào camera', Lv.warn);
      unawaited(_loop());
    }
    setState(() {});
  }

  Future<void> _startReg() async {
    final r = await _ask(needName: true);
    if (r == null) return;
    if (r.$1.isEmpty) {
      _say('Nhập tên trước khi đăng ký', Lv.bad);
      return;
    }
    _regName = r.$1;
    _regPin = r.$2;
    _samples.clear();
    _lastShot = 0;
    _mode = 'reg';
    _say('Nhìn vào camera. App tự chụp $kSamples mẫu', Lv.warn);
    setState(() {});
    unawaited(_loop());
  }

  Future<void> _delete(String name) async {
    final r = await _ask(needName: false, title: 'Xóa "$name"?');
    if (r == null) return;
    final err = widget.c.deleteFace(r.$2, name);
    _say(err.isEmpty ? 'Đã xóa "$name"' : err, err.isEmpty ? Lv.ok : Lv.warn);
  }

  String _camLabel(int i) {
    final d = _cams[i];
    final side = d.lensDirection == CameraLensDirection.front
        ? 'trước'
        : d.lensDirection == CameraLensDirection.back
            ? 'sau'
            : 'ngoài';
    return 'Camera $side (${i + 1})';
  }

  Widget _preview() {
    Widget child;
    final cc = _cc;
    if (_sel == 'esp') {
      final f = _espFrame;
      child = f == null
          ? const Center(child: Text('Chờ ảnh từ camera cửa...', style: TextStyle(color: Colors.white70)))
          : Image.memory(f, gaplessPlayback: true, fit: BoxFit.contain);
    } else if (cc != null && cc.value.isInitialized) {
      child = Center(child: CameraPreview(cc)); // CameraPreview tự tính tỷ lệ theo chiều xoay, không bọc thêm AspectRatio
    } else {
      child = const Center(child: Text('Đang mở camera...', style: TextStyle(color: Colors.white70)));
    }
    return SizedBox(
      height: 360,
      child: ClipRRect(borderRadius: BorderRadius.circular(12), child: ColoredBox(color: Colors.black, child: child)),
    );
  }

  @override
  Widget build(BuildContext context) {
    final c = widget.c;
    return ListenableBuilder(
      listenable: c,
      builder: (context, _) {
        final names = c.allFaceNames;
        return ListView(
          padding: const EdgeInsets.all(12),
          children: [
            Section(title: 'Quét mặt', children: [
              _preview(),
              Row(children: [
                Expanded(
                  child: DropdownButton<String>(
                    isExpanded: true,
                    value: _sel,
                    items: [
                      const DropdownMenuItem(value: 'esp', child: Text('Camera cửa (ESP32)')),
                      for (var i = 0; i < _cams.length; i++) DropdownMenuItem(value: '$i', child: Text(_camLabel(i))),
                    ],
                    onChanged: (v) {
                      if (v != null && v != _sel) _select(v);
                    },
                  ),
                ),
                TextButton(
                  onPressed: () async {
                    try {
                      _cams = await availableCameras();
                    } catch (_) {}
                    if (mounted) setState(() {});
                  },
                  child: const Text('Tìm camera'),
                ),
              ]),
              StatusRow(_info, _lv),
              Row(children: [
                Expanded(
                  child: FilledButton(
                    onPressed: _mode == 'reg' ? null : _toggleScan,
                    child: Text(_mode == 'scan' ? 'Dừng quét' : 'Quét để mở'),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: FilledButton.tonal(
                    onPressed: _mode == 'reg' ? null : _startReg,
                    child: const Text('Đăng ký mặt'),
                  ),
                ),
              ]),
              Text(
                _sel == 'esp'
                    ? 'Camera cửa: 1 ảnh mỗi giây qua Internet.'
                    : 'Camera điện thoại: hình mượt theo camera, nhận diện khoảng 1 đến 2 lần mỗi giây.',
                style: Theme.of(context).textTheme.bodySmall,
              ),
            ]),
            Section(title: 'Đã đăng ký (dùng chung với web)', children: [
              if (names.isEmpty) const Text('Chưa có ai. Cần đăng nhập Internet để xem danh sách.'),
              for (final n in names)
                Row(children: [
                  Expanded(
                    child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                      Text(n, style: const TextStyle(fontWeight: FontWeight.w600)),
                      Text(
                        c.faceVecs.containsKey(n) ? 'Đã có mặt trên app' : 'Chưa có mặt trên app, bấm Đăng ký mặt',
                        style: Theme.of(context).textTheme.bodySmall,
                      ),
                    ]),
                  ),
                  TextButton(onPressed: () => _delete(n), child: const Text('Xóa')),
                ]),
            ]),
          ],
        );
      },
    );
  }
}
