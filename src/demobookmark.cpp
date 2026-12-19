#include "demobookmark.h"

#include "aopacket.h"
#include "datatypes.h"

#include <QCoreApplication>
#include <QStringList>
#include <QUrl>

namespace {
QString translate(const char *text)
{
  return QCoreApplication::translate("DemoBookmark", text);
}

QString withoutExtension(QString name)
{
  const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
  if (dot > 0)
    name.truncate(dot);
  return name;
}

bool makeBookmark(DemoBookmark::Kind kind, qint64 timeMs,
                  const QString &title, DemoBookmark &bookmark)
{
  bookmark.timeMs = timeMs;
  bookmark.kind = kind;
  bookmark.title = title;
  return true;
}

bool musicBookmark(const QStringList &contents, qint64 timeMs,
                   DemoBookmark &bookmark)
{
  if (contents.isEmpty())
    return false;

  const QString song = contents.at(0);
  QString title;
  if (song == QStringLiteral("~stop.mp3")) {
    title = translate("Stop music");
  } else {
    QString name = QUrl(song).fileName();
    if (name.isEmpty())
      name = song;
    name = withoutExtension(name);
    if (name.isEmpty())
      name = song;
    title = name;
  }
  return makeBookmark(DemoBookmark::Kind::Music, timeMs, title, bookmark);
}


bool shoutBookmark(const QStringList &contents, qint64 timeMs,
                   DemoBookmark &bookmark)
{
  if (contents.size() <= OBJECTION_MOD)
    return false;

  const QString objectionField = contents.at(OBJECTION_MOD);
  int objectionMod = 0;
  QString customObjection;
  const qsizetype customIndex = objectionField.indexOf(QStringLiteral("4&"));
  if (customIndex >= 0) {
    objectionMod = 4;
    customObjection = objectionField.mid(customIndex + 2);
  } else {
    objectionMod = objectionField.toInt();
  }

  QString shoutName;
  switch (objectionMod) {
  case 1:
    shoutName = translate("Hold It!");
    break;
  case 2:
    shoutName = translate("Objection!");
    break;
  case 3:
    shoutName = translate("Take That!");
    break;
  case 4:
    if (customObjection.isEmpty())
      shoutName = translate("Custom Objection!");
    else
      shoutName = withoutExtension(customObjection);
    break;
  default:
    return false;
  }

  QString showname = contents.value(SHOWNAME).trimmed();
  if (showname.isEmpty())
    showname = contents.value(CHAR_NAME).trimmed();
  if (showname.isEmpty())
    showname = translate("Unknown");

  QString title = QStringLiteral("%1 - %2").arg(showname, shoutName);
  const QString blurb = contents.value(MESSAGE);
  if (!blurb.isEmpty())
    title += QStringLiteral("\n\"%1\"").arg(blurb);

  return makeBookmark(DemoBookmark::Kind::Shout, timeMs, title, bookmark);
}

bool judgeBookmark(const QStringList &contents, qint64 timeMs,
                   DemoBookmark &bookmark)
{
  if (contents.isEmpty())
    return false;

  const QString command = contents.at(0).trimmed();
  if (command.isEmpty())
    return false;

  const int variant =
      contents.size() > 1 ? contents.at(1).toInt() : 0;
  QString title;
  if (command == QStringLiteral("testimony1")) {
    title = variant == 1 ? translate("End Witness Testimony")
                         : translate("Witness Testimony");
  } else if (command == QStringLiteral("testimony2")) {
    title = translate("Cross Examination");
  } else if (command == QStringLiteral("judgeruling")) {
    if (variant == 0)
      title = translate("Not Guilty");
    else if (variant == 1)
      title = translate("Guilty");
    else
      title = QCoreApplication::translate("DemoBookmark", "Judge Ruling %1")
                  .arg(variant);
  } else {
    title = command;
  }

  return makeBookmark(DemoBookmark::Kind::JudgeButton, timeMs, title,
                      bookmark);
}
} // namespace

bool demoBookmarkFromPacket(const QString &packet, qint64 timeMs,
                            DemoBookmark &bookmark)
{
  QString cleaned = packet.trimmed();
  if (cleaned.endsWith(QLatin1Char('%')))
    cleaned.chop(1);
  if (cleaned.endsWith(QLatin1Char('#')))
    cleaned.chop(1);

  QStringList parts = cleaned.split(QLatin1Char('#'));
  if (parts.isEmpty())
    return false;

  const QString header = parts.takeFirst();
  AOPacket::unescape(parts);

  if (header == QStringLiteral("MC"))
    return musicBookmark(parts, timeMs, bookmark);
  if (header == QStringLiteral("MS"))
    return shoutBookmark(parts, timeMs, bookmark);
  if (header == QStringLiteral("RT"))
    return judgeBookmark(parts, timeMs, bookmark);
  return false;
}
