#include "demosnapshot.h"

#include "aopacket.h"

#include <QStringList>

namespace {
bool parsePacket(const QString &line, QString &header, QStringList &contents)
{
  QString packet = line.trimmed();
  if (packet.endsWith(QLatin1Char('%')))
    packet.chop(1);
  if (packet.endsWith(QLatin1Char('#')))
    packet.chop(1);

  QStringList parts = packet.split(QLatin1Char('#'));
  if (parts.isEmpty() || parts.first().isEmpty())
    return false;

  header = parts.takeFirst();
  contents = parts;
  return true;
}

void decodeContents(QStringList &contents)
{
  AOPacket::unescape(contents);
}

void advanceClock(DemoClockState &clock, qint64 wallMs)
{
  if (!clock.running || wallMs <= 0)
    return;
  clock.remainingMs = qMax<qint64>(0, clock.remainingMs - wallMs);
  clock.hasValue = true;
  if (clock.remainingMs == 0)
    clock.running = false;
}
} // namespace

void applyDemoStatePacket(DemoSnapshot &snapshot, const QString &packet)
{
  QString header;
  QStringList rawContents;
  if (!parsePacket(packet, header, rawContents))
    return;

  if (header == QStringLiteral("LE")) {
    QVector<evi_type> evidence;
    for (const QString &entry : std::as_const(rawContents)) {
      QStringList subContents = entry.split(QLatin1Char('&'));
      if (subContents.size() < 3)
        continue;
      AOPacket::unescape(subContents);
      evi_type item;
      item.name = subContents.at(0);
      item.description = subContents.at(1);
      item.image = subContents.at(2);
      evidence.append(item);
    }
    snapshot.evidence = evidence;
    return;
  }

  if (rawContents.isEmpty())
    return;

  QStringList contents = rawContents;
  decodeContents(contents);

  if (header == QStringLiteral("BN")) {
    if (contents.isEmpty())
      return;

    const int size = contents.size();
    if (size > 3)
      snapshot.overlay = contents.at(2);

    snapshot.background = contents.at(0);
    const bool shouldShowImmediately =
        size >= 4 ? contents.at(3) == QStringLiteral("1") : size >= 2;
    if (shouldShowImmediately && size >= 2) {
      snapshot.selectedSide = contents.at(1);
      snapshot.sceneSide = contents.at(1);
      snapshot.visibleBackground = snapshot.background;
      snapshot.showDesk = true;
    }
  }
  else if (header == QStringLiteral("SP")) {
    snapshot.selectedSide = contents.at(0);
  }
  else if (header == QStringLiteral("HP")) {
    if (contents.size() < 2)
      return;
    const int bar = contents.at(0).toInt();
    const int value = contents.at(1).toInt();
    if (value < 0 || value > 10)
      return;
    if (bar == 1)
      snapshot.defenseBar = value;
    else if (bar == 2)
      snapshot.prosecutionBar = value;
  }
  else if (header == QStringLiteral("JD")) {
    bool ok = false;
    const int state = contents.at(0).toInt(&ok);
    if (ok)
      snapshot.judgeState = state;
  }
  else if (header == QStringLiteral("MC")) {
    if (contents.size() < 2)
      return;
    int channel = 0;
    if (contents.size() > 4) {
      bool ok = false;
      channel = contents.at(4).toInt(&ok);
      if (!ok)
        return;
    }
    if (channel < 0)
      channel %= DemoSnapshot::musicChannelCount;
    if (channel < 0 || channel >= DemoSnapshot::musicChannelCount)
      return;

    const QString song = contents.at(0);
    if (song.isEmpty() || song == QStringLiteral("~stop.mp3"))
      snapshot.musicTracks.at(channel).clear();
    else
      snapshot.musicTracks.at(channel) = song;
  }
  else if (header == QStringLiteral("MS")) {
    // Only the scene presentation is part of the environment snapshot.
    snapshot.visibleBackground = snapshot.background;
    if (contents.size() > 5)
      snapshot.sceneSide = contents.at(5);
    if (contents.size() > 0) {
      const int deskMod = contents.at(0).toInt();
      snapshot.showDesk =
          deskMod != 0 && deskMod != 3 && deskMod != 5;
    }
  }
  else if (header == QStringLiteral("TI")) {
    if (contents.size() < 2)
      return;
    const int id = contents.at(0).toInt();
    if (id < 0 || id >= DemoSnapshot::clockCount)
      return;
    DemoClockState &clock = snapshot.clocks.at(id);
    const int type = contents.at(1).toInt();
    if (type == 0 || type == 1) {
      if (contents.size() < 3)
        return;
      const qint64 value = contents.at(2).toLongLong();
      clock.hasValue = true;
      clock.running = false;
      if (value > 0) {
        clock.remainingMs = value;
        clock.running = type == 0;
      }
      else {
        clock.remainingMs = 0;
      }
    }
    else if (type == 2) {
      clock.visible = true;
    }
    else if (type == 3) {
      clock.visible = false;
    }
  }
  else if (header == QStringLiteral("TF")) {
    if (contents.size() < 2)
      return;
    const int id = contents.at(0).toInt();
    if (id < 0 || id >= DemoSnapshot::clockCount)
      return;
    DemoClockState &clock = snapshot.clocks.at(id);
    clock.format = contents.at(1);
    if (contents.size() == 3 && !clock.running) {
      clock.remainingMs = qMax<qint64>(0, contents.at(2).toLongLong());
      clock.hasValue = true;
    }
  }
  else if (header == QStringLiteral("TIN")) {
    if (contents.size() != 2)
      return;
    const int id = contents.at(0).toInt();
    if (id < 0 || id >= DemoSnapshot::clockCount)
      return;
    snapshot.clocks.at(id).clockInterval = std::chrono::milliseconds(
        contents.at(1).toLongLong());
  }
  else if (header == QStringLiteral("CL")) {
    if (contents.size() > 1) {
      snapshot.rpClock = contents.at(1).toInt();
      snapshot.rpClockSet = true;
    }
  }
}

void advanceDemoClocks(DemoSnapshot &snapshot, qint64 wallMs)
{
  if (wallMs <= 0)
    return;
  for (DemoClockState &clock : snapshot.clocks)
    advanceClock(clock, wallMs);
}
