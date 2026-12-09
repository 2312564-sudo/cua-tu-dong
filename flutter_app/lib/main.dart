import 'dart:async';

import 'package:material_ui/material_ui.dart';

import 'controller.dart';
import 'pages/door_page.dart';
import 'pages/wifi_page.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  final c = AppController();
  await c.init();
  runApp(CuaApp(c));
}

class CuaApp extends StatelessWidget {
  const CuaApp(this.c, {super.key});
  final AppController c;

  @override
  Widget build(BuildContext context) {
    ThemeData theme(Brightness b) => ThemeData(
          colorScheme: ColorScheme.fromSeed(
            seedColor: const Color(0xFF2A5D8F),
            brightness: b,
          ),
        );
    return MaterialApp(
      title: 'Cửa thông minh',
      debugShowCheckedModeBanner: false,
      theme: theme(Brightness.light),
      darkTheme: theme(Brightness.dark),
      themeMode: ThemeMode.system,
      home: Shell(c),
    );
  }
}

class Shell extends StatefulWidget {
  const Shell(this.c, {super.key});
  final AppController c;

  @override
  State<Shell> createState() => _ShellState();
}

class _ShellState extends State<Shell> {
  int _tab = 0;
  StreamSubscription<UiEvent>? _sub;

  @override
  void initState() {
    super.initState();
    _sub = widget.c.events.listen(_show);
  }

  @override
  void dispose() {
    _sub?.cancel();
    super.dispose();
  }

  void _show(UiEvent e) {
    if (!mounted) return;
    showDialog<void>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(e.title),
        content: Text(e.text),
        actions: [TextButton(onPressed: () => Navigator.pop(ctx), child: const Text('Đóng'))],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('Cửa thông minh')),
      body: SafeArea(
        child: IndexedStack(
          index: _tab,
          children: [DoorPage(widget.c), WifiPage(widget.c)],
        ),
      ),
      bottomNavigationBar: NavigationBar(
        selectedIndex: _tab,
        onDestinationSelected: (i) => setState(() => _tab = i),
        destinations: const [
          NavigationDestination(
            icon: Icon(Icons.door_front_door_outlined),
            selectedIcon: Icon(Icons.door_front_door),
            label: 'Cửa',
          ),
          NavigationDestination(icon: Icon(Icons.wifi), label: 'WiFi'),
        ],
      ),
    );
  }
}
