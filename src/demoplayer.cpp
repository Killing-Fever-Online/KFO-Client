#include "demoplayer.h"

#include "aopacket.h"

#include <QDebug>
#include <QFile>
#include <QMessageBox>
#include <QTextStream>
#include <QTimer>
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
  if (filename.isEmpty()) {
    emit error(tr("No demo file selected."));
    return false;
  }

  QStringList lines = readDemoLines(filename);
  if (lines.isEmpty()) {
    emit error(tr("Could not read demo file: %1").arg(filename));
    return false;
  }

  QList<QString> lineList(lines.begin(), lines.end());
  if (repairOldDemo(lineList)) {
    const QString backup = filename + QStringLiteral(".backup");
    if (QFile::exists(backup))
      QFile::remove(backup);
    QFile::copy(filename, backup);
    if (!writeDemoLines(filename, lineList)) {
      emit error(tr("Could not write repaired demo file: %1").arg(filename));
      return false;
    }
  }

  requestSkipChatQueue();
  m_timer.stop();
  m_state = State::Idle;
  m_replayingSeek = false;
  resetPlaybackState();
  m_events.clear();
  m_authPacket = QStringLiteral("SC#%");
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
    }
    m_events.append(event);
  }
  m_totalMs = timelineMs;
  m_loaded = true;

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

  requestSkipChatQueue();

  if (m_state == State::Playing)
    pause();

  if (m_waiting) {
    completeWait(true);
    if (m_state == State::Playing)
      pause();
  }

  bool processed = false;
  while (m_nextIndex < m_events.size()) {
    const Event &event = m_events.at(m_nextIndex);
    if (event.isWait) {
      const qint64 effective = effectiveWaitMs(event.durationMs);
      ++m_nextIndex;
      m_waiting = true;
      m_waitStartPositionMs = event.startMs;
      m_waitOriginalDurationMs = event.durationMs;
      m_waitLogicalTotalMs = effective;
      m_waitRemainingMs = effective;
      m_positionMs = event.startMs;
      processed = true;
      break;
    }
    if (event.packet.startsWith(QStringLiteral("MS#")))
      m_segmentElapsedMs = 0;
    sendPacket(event.packet);
    m_positionMs = event.startMs;
    ++m_nextIndex;
    processed = true;
  }

  if (!processed) {
    finishPlayback();
    return;
  }

  if (m_state != State::Paused) {
    m_state = State::Paused;
    emit stateChanged(m_state);
  }
  emit eventChanged(m_nextIndex, m_events.size());
  emitPosition();
}

void DemoPlayer::stepBackward()
{
  if (!m_loaded)
    return;

  if (m_state == State::Playing)
    pause();

  const qint64 current = positionMs();
  qint64 target = 0;
  for (const Event &event : std::as_const(m_events)) {
    if (event.startMs < current - 1)
      target = event.startMs;
    else
      break;
  }
  seekToMs(target);
}

void DemoPlayer::skipWait()
{
  if (!m_loaded || !m_waiting)
    return;

  requestSkipChatQueue();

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
  if (!m_loaded)
    return;

  targetMs = qBound<qint64>(0, targetMs, m_totalMs);
  const bool wasPlaying = m_state == State::Playing;

  requestSkipChatQueue();
  m_timer.stop();
  resetPlaybackState();
  emit resetClientRequested();
  m_replayingSeek = true;

  bool found = false;
  for (int i = 0; i < m_events.size(); ++i) {
    const Event &event = m_events.at(i);
    if (event.isWait) {
      const qint64 waitEnd = event.startMs + event.durationMs;
      if (targetMs < waitEnd) {
        const qint64 effective = effectiveWaitMs(event.durationMs);
        const qint64 partial = qMax<qint64>(0, targetMs - event.startMs);
        const qint64 consumed = qMin(partial, effective);
        m_segmentElapsedMs += consumed;
        m_nextIndex = i + 1;
        m_waiting = true;
        m_waitStartPositionMs = event.startMs;
        m_waitOriginalDurationMs = event.durationMs;
        m_waitLogicalTotalMs = effective;
        m_waitRemainingMs = qMax<qint64>(0, effective - consumed);
        m_positionMs = targetMs;
        found = true;
        break;
      }
      m_segmentElapsedMs += effectiveWaitMs(event.durationMs);
      continue;
    }

    if (event.startMs > targetMs) {
      m_nextIndex = i;
      m_positionMs = event.startMs;
      found = true;
      break;
    }
    if (event.packet.startsWith(QStringLiteral("MS#")))
      m_segmentElapsedMs = 0;
    sendPacket(event.packet);
  }

  if (!found) {
    m_nextIndex = m_events.size();
    m_positionMs = m_totalMs;
    m_waiting = false;
  }
  m_replayingSeek = false;

  if (targetMs >= m_totalMs) {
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

void DemoPlayer::resetPlaybackState()
{
  m_timer.stop();
  m_nextIndex = 0;
  m_positionMs = 0;
  m_segmentElapsedMs = 0;
  m_waiting = false;
  m_waitStartPositionMs = 0;
  m_waitOriginalDurationMs = 0;
  m_waitLogicalTotalMs = 0;
  m_waitRemainingMs = 0;
}

qint64 DemoPlayer::effectiveWaitMs(qint64 waitMs) const
{
  if (m_maxWaitMs == -1)
    return waitMs;
  if (waitMs + m_segmentElapsedMs <= m_maxWaitMs)
    return waitMs;
  return qMax<qint64>(0, m_maxWaitMs - m_segmentElapsedMs);
}

void DemoPlayer::schedulePlayback()
{
  while (m_state == State::Playing && m_nextIndex < m_events.size()) {
    const Event &event = m_events.at(m_nextIndex);
    if (event.isWait) {
      const qint64 effective = effectiveWaitMs(event.durationMs);
      const qint64 skipped = event.durationMs - effective;
      ++m_nextIndex;
      m_waiting = true;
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
        completeWait(false);
        continue;
      }
      startWaitTimer();
      return;
    }

    if (event.packet.startsWith(QStringLiteral("MS#")))
      m_segmentElapsedMs = 0;
    sendPacket(event.packet);
    m_positionMs = event.startMs;
    ++m_nextIndex;
  }

  if (m_state == State::Playing && m_nextIndex >= m_events.size())
    finishPlayback();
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
  m_positionMs = m_totalMs;
  m_state = State::Finished;
  emit stateChanged(m_state);
  emit eventChanged(m_nextIndex, m_events.size());
  emitPosition();
  emit finished();
}

void DemoPlayer::sendPacket(const QString &packet)
{
  if (m_replayingSeek && isSideEffectPacket(packet))
    return;
  emit packetReady(packet);
}

bool DemoPlayer::isSideEffectPacket(const QString &packet) const
{
  const int separator = packet.indexOf(QLatin1Char('#'));
  const QString header =
      separator < 0 ? packet : packet.left(separator);
  return header == QStringLiteral("MS") || header == QStringLiteral("MC") ||
         header == QStringLiteral("RT") || header == QStringLiteral("CT") ||
         header == QStringLiteral("BB") || header == QStringLiteral("ZZ");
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
