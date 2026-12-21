#ifndef DOWNLOADSCHEDULER_H
#define DOWNLOADSCHEDULER_H

#include "webcacheworker.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <functional>

enum class FetchPriority { High = 0, Normal = 1, Low = 2 };

// Owns the pending transfer table: priority ordering, in-flight capacity,
// subscriber counts and retry state. It performs no I/O.
class DownloadScheduler {
public:
  enum class State { Queued, InFlight, RetryWaiting };

  struct SubscribeResult {
    quint64 attemptId = 0;
    quint64 subscriptionId = 0;
    FetchPriority priority = FetchPriority::Normal;
    bool isNewTransfer = false;
    bool promoted = false;
  };

  struct ReleaseResult {
    enum class Action { None, Kept, Removed, AbortRequested };
    Action action = Action::None;
    WebCacheRequest request;
  };

  struct RemovedTransfer {
    WebCacheRequest request;
    bool wasInFlight = false;
  };

  explicit DownloadScheduler(int maxInFlight = 32);

  // Adds a subscriber for request.relativePath, creating the transfer when
  // needed and promoting an existing lower-priority one.
  SubscribeResult subscribe(const WebCacheRequest &request,
                            FetchPriority priority);
  // Drops one subscriber. Removes queued/retry-waiting transfers when the last
  // subscriber leaves, or asks the caller to abort an in-flight request.
  ReleaseResult release(const QString &relativePath, quint64 subscriptionId);

  // Pops the highest-priority queued transfer while capacity remains. Returns
  // a request with attemptId == 0 when nothing is ready.
  WebCacheRequest takeNextReady();
  bool hasCapacity() const;
  int inFlightCount() const { return m_inFlight.size(); }
  int maxInFlight() const { return m_maxInFlight; }

  bool isTracked(quint64 attemptId) const;
  bool contains(const QString &relativePath) const;
  bool stateOf(const QString &relativePath, State *state) const;
  int pendingCount(const QString &excludedPrefix = {}) const;

  // Frees the in-flight slot and erases the transfer (success or final
  // failure). No-op for attempts that are no longer tracked.
  void completeAttempt(quint64 attemptId);
  // Moves an in-flight attempt into RetryWaiting so it keeps its subscribers.
  bool beginRetryWait(quint64 attemptId);
  // Moves a retry-waiting transfer back to the queue with a fresh attempt id.
  // Returns a request with attemptId == 0 when it no longer exists.
  WebCacheRequest makeReady(const QString &relativePath,
                            quint64 failedAttemptId);

  QList<RemovedTransfer> removeTransfers(
      const std::function<bool(const WebCacheRequest &)> &predicate);
  QList<RemovedTransfer> removeAllTransfers();

private:
  struct Transfer {
    WebCacheRequest request;
    FetchPriority priority = FetchPriority::Normal;
    State state = State::Queued;
    QSet<quint64> subscribers;
  };

  void enqueue(const QString &relativePath, FetchPriority priority);
  bool removeFromQueue(const QString &relativePath);

  QHash<QString, Transfer> m_transfers;
  QList<QString> m_queues[3];
  QHash<quint64, QString> m_inFlight; // attemptId -> relativePath
  quint64 m_nextSubscriptionId = 0;
  quint64 m_nextAttemptId = 0;
  int m_maxInFlight = 32;
};

#endif // DOWNLOADSCHEDULER_H
