#ifndef EMOTEPAGE_H
#define EMOTEPAGE_H

#include <QString>
#include <QStringList>
#include <QVector>

namespace EmotePage {

struct Sprite
{
  QString filename;
  bool preanim = false;
};

// Builds the sprite requests for the emotes of one page, in the same form the
// chat message prefetch uses: the idle "(a)" and talking "(b)" animations for
// each emote, plus the preanim and its "(c)" variant. Emotes and preanims are
// listed side by side; entries that are empty or "-" are skipped, and shared
// preanims or repeated emote names are listed once.
QVector<Sprite> spritesToWarm(const QStringList &emotes,
                              const QStringList &preanims);

} // namespace EmotePage

#endif // EMOTEPAGE_H
