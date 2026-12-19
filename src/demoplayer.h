#ifndef DEMOPLAYER_H
#define DEMOPLAYER_H

#include "demobookmark.h"
#include "demosnapshot.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

class DemoPlayer : public QObject {
  Q_OBJECT

public:
  enum class State { Idle, Playing, Paused, Finished };
  Q_ENUM(State)

  struct Event {
    QString packet;
    qint64 durationMs = 0;
    qint64 startMs = 0;
    bool isWait = false;
  };

  explicit DemoPlayer(QObject *parent = nullptr);

  QString fileName() const { return m_fileName; }
  QString authPacket() const { return m_authPacket; }
  int characterCount() const { return m_characterCount; }
  bool hasFile() const { return m_loaded; }
  const QList<DemoBookmark> &bookmarks() const { return m_bookmarks; }

  State state() const { return m_state; }
  qint64 totalMs() const { return m_totalMs; }
  qint64 positionMs() const;
  qint64 waitRemainingMs() const;
  int eventCount() const { return m_events.size(); }
  int currentEventIndex() const { return m_nextIndex; }
  QString currentHeader() const { return m_currentHeader; }

  double speed() const { return m_speed; }
  int maxWaitMs() const { return m_maxWaitMs; }
  int minWaitMs() const { return m_minWaitMs; }
  bool WaitAfterMessage() const { return m_WaitAfterMessage; }
  bool loopEnabled() const { return m_loopEnabled; }
  bool skipChatQueueEnabled() const { return m_skipChatQueueEnabled; }

public slots:
  bool loadFile(const QString &filename);
  bool reload();
  void play();
  void pause();
  void togglePlayback();
  void stop();
  void restart();
  void stepForward();
  void stepBackward();
  void skipWait();
  void setSpeed(double speed);
  void setMaxWaitMs(int maxWaitMs);
  void setMinWaitMs(int minWaitMs);
  void setWaitAfterMessage(bool enabled);
  void setLoopEnabled(bool enabled);
  void onChatMessageStarted();
  void onChatMessageFinished();
  void setSkipChatQueueEnabled(bool enabled);
  void seekToMs(qint64 targetMs);
  void seekToBookmarkMs(qint64 targetMs);

signals:
  void packetReady(const QString &packet);
  void skipTimers(qint64 msecs);
  void skipChatQueueRequested();
  void resetClientRequested();
  void snapshotRestoreRequested(const DemoSnapshot &snapshot);
  void fileLoaded(const QString &fileName, int eventCount, qint64 totalMs);
  void bookmarksChanged();
  void stateChanged(DemoPlayer::State state);
  void positionChanged(qint64 positionMs, qint64 totalMs);
  void eventChanged(int index, int count);
  void speedChanged(double speed);
  void maxWaitChanged(int maxWaitMs);
  void minWaitChanged(int minWaitMs);
  void WaitAfterMessageChanged(bool enabled);
  void loopChanged(bool enabled);
  void skipChatQueueChanged(bool enabled);
  void finished();
  void error(const QString &message);

private slots:
  void onWaitTimeout();

private:
  enum class SeekMode { Exclusive, Inclusive };

  void resetPlaybackState();
  void schedulePlayback();
  qint64 upcomingWaitTotalMs(int startIndex) const;
  qint64 effectiveWaitMs(qint64 waitMs) const;
  qint64 effectiveWaitMsForSegment(qint64 waitMs, qint64 segmentElapsed) const;
  void startMinimumWaitDelay(qint64 delayMs);
  void startWaitTimer();
  void completeWait(bool manualSkip);
  void finishPlayback();
  void emitPosition();
  void sendPacket(const QString &packet);
  void setCurrentPacket(const QString &packet);
  void seekToMsInternal(qint64 targetMs, bool resumePlayback,
                        SeekMode seekMode = SeekMode::Exclusive);
  DemoSnapshot buildSnapshot(int eventCount, qint64 partialWaitLogicalMs) const;
  void requestSkipChatQueue();
  qint64 waitConsumedMs() const;

  QList<Event> m_events;
  QList<DemoBookmark> m_bookmarks;
  QString m_fileName;
  QString m_authPacket = QStringLiteral("SC#%");
  QString m_currentHeader;
  int m_characterCount = 0;
  bool m_loaded = false;

  State m_state = State::Idle;
  QTimer m_timer;
  QElapsedTimer m_waitClock;

  int m_nextIndex = 0;
  qint64 m_positionMs = 0;
  qint64 m_totalMs = 0;
  qint64 m_segmentElapsedMs = 0;

  bool m_seenMessage = false;
  bool m_segmentWaitAdjusted = false;
  bool m_waiting = false;
  bool m_waitingForMessageFinish = false;
  bool m_waitingMessageStarted = false;
  bool m_waitIsMinimumDelay = false;
  qint64 m_waitStartPositionMs = 0;
  qint64 m_waitOriginalDurationMs = 0;
  qint64 m_waitLogicalTotalMs = 0;
  qint64 m_waitRemainingMs = 0;

  double m_speed = 1.0;
  int m_maxWaitMs = -1;
  int m_minWaitMs = -1;
  bool m_WaitAfterMessage = false;
  bool m_loopEnabled = false;
  bool m_skipChatQueueEnabled = true;
};

#endif // DEMOPLAYER_H
