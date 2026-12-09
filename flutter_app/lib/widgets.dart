import 'package:material_ui/material_ui.dart';

import 'models.dart';

const kOk = Color(0xFF1F7A55);
const kBad = Color(0xFFA8432D);
const kWarn = Color(0xFFB07D10);

Color levelColor(BuildContext context, Lv lv) {
  switch (lv) {
    case Lv.ok:
      return kOk;
    case Lv.bad:
      return kBad;
    case Lv.warn:
      return kWarn;
    case Lv.idle:
      return Theme.of(context).colorScheme.outline;
  }
}

/// Một dòng trạng thái: chấm tròn màu + chữ.
class StatusRow extends StatelessWidget {
  const StatusRow(this.text, this.level, {super.key});
  final String text;
  final Lv level;

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        Container(
          width: 10,
          height: 10,
          decoration: BoxDecoration(color: levelColor(context, level), shape: BoxShape.circle),
        ),
        const SizedBox(width: 10),
        Expanded(child: Text(text)),
      ],
    );
  }
}

/// Thẻ có tiêu đề nhỏ viết hoa, các phần tử xếp dọc cách đều.
class Section extends StatelessWidget {
  const Section({super.key, required this.title, required this.children});
  final String title;
  final List<Widget> children;

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context);
    return Card(
      margin: const EdgeInsets.only(bottom: 12),
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Text(
              title.toUpperCase(),
              style: t.textTheme.labelSmall?.copyWith(letterSpacing: 0.8, color: t.colorScheme.outline),
            ),
            for (final w in children) ...[const SizedBox(height: 10), w],
          ],
        ),
      ),
    );
  }
}
