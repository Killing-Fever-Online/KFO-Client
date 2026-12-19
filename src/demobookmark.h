#ifndef DEMOBOOKMARK_H
#define DEMOBOOKMARK_H

#include <QString>

struct DemoBookmark {
  enum class Kind {
    Music,
    Shout,
    JudgeButton,
  };

  qint64 timeMs = 0;
  Kind kind = Kind::Music;
  QString title;
};

bool demoBookmarkFromPacket(const QString &packet, qint64 timeMs,
                            DemoBookmark &bookmark);

#endif // DEMOBOOKMARK_H
