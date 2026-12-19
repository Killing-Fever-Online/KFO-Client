#ifndef DEMOSNAPSHOT_H
#define DEMOSNAPSHOT_H

#include "datatypes.h"

#include <QString>
#include <QVector>
#include <array>
#include <chrono>

struct DemoClockState {
  bool visible = false;
  bool running = false;
  bool hasValue = false;
  qint64 remainingMs = 0;
  QString format = QStringLiteral("hh:mm:ss");
  std::chrono::milliseconds clockInterval =
      std::chrono::milliseconds(1000 / 60);
};

struct DemoSnapshot {
  static constexpr int clockCount = 5;
  static constexpr int musicChannelCount = 4;

  QString background = QStringLiteral("default");
  QString visibleBackground = QStringLiteral("default");
  QString overlay;
  QString selectedSide;
  QString sceneSide;
  bool showDesk = true;

  int defenseBar = 0;
  int prosecutionBar = 0;
  QVector<evi_type> evidence;
  int judgeState = -1;

  std::array<QString, musicChannelCount> musicTracks;
  std::array<DemoClockState, clockCount> clocks;

  int rpClock = 0;
  bool rpClockSet = false;
};

void applyDemoStatePacket(DemoSnapshot &snapshot, const QString &packet);
void advanceDemoClocks(DemoSnapshot &snapshot, qint64 wallMs);

#endif // DEMOSNAPSHOT_H
