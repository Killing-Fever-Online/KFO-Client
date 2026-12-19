#include "demoplayer.h"

#include "aopacket.h"

#include <QDebug>
#include <QFile>
#include <QMessageBox>
#include <QTextStream>
#include <QTimer>
#include <algorithm>
#include <climits>

namespace {
QStringList readDemoLines(const QString &filename)
{
  QStringList lines;
  QFile file(filename);
  if (!file.open(QIODevice::ReadOnly))
    return lines;

  QTextStream stream(&file);
  QString line = stream.readLine();
  while (!line.isNull()) {
    while (!line.endsWith("%") && !line.isNull()) {
      line += QLatin1Char('\n');
      line += stream.readLine();
    }
    lines.append(line);
    line = stream.readLine();
  }
  return lines;
}

QString packetHeader(const QString &packet)
{
  const int separator = packet.indexOf(QLatin1Char('#'));
  return separator < 0 ? packet : packet.left(separator);
}

qint64 parseWaitDuration(const QString &line)
{
  QString packet = line.trimmed();
  if (packet.endsWith(QLatin1Char('%')))
    packet.chop(1);
  else if (packet.endsWith(QLatin1Char('#')))
    packet.chop(1);
  const QStringList contents = packet.split(QLatin1Char('#'));
  if (contents.size() < 2)
    return 0;
  bool ok = false;
  const qint64 duration = contents.at(1).toLongLong(&ok);
  return ok ? qMax<qint64>(0, duration) : 0;
}

bool repairOldDemo(QList<QString> &lines)
{
  if (lines.isEmpty() || !lines.first().startsWith(QStringLiteral("SC#")) ||
      !lines.last().startsWith(QStringLiteral("wait#"))) {
    return false;
  }

  qInfo() << "Loaded a broken pre-2.9.1 demo file, with the wait desync issue!";
  QMessageBox msgBox;
  msgBox.setAttribute(Qt::WA_DeleteOnClose, false);
  msgBox.setTextFormat(Qt::RichText);
  msgBox.setText(QObject::tr(
      "This appears to be a <b>broken</b> pre-2.9.1 demo file with the "
      "<a href=https://github.com/AttorneyOnline/AO2-Client/pull/496>wait "
      "desync issue</a>!<br>Do you want to correct this file? "
      "<i>If you refuse, this demo will be desynchronized!</i>"));
  msgBox.setWindowTitle(QObject::tr("Pre-2.9.1 demo detected!"));
  msgBox.setStandardButtons(QMessageBox::NoButton);
  QTimer::singleShot(2000, &msgBox, [&msgBox]() {
    msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
  });
  if (msgBox.exec() != QMessageBox::Yes)
    return false;

  qInfo() << "Making a backup of the broken demo...";
  QList<QString> repaired;
  for (const QString &line : std::as_const(lines)) {
    if (!line.startsWith(QStringLiteral("SC#")) &&
        line.startsWith(QStringLiteral("wait#"))) {
      repaired.insert(qMax(1, repaired.size() - 1), line);
      continue;
    }
    repaired.append(line);
  }
  lines = repaired;
  return true;
}

bool writeDemoLines(const QString &filename, const QList<QString> &lines)
{
  QFile file(filename);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
    return false;
  QTextStream out(&file);
  for (int i = 0; i < lines.size(); ++i) {
    if (i > 0)
      out << '\n';
    out << lines.at(i);
  }
  return true;
}
} // namespace

DemoPlayer::DemoPlayer(QObject *parent) : QObject(parent)
{
  m_timer.setTimerType(Qt::PreciseTimer);
  m_timer.setSingleShot(true);
  connect(&m_timer, &QTimer::timeout, this, &DemoPlayer::onWaitTimeout);
}

bool DemoPlayer::loadFile(const QString &filename)
{
  const auto failLoad = [this](const QString &message) {
    if (!m_bookmarks.isEmpty()) {
      m_bookmarks.clear();
      emit bookmarksChanged();
    }
    emit error(message);
    return false;
  };

  if (filename.isEmpty())
    return failLoad(tr("No demo file selected."));

  QStringList lines = readDemoLines(filename);
  if (lines.isEmpty())
    return failLoad(tr("Could not read demo file: %1").arg(filename));

  QList<QString> lineList(lines.begin(), lines.end());
  if (repairOldDemo(lineList)) {
    const QString backup = filename + QStringLiteral(".backup");
    if (QFile::exists(backup))
      QFile::remove(backup);
    QFile::copy(filename, backup);
    if (!writeDemoLines(filename, lineList))
      return failLoad(
          tr("Could not write repaired demo file: %1").arg(filename));
  }

  requestSkipChatQueue();
  m_timer.stop();
  m_state = State::Idle;
  resetPlaybackState();
  m_events.clear();
  m_bookmarks.clear();
  m_authPacket = QStringLiteral("SC#%");
  m_currentHeader.clear();
  m_characterCount = 0;
  m_totalMs = 0;
  m_fileName = filename;

  int firstEvent = 0;
  if (!lineList.isEmpty() &&
      lineList.first().startsWith(QStringLiteral("SC#"))) {
    m_authPacket = lineList.first();
    AOPacket sc(m_authPacket);
    m_characterCount = sc.get_contents().length();
    firstEvent = 1;
  }

  qint64 timelineMs = 0;
  for (int i = firstEvent; i < lineList.size(); ++i) {
    const QString &line = lineList.at(i);
    Event event;
    event.packet = line;
    event.startMs = timelineMs;
    if (line.startsWith(QStringLiteral("wait#"))) {
      event.isWait = true;
      event.durationMs = parseWaitDuration(line);
      timelineMs += event.durationMs;
    } else {
      DemoBookmark bookmark;
      if (demoBookmarkFromPacket(event.packet, event.startMs, bookmark))
        m_bookmarks.append(bookmark);
    }
    m_events.append(event);
  }
  m_totalMs = timelineMs;
  m_loaded = true;

  emit bookmarksChanged();
  emit fileLoaded(m_fileName, m_events.size(), m_totalMs);
  emit stateChanged(m_state);
  emit positionChanged(m_positionMs, m_totalMs);
  emit eventChanged(m_nextIndex, m_events.size());
  emit resetClientRequested();
  return true;
}

bool DemoPlayer::reload()
{
  if (m_fileName.isEmpty())
    return false;
  return loadFile(m_fileName);
}

void DemoPlayer::play()
{
  if (!m_loaded) {
    emit error(tr("No demo loaded."));
    return;
  }

  if (m_state == State::Playing)
    return;

  if (m_state == State::Finished) {
    stop();
    play();
    return;
  }

  const bool wasPaused = m_state == State::Paused;
  m_state = State::Playing;
  emit stateChanged(m_state);

  if (m_waitingForMessageFinish)
    return;
  if (wasPaused && m_waiting) {
    if (m_waitRemainingMs <= 0) {
      completeWait(false);
      return;
    }
    startWaitTimer();
    return;
  }
  if (m_waiting && m_waitRemainingMs > 0) {
    startWaitTimer();
    return;
  }
  m_waiting = false;
  schedulePlayback();
}

void DemoPlayer::pause()
{
  if (m_state != State::Playing)
    return;

  if (m_waiting && m_timer.isActive()) {
    const qint64 consumed = qMin(m_waitRemainingMs, waitConsumedMs());
    const qint64 newRemaining = qMax<qint64>(0, m_waitRemainingMs - consumed);
    if (m_waitLogicalTotalMs > 0) {
      const qint64 elapsedLogical = m_waitLogicalTotalMs - newRemaining;
      m_positionMs = m_waitStartPositionMs +
                     (m_waitOriginalDurationMs * elapsedLogical) /
                         m_waitLogicalTotalMs;
    } else {
      m_positionMs = m_waitStartPositionMs + m_waitOriginalDurationMs;
    }
    m_waitRemainingMs = newRemaining;
    m_segmentElapsedMs += consumed;
    m_timer.stop();
  }

  m_state = State::Paused;
  emit stateChanged(m_state);
  emitPosition();
}

void DemoPlayer::togglePlayback()
{
  if (m_state == State::Playing)
    pause();
  else
    play();
}

void DemoPlayer::stop()
{
  requestSkipChatQueue();
  m_timer.stop();
  resetPlaybackState();
  emit resetClientRequested();

  if (m_state != State::Idle) {
    m_state = State::Idle;
    emit stateChanged(m_state);
  }
  emit eventChanged(m_nextIndex, m_events.size());
  emitPosition();
}

void DemoPlayer::restart()
{
  stop();
  play();
}

void DemoPlayer::stepForward()
{
  if (!m_loaded || m_state == State::Finished)
    return;

  const bool wasPlaying = m_state == State::Playing;
  requestSkipChatQueue();
  m_waitingForMessageFinish = false;
  m_waitingMessageStarted = false;

  if (m_waiting) {
    const qint64 remaining = m_waitRemainingMs;
    if (remaining > 0 && m_speed > 0.0)
      emit skipTimers(qRound(remaining / m_speed));
    m_positionMs = m_waitStartPositionMs + m_waitOriginalDurationMs;
    m_segmentElapsedMs += remaining;
    m_waitRemainingMs = 0;
    m_waiting = false;
    m_waitIsMinimumDelay = false;
    m_timer.stop();
  }

  bool processed = false;
  bool sentMessage = false;
  while (m_nextIndex < m_events.size()) {
    const Event &event = m_events.at(m_nextIndex);
    if (event.isWait) {
      const qint64 effective = effectiveWaitMs(event.durationMs);
      if (effective > 0 && m_speed > 0.0)
        emit skipTimers(qRound(effective / m_speed));
      m_segmentElapsedMs += effective;
      m_positionMs = event.startMs + event.durationMs;
      ++m_nextIndex;
      processed = true;
      continue;
    }

    if (packetHeader(event.packet) == QStringLiteral("MS")) {
      m_segmentElapsedMs = 0;
      m_segmentWaitAdjusted = false;
      m_seenMessage = true;
    }
    sendPacket(event.packet);
    m_positionMs = event.startMs;
    ++m_nextIndex;
    processed = true;

    const int separator = event.packet.indexOf(QLatin1Char('#'));
    const QString header =
        separator < 0 ? event.packet : event.packet.left(separator);
    if (header == QStringLiteral("MS")) {
      if (m_WaitAfterMessage) {
        m_waitingForMessageFinish = true;
        m_waitingMessageStarted = false;
      }
      sentMessage = true;
      break;
    }
  }

  if (!processed) {
    finishPlayback();
    return;
  }

  if (!wasPlaying && m_state != State::Paused) {
    m_state = State::Paused;
    emit stateChanged(m_state);
  }
  emit eventChanged(m_nextIndex, m_events.size());
  emitPosition();

  if (wasPlaying) {
    if (m_state == State::Playing) {
      if (m_waiting && m_waitRemainingMs > 0)
        startWaitTimer();
      else if (m_waiting)
        completeWait(false);
      else
        schedulePlayback();
    }
  }
}

void DemoPlayer::stepBackward()
{
  if (!m_loaded)
    return;

  const bool wasPlaying = m_state == State::Playing;
  const qint64 current = positionMs();
  QList<qint64> previousFrames;
  for (const Event &event : std::as_const(m_events)) {
    if (event.startMs >= current - 1)
      break;
    if (event.isWait)
      continue;
    if (packetHeader(event.packet) != QStringLiteral("MS"))
      continue;
    if (previousFrames.isEmpty() ||
        previousFrames.last() != event.startMs)
      previousFrames.append(event.startMs);
  }
  const int framesBack = wasPlaying ? 2 : 1;
  const qsizetype index =
      std::max<qsizetype>(0, previousFrames.size() - framesBack);
  const qint64 target =
      previousFrames.isEmpty() ? 0 : previousFrames.at(index);

  seekToMsInternal(target, false);

  for (const Event &event : std::as_const(m_events)) {
    if (event.startMs != target || event.isWait)
      continue;
    const QString header = packetHeader(event.packet);
    if (header == QStringLiteral("MS") || header == QStringLiteral("RT")) {
      sendPacket(event.packet);
      if (header == QStringLiteral("MS")) {
        m_segmentElapsedMs = 0;
        m_segmentWaitAdjusted = false;
        m_seenMessage = true;
        if (m_WaitAfterMessage) {
          m_waitingForMessageFinish = true;
          m_waitingMessageStarted = false;
        }
      }
    }
  }

  if (wasPlaying) {
    m_state = State::Playing;
    emit stateChanged(m_state);
    if (m_waiting && m_waitRemainingMs > 0)
      startWaitTimer();
    else if (m_waiting)
      completeWait(false);
    else
      schedulePlayback();
    emitPosition();
  }
}

void DemoPlayer::skipWait()
{
  if (!m_loaded || !m_waiting)
    return;

  const bool wasPlaying = m_state == State::Playing;
  completeWait(true);
  if (wasPlaying && m_state == State::Playing)
    schedulePlayback();
}

void DemoPlayer::setSpeed(double speed)
{
  if (speed <= 0.0)
    return;
  speed = qBound(0.05, speed, 16.0);
  if (qFuzzyCompare(speed, m_speed))
    return;

  if (m_state == State::Playing && m_waiting && m_timer.isActive()) {
    const qint64 consumed = qMin(m_waitRemainingMs, waitConsumedMs());
    const qint64 newRemaining = qMax<qint64>(0, m_waitRemainingMs - consumed);
    if (m_waitLogicalTotalMs > 0) {
      const qint64 elapsedLogical = m_waitLogicalTotalMs - newRemaining;
      m_positionMs = m_waitStartPositionMs +
                     (m_waitOriginalDurationMs * elapsedLogical) /
                         m_waitLogicalTotalMs;
    } else {
      m_positionMs = m_waitStartPositionMs + m_waitOriginalDurationMs;
    }
    m_waitRemainingMs = newRemaining;
    m_segmentElapsedMs += consumed;
    m_speed = speed;
    m_timer.stop();
    if (m_waitRemainingMs > 0)
      startWaitTimer();
    else
      completeWait(false);
  } else {
    m_speed = speed;
  }
  emit speedChanged(m_speed);
  emitPosition();
}

void DemoPlayer::setMaxWaitMs(int maxWaitMs)
{
  maxWaitMs = maxWaitMs < 0 ? -1 : maxWaitMs;
  if (maxWaitMs == m_maxWaitMs)
    return;
  m_maxWaitMs = maxWaitMs;
  emit maxWaitChanged(m_maxWaitMs);
}

void DemoPlayer::setMinWaitMs(int minWaitMs)
{
  minWaitMs = minWaitMs < 0 ? -1 : minWaitMs;
  if (minWaitMs == m_minWaitMs)
    return;
  m_minWaitMs = minWaitMs;
  if (m_waitIsMinimumDelay && m_waiting &&
      (minWaitMs == -1 || m_segmentElapsedMs >= minWaitMs)) {
    m_waitRemainingMs = 0;
    completeWait(false);
  }
  emit minWaitChanged(m_minWaitMs);
}

void DemoPlayer::setWaitAfterMessage(bool enabled)
{
  if (enabled == m_WaitAfterMessage)
    return;
  m_WaitAfterMessage = enabled;
  if (!enabled && m_waitingForMessageFinish) {
    m_waitingForMessageFinish = false;
    m_waitingMessageStarted = false;
    if (m_state == State::Playing)
      schedulePlayback();
  }
  emit WaitAfterMessageChanged(m_WaitAfterMessage);
}

void DemoPlayer::setLoopEnabled(bool enabled)
{
  if (enabled == m_loopEnabled)
    return;
  m_loopEnabled = enabled;
  emit loopChanged(m_loopEnabled);
}

void DemoPlayer::setSkipChatQueueEnabled(bool enabled)
{
  if (enabled == m_skipChatQueueEnabled)
    return;
  m_skipChatQueueEnabled = enabled;
  emit skipChatQueueChanged(m_skipChatQueueEnabled);
}

void DemoPlayer::seekToMs(qint64 targetMs)
{
  seekToMsInternal(targetMs, true);
}

void DemoPlayer::seekToBookmarkMs(qint64 targetMs)
{
  seekToMsInternal(targetMs, true, SeekMode::Inclusive);
}

void DemoPlayer::seekToMsInternal(qint64 targetMs, bool resumePlayback,
                                  SeekMode seekMode)
{
  if (!m_loaded)
    return;

  targetMs = qBound<qint64>(0, targetMs, m_totalMs);
  const bool wasPlaying = m_state == State::Playing && resumePlayback;

  requestSkipChatQueue();
  m_timer.stop();
  resetPlaybackState();

  auto effectiveForSegment = [this](qint64 waitMs, qint64 segment) {
    return effectiveWaitMsForSegment(waitMs, segment);
  };

  qint64 segmentElapsed = 0;
  QString currentHeader;
  bool found = false;
  for (int i = 0; i < m_events.size(); ++i) {
    const Event &event = m_events.at(i);
    if (seekMode == SeekMode::Inclusive && event.startMs >= targetMs) {
      m_nextIndex = i;
      m_positionMs = event.startMs;
      m_segmentElapsedMs = segmentElapsed;
      emit snapshotRestoreRequested(buildSnapshot(i, 0));
      found = true;
      break;
    }
    if (event.isWait) {
      const qint64 effective =
          effectiveForSegment(event.durationMs, segmentElapsed);
      const qint64 waitEnd = event.startMs + event.durationMs;
      if (targetMs < waitEnd) {
        const qint64 partial = qMax<qint64>(0, targetMs - event.startMs);
        const qint64 consumed = qMin(partial, effective);
        m_segmentElapsedMs = segmentElapsed + consumed;
        m_nextIndex = i + 1;
        m_waiting = true;
        m_waitStartPositionMs = event.startMs;
        m_waitOriginalDurationMs = event.durationMs;
        m_waitLogicalTotalMs = effective;
        m_waitRemainingMs = qMax<qint64>(0, effective - consumed);
        m_positionMs = targetMs;
        emit snapshotRestoreRequested(buildSnapshot(i, consumed));
        found = true;
        break;
      }
      segmentElapsed += effective;
      continue;
    }

    if (event.startMs > targetMs) {
      m_nextIndex = i;
      m_positionMs = event.startMs;
      m_segmentElapsedMs = segmentElapsed;
      emit snapshotRestoreRequested(buildSnapshot(i, 0));
      found = true;
      break;
    }
    currentHeader = packetHeader(event.packet);
    if (currentHeader == QStringLiteral("MS")) {
      m_seenMessage = true;
      m_segmentWaitAdjusted = false;
      segmentElapsed = 0;
    }
  }
  m_currentHeader = currentHeader;

  if (!found) {
    m_nextIndex = m_events.size();
    m_positionMs = m_totalMs;
    m_segmentElapsedMs = segmentElapsed;
    m_waiting = false;
    emit snapshotRestoreRequested(buildSnapshot(m_events.size(), 0));
  }

  if (targetMs >= m_totalMs && m_nextIndex >= m_events.size()) {
    m_state = State::Finished;
    emit stateChanged(m_state);
    emitPosition();
    emit eventChanged(m_nextIndex, m_events.size());
    return;
  }

  m_state = wasPlaying ? State::Playing : (targetMs == 0 ? State::Idle : State::Paused);
  emit stateChanged(m_state);
  emitPosition();
  emit eventChanged(m_nextIndex, m_events.size());

  if (m_state == State::Playing) {
    if (m_waiting && m_waitRemainingMs > 0)
      startWaitTimer();
    else if (m_waiting)
      completeWait(false);
    else
      schedulePlayback();
  }
}

void DemoPlayer::onWaitTimeout()
{
  if (!m_waiting)
    return;
  completeWait(false);
}

void DemoPlayer::onChatMessageStarted()
{
  if (m_waitingForMessageFinish)
    m_waitingMessageStarted = true;
}

void DemoPlayer::onChatMessageFinished()
{
  if (!m_waitingForMessageFinish || !m_waitingMessageStarted)
    return;
  m_waitingForMessageFinish = false;
  m_waitingMessageStarted = false;
  if (m_state == State::Playing)
    schedulePlayback();
}

void DemoPlayer::resetPlaybackState()
{
  m_timer.stop();
  m_nextIndex = 0;
  m_positionMs = 0;
  m_segmentElapsedMs = 0;
  m_currentHeader.clear();
  m_seenMessage = false;
  m_segmentWaitAdjusted = false;
  m_waiting = false;
  m_waitingForMessageFinish = false;
  m_waitingMessageStarted = false;
  m_waitIsMinimumDelay = false;
  m_waitStartPositionMs = 0;
  m_waitOriginalDurationMs = 0;
  m_waitLogicalTotalMs = 0;
  m_waitRemainingMs = 0;
}

qint64 DemoPlayer::upcomingWaitTotalMs(int startIndex) const
{
  qint64 total = 0;
  for (int i = startIndex; i < m_events.size(); ++i) {
    const Event &event = m_events.at(i);
    if (!event.isWait) {
      if (packetHeader(event.packet) == QStringLiteral("MS"))
        break;
      continue;
    }
    total += event.durationMs;
  }
  return total;
}

qint64 DemoPlayer::effectiveWaitMs(qint64 waitMs) const
{
  return effectiveWaitMsForSegment(waitMs, m_segmentElapsedMs);
}

qint64 DemoPlayer::effectiveWaitMsForSegment(qint64 waitMs,
                                             qint64 segmentElapsed) const
{
  if (m_maxWaitMs != -1 && waitMs + segmentElapsed > m_maxWaitMs)
    return qMax<qint64>(0, m_maxWaitMs - segmentElapsed);
  return waitMs;
}

void DemoPlayer::schedulePlayback()
{
  if (m_waitingForMessageFinish)
    return;

  while (m_state == State::Playing && m_nextIndex < m_events.size()) {
    const Event &event = m_events.at(m_nextIndex);
    if (event.isWait) {
      qint64 logicalDuration = event.durationMs;
      if (!m_segmentWaitAdjusted) {
        m_segmentWaitAdjusted = true;
        if (m_seenMessage && m_minWaitMs != -1) {
          qint64 target = m_minWaitMs;
          if (m_maxWaitMs != -1)
            target = qMin<qint64>(target, m_maxWaitMs);
          const qint64 total = upcomingWaitTotalMs(m_nextIndex);
          if (total < target)
            logicalDuration += target - total;
        }
      }

      const qint64 effective = effectiveWaitMs(logicalDuration);
      const qint64 skipped =
          event.durationMs - (std::min)(effective, event.durationMs);
      ++m_nextIndex;
      m_waiting = true;
      m_waitIsMinimumDelay = false;
      m_waitStartPositionMs = event.startMs;
      m_waitOriginalDurationMs = event.durationMs;
      m_waitLogicalTotalMs = effective;
      m_waitRemainingMs = effective;

      if (skipped > 0 && m_speed > 0.0) {
        qDebug() << "Max_wait of" << m_maxWaitMs
                 << "reached. Skipping" << skipped << "ms of wait.";
        emit skipTimers(qRound(skipped / m_speed));
      }

      if (effective <= 0) {
        m_waiting = false;
        m_waitIsMinimumDelay = false;
        m_positionMs = event.startMs + event.durationMs;
        emit eventChanged(m_nextIndex, m_events.size());
        emitPosition();
        continue;
      }
      startWaitTimer();
      return;
    }

    const bool isMessage =
        packetHeader(event.packet) == QStringLiteral("MS");
    if (isMessage && m_seenMessage && m_minWaitMs != -1 &&
        (m_maxWaitMs == -1 || m_minWaitMs <= m_maxWaitMs) &&
        m_segmentElapsedMs < m_minWaitMs) {
      startMinimumWaitDelay(m_minWaitMs - m_segmentElapsedMs);
      return;
    }
    if (isMessage) {
      m_segmentElapsedMs = 0;
      m_segmentWaitAdjusted = false;
      m_seenMessage = true;
    }
    sendPacket(event.packet);
    m_positionMs = event.startMs;
    ++m_nextIndex;
    if (isMessage && m_WaitAfterMessage) {
      m_waitingForMessageFinish = true;
      m_waitingMessageStarted = false;
      return;
    }
  }

  if (m_state == State::Playing && m_nextIndex >= m_events.size())
    finishPlayback();
}

void DemoPlayer::startMinimumWaitDelay(qint64 delayMs)
{
  if (delayMs <= 0) {
    schedulePlayback();
    return;
  }
  m_waiting = true;
  m_waitIsMinimumDelay = true;
  m_waitStartPositionMs = m_positionMs;
  m_waitOriginalDurationMs = 0;
  m_waitLogicalTotalMs = delayMs;
  m_waitRemainingMs = delayMs;
  startWaitTimer();
}

void DemoPlayer::startWaitTimer()
{
  if (m_waitRemainingMs <= 0) {
    completeWait(false);
    return;
  }
  m_waitClock.restart();
  const qint64 wallMs = qMax<qint64>(1, qRound(m_waitRemainingMs / m_speed));
  m_timer.start(static_cast<int>(qMin<qint64>(wallMs, INT_MAX)));
}

void DemoPlayer::completeWait(bool manualSkip)
{
  const qint64 remaining = m_waitRemainingMs;
  if (manualSkip && remaining > 0 && m_speed > 0.0)
    emit skipTimers(qRound(remaining / m_speed));

  m_positionMs = m_waitStartPositionMs + m_waitOriginalDurationMs;
  m_segmentElapsedMs += remaining;
  m_waitRemainingMs = 0;
  m_waiting = false;
  m_waitIsMinimumDelay = false;
  m_timer.stop();

  emit eventChanged(m_nextIndex, m_events.size());
  emitPosition();

  if (m_state == State::Playing)
    schedulePlayback();
}

void DemoPlayer::finishPlayback()
{
  if (m_loopEnabled && m_loaded) {
    requestSkipChatQueue();
    resetPlaybackState();
    emit resetClientRequested();
    m_state = State::Playing;
    emit stateChanged(m_state);
    emit eventChanged(m_nextIndex, m_events.size());
    emitPosition();
    schedulePlayback();
    return;
  }

  m_timer.stop();
  m_waiting = false;
  m_waitingForMessageFinish = false;
  m_waitingMessageStarted = false;
  m_positionMs = m_totalMs;
  m_state = State::Finished;
  emit stateChanged(m_state);
  emit eventChanged(m_nextIndex, m_events.size());
  emitPosition();
  emit finished();
}

void DemoPlayer::setCurrentPacket(const QString &packet)
{
  m_currentHeader = packetHeader(packet);
}

void DemoPlayer::sendPacket(const QString &packet)
{
  setCurrentPacket(packet);
  emit packetReady(packet);
}

DemoSnapshot DemoPlayer::buildSnapshot(int eventCount,
                                        qint64 partialWaitLogicalMs) const
{
  DemoSnapshot snapshot;
  qint64 segmentElapsed = 0;
  auto effectiveForSegment = [this](qint64 waitMs, qint64 segment) {
    return effectiveWaitMsForSegment(waitMs, segment);
  };

  bool seenMessage = false;
  bool segmentWaitAdjusted = false;
  const int count = static_cast<int>(
      std::clamp<qsizetype>(eventCount, 0, m_events.size()));
  for (int i = 0; i < count; ++i) {
    const Event &event = m_events.at(i);
    if (event.isWait) {
      qint64 logicalDuration = event.durationMs;
      if (!segmentWaitAdjusted) {
        segmentWaitAdjusted = true;
        if (seenMessage && m_minWaitMs != -1) {
          qint64 target = m_minWaitMs;
          if (m_maxWaitMs != -1)
            target = qMin<qint64>(target, m_maxWaitMs);
          const qint64 total = upcomingWaitTotalMs(i);
          if (total < target)
            logicalDuration += target - total;
        }
      }
      const qint64 effective =
          effectiveForSegment(logicalDuration, segmentElapsed);
      advanceDemoClocks(snapshot, qRound(effective / m_speed));
      segmentElapsed += effective;
      continue;
    }
    if (packetHeader(event.packet) == QStringLiteral("MS")) {
      if (seenMessage && m_minWaitMs != -1 &&
          (m_maxWaitMs == -1 || m_minWaitMs <= m_maxWaitMs) &&
          segmentElapsed < m_minWaitMs) {
        advanceDemoClocks(
            snapshot,
            qRound((m_minWaitMs - segmentElapsed) / m_speed));
      }
      segmentElapsed = 0;
      segmentWaitAdjusted = false;
      seenMessage = true;
    }
    applyDemoStatePacket(snapshot, event.packet);
  }

  if (partialWaitLogicalMs > 0)
    advanceDemoClocks(snapshot, qRound(partialWaitLogicalMs / m_speed));
  return snapshot;
}

void DemoPlayer::requestSkipChatQueue()
{
  if (m_skipChatQueueEnabled)
    emit skipChatQueueRequested();
}

qint64 DemoPlayer::waitConsumedMs() const
{
  if (!m_waitClock.isValid())
    return 0;
  return qRound(m_waitClock.elapsed() * m_speed);
}

qint64 DemoPlayer::positionMs() const
{
  if (m_state == State::Playing && m_waiting) {
    if (m_waitLogicalTotalMs <= 0)
      return m_waitStartPositionMs + m_waitOriginalDurationMs;
    const qint64 remaining = qMax<qint64>(0, m_waitRemainingMs - waitConsumedMs());
    const qint64 consumed = m_waitLogicalTotalMs - remaining;
    const qint64 fullWaitMs = m_waitOriginalDurationMs;
    return m_waitStartPositionMs +
           (fullWaitMs * consumed) / m_waitLogicalTotalMs;
  }
  return qBound<qint64>(0, m_positionMs, m_totalMs);
}

qint64 DemoPlayer::waitRemainingMs() const
{
  if (!m_waiting)
    return 0;
  if (m_state == State::Playing)
    return qMax<qint64>(0, m_waitRemainingMs - waitConsumedMs());
  return qMax<qint64>(0, m_waitRemainingMs);
}

void DemoPlayer::emitPosition()
{
  emit positionChanged(positionMs(), m_totalMs);
}
