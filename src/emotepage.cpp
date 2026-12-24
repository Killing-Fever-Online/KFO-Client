#include "emotepage.h"

#include <QSet>

namespace EmotePage {

QVector<Sprite> spritesToWarm(const QStringList &emotes,
                              const QStringList &preanims)
{
  QVector<Sprite> sprites;
  QSet<QString> seen;
  const auto add = [&sprites, &seen](const QString &filename, bool preanim) {
    const QString key =
        (preanim ? QStringLiteral("pre|") : QStringLiteral("emote|")) + filename;
    if (seen.contains(key)) {
      return;
    }
    seen.insert(key);
    sprites.append({filename, preanim});
  };

  const int count = static_cast<int>(qMax(emotes.size(), preanims.size()));
  for (int i = 0; i < count; ++i) {
    const QString emote = emotes.value(i);
    if (!emote.isEmpty() && emote != QLatin1String("-")) {
      add(QStringLiteral("(a)") + emote, false);
      add(QStringLiteral("(b)") + emote, false);
    }
    const QString preanim = preanims.value(i);
    if (!preanim.isEmpty() && preanim != QLatin1String("-")) {
      add(preanim, true);
      add(QStringLiteral("(c)") + preanim, true);
    }
  }
  return sprites;
}

} // namespace EmotePage
