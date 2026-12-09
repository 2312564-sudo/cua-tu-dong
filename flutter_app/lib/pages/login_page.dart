import 'package:material_ui/material_ui.dart';

import '../controller.dart';
import '../widgets.dart';

/// Trang đăng nhập riêng. Phải đăng nhập (tài khoản EMQX) mới vào được trang chủ,
/// nên cả Internet lẫn Bluetooth chỉ dùng được sau khi đăng nhập.
class LoginPage extends StatefulWidget {
  const LoginPage(this.c, {super.key});
  final AppController c;

  @override
  State<LoginPage> createState() => _LoginPageState();
}

class _LoginPageState extends State<LoginPage> {
  late final TextEditingController _user = TextEditingController(text: widget.c.savedUser);
  late final TextEditingController _pass = TextEditingController(text: widget.c.savedPass);
  late bool _remember = widget.c.remember;

  @override
  void dispose() {
    _user.dispose();
    _pass.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    return Scaffold(
      body: SafeArea(
        child: Center(
          child: SingleChildScrollView(
            padding: const EdgeInsets.all(20),
            child: ConstrainedBox(
              constraints: const BoxConstraints(maxWidth: 420),
              child: ListenableBuilder(
                listenable: widget.c,
                builder: (context, _) {
                  final c = widget.c;
                  return Column(
                    mainAxisSize: MainAxisSize.min,
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      Center(
                        child: ClipRRect(
                          borderRadius: BorderRadius.circular(20),
                          child: Image.asset('assets/logo.png', width: 88, height: 88),
                        ),
                      ),
                      const SizedBox(height: 8),
                      Text(
                        'Cửa thông minh',
                        textAlign: TextAlign.center,
                        style: theme.textTheme.headlineMedium?.copyWith(fontWeight: FontWeight.w600),
                      ),
                      const SizedBox(height: 4),
                      Text(
                        'Đăng nhập để vào trang điều khiển',
                        textAlign: TextAlign.center,
                        style: theme.textTheme.bodyMedium,
                      ),
                      const SizedBox(height: 16),
                      Section(
                        title: 'Đăng nhập (tài khoản EMQX)',
                        children: [
                          TextField(
                            controller: _user,
                            autocorrect: false,
                            enabled: !c.loggingIn,
                            decoration: const InputDecoration(labelText: 'Tên đăng nhập', border: OutlineInputBorder()),
                          ),
                          TextField(
                            controller: _pass,
                            obscureText: true,
                            enabled: !c.loggingIn,
                            onSubmitted: (_) => c.login(_user.text, _pass.text, _remember),
                            decoration: const InputDecoration(labelText: 'Mật khẩu', border: OutlineInputBorder()),
                          ),
                          CheckboxListTile(
                            contentPadding: EdgeInsets.zero,
                            controlAffinity: ListTileControlAffinity.leading,
                            value: _remember,
                            onChanged: c.loggingIn ? null : (v) => setState(() => _remember = v ?? false),
                            title: const Text('Nhớ đăng nhập trên máy này'),
                          ),
                          FilledButton(
                            onPressed: c.loggingIn ? null : () => c.login(_user.text, _pass.text, _remember),
                            child: Text(c.loggingIn ? 'Đang đăng nhập...' : 'Đăng nhập'),
                          ),
                          if (c.loginError.isNotEmpty) Text(c.loginError, style: const TextStyle(color: kBad)),
                        ],
                      ),
                      const SizedBox(height: 8),
                      Text(
                        'Phải đăng nhập mới dùng được cả Internet lẫn Bluetooth.',
                        textAlign: TextAlign.center,
                        style: theme.textTheme.bodySmall,
                      ),
                    ],
                  );
                },
              ),
            ),
          ),
        ),
      ),
    );
  }
}
