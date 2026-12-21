#include "downloadscheduler.h"

#include <QtTest>

class TestDownloadScheduler : public QObject {
  Q_OBJECT

private slots:
  void highPriorityDispatchesBeforeLow();
  void promotionReordersQueuedTransfer();
  void lastSubscriberReleaseRemovesQueuedTransfer();
  void releaseInFlightRequestsAbortAndFreesSlot();
  void capacityLimitsDispatchedRequests();
  void retryKeepsSubscribersAndRequeuesWithNewAttemptId();
  void releaseDuringRetryWaitRemovesTransfer();
  void pendingCountExcludesPrefix();
  void removeTransfersReportsInFlightTransfers();
};

static WebCacheRequest makeRequest(const QString &relativePath,
                                   quint64 generation = 1)
{
  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Asset;
  request.relativePath = relativePath;
  request.url = QUrl(QStringLiteral("https://example.invalid/") + relativePath);
  request.generation = generation;
  request.timeoutMs = 1000;
  return request;
}

void TestDownloadScheduler::highPriorityDispatchesBeforeLow()
{
  DownloadScheduler scheduler(3);
  QVERIFY(scheduler.subscribe(makeRequest(QStringLiteral("low")), FetchPriority::Low).isNewTransfer);
  QVERIFY(scheduler.subscribe(makeRequest(QStringLiteral("normal")), FetchPriority::Normal).isNewTransfer);
  QVERIFY(scheduler.subscribe(makeRequest(QStringLiteral("high")), FetchPriority::High).isNewTransfer);

  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("high"));
  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("normal"));
  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("low"));
  QCOMPARE(scheduler.takeNextReady().attemptId, quint64(0));
  QCOMPARE(scheduler.inFlightCount(), 3);
}

void TestDownloadScheduler::promotionReordersQueuedTransfer()
{
  DownloadScheduler scheduler(2);
  const auto low = scheduler.subscribe(makeRequest(QStringLiteral("a")), FetchPriority::Low);
  scheduler.subscribe(makeRequest(QStringLiteral("b")), FetchPriority::Normal);

  const auto promoted = scheduler.subscribe(makeRequest(QStringLiteral("a")), FetchPriority::High);
  QVERIFY(promoted.promoted);
  QVERIFY(!promoted.isNewTransfer);
  QCOMPARE(promoted.priority, FetchPriority::High);
  QCOMPARE(promoted.attemptId, low.attemptId);

  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("a"));
  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("b"));
}

void TestDownloadScheduler::lastSubscriberReleaseRemovesQueuedTransfer()
{
  DownloadScheduler scheduler;
  const auto first = scheduler.subscribe(makeRequest(QStringLiteral("shared")), FetchPriority::Normal);
  const auto second = scheduler.subscribe(makeRequest(QStringLiteral("shared")), FetchPriority::High);
  QCOMPARE(scheduler.pendingCount(), 1);

  const auto kept = scheduler.release(QStringLiteral("shared"), first.subscriptionId);
  QCOMPARE(kept.action, DownloadScheduler::ReleaseResult::Action::Kept);
  QVERIFY(scheduler.contains(QStringLiteral("shared")));

  const auto removed = scheduler.release(QStringLiteral("shared"), second.subscriptionId);
  QCOMPARE(removed.action, DownloadScheduler::ReleaseResult::Action::Removed);
  QVERIFY(!scheduler.contains(QStringLiteral("shared")));
  QCOMPARE(scheduler.pendingCount(), 0);
  QCOMPARE(scheduler.takeNextReady().attemptId, quint64(0));
}

void TestDownloadScheduler::releaseInFlightRequestsAbortAndFreesSlot()
{
  DownloadScheduler scheduler(1);
  const auto sub = scheduler.subscribe(makeRequest(QStringLiteral("a")), FetchPriority::Normal);
  const WebCacheRequest dispatched = scheduler.takeNextReady();
  QCOMPARE(dispatched.attemptId, sub.attemptId);
  QCOMPARE(scheduler.inFlightCount(), 1);
  QVERIFY(scheduler.isTracked(sub.attemptId));

  const auto released = scheduler.release(QStringLiteral("a"), sub.subscriptionId);
  QCOMPARE(released.action, DownloadScheduler::ReleaseResult::Action::AbortRequested);
  QCOMPARE(released.request.attemptId, sub.attemptId);
  QCOMPARE(scheduler.pendingCount(), 0);
  QVERIFY(!scheduler.isTracked(sub.attemptId));

  // The worker still reports completion for the aborted attempt.
  scheduler.completeAttempt(sub.attemptId);
  QCOMPARE(scheduler.inFlightCount(), 0);
  scheduler.completeAttempt(sub.attemptId); // idempotent
  QCOMPARE(scheduler.inFlightCount(), 0);
}

void TestDownloadScheduler::capacityLimitsDispatchedRequests()
{
  DownloadScheduler scheduler(1);
  scheduler.subscribe(makeRequest(QStringLiteral("first")), FetchPriority::Normal);
  scheduler.subscribe(makeRequest(QStringLiteral("second")), FetchPriority::Normal);

  const WebCacheRequest first = scheduler.takeNextReady();
  QCOMPARE(first.relativePath, QStringLiteral("first"));
  QVERIFY(!scheduler.hasCapacity());
  QCOMPARE(scheduler.takeNextReady().attemptId, quint64(0));

  scheduler.completeAttempt(first.attemptId);
  QVERIFY(scheduler.hasCapacity());
  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("second"));
}

void TestDownloadScheduler::retryKeepsSubscribersAndRequeuesWithNewAttemptId()
{
  DownloadScheduler scheduler(1);
  scheduler.subscribe(makeRequest(QStringLiteral("a")), FetchPriority::High);
  const WebCacheRequest first = scheduler.takeNextReady();
  const quint64 firstAttempt = first.attemptId;

  QVERIFY(scheduler.beginRetryWait(firstAttempt));
  QCOMPARE(scheduler.inFlightCount(), 0);
  QCOMPARE(scheduler.pendingCount(), 1);
  DownloadScheduler::State state = DownloadScheduler::State::Queued;
  QVERIFY(scheduler.stateOf(QStringLiteral("a"), &state));
  QCOMPARE(state, DownloadScheduler::State::RetryWaiting);
  QCOMPARE(scheduler.takeNextReady().attemptId, quint64(0));

  const WebCacheRequest ready = scheduler.makeReady(QStringLiteral("a"), firstAttempt);
  QVERIFY(ready.attemptId != 0);
  QVERIFY(ready.attemptId != firstAttempt);
  QCOMPARE(ready.attempt, first.attempt + 1);
  QCOMPARE(scheduler.takeNextReady().attemptId, ready.attemptId);
  QCOMPARE(scheduler.inFlightCount(), 1);
}

void TestDownloadScheduler::releaseDuringRetryWaitRemovesTransfer()
{
  DownloadScheduler scheduler;
  const auto sub = scheduler.subscribe(makeRequest(QStringLiteral("a")), FetchPriority::Normal);
  const WebCacheRequest first = scheduler.takeNextReady();
  QVERIFY(scheduler.beginRetryWait(first.attemptId));

  const auto released = scheduler.release(QStringLiteral("a"), sub.subscriptionId);
  QCOMPARE(released.action, DownloadScheduler::ReleaseResult::Action::Removed);
  QCOMPARE(scheduler.pendingCount(), 0);
  QCOMPARE(scheduler.makeReady(QStringLiteral("a"), first.attemptId).attemptId, quint64(0));
  QCOMPARE(scheduler.takeNextReady().attemptId, quint64(0));
}

void TestDownloadScheduler::pendingCountExcludesPrefix()
{
  DownloadScheduler scheduler;
  scheduler.subscribe(makeRequest(QStringLiteral("evidence/a.png")), FetchPriority::Normal);
  scheduler.subscribe(makeRequest(QStringLiteral("characters/x/icon.png")), FetchPriority::Normal);
  QCOMPARE(scheduler.pendingCount(), 2);
  QCOMPARE(scheduler.pendingCount(QStringLiteral("evidence/")), 1);
}

void TestDownloadScheduler::removeTransfersReportsInFlightTransfers()
{
  DownloadScheduler scheduler;
  scheduler.subscribe(makeRequest(QStringLiteral("old/inflight"), 1), FetchPriority::Normal);
  scheduler.subscribe(makeRequest(QStringLiteral("old/queued"), 1), FetchPriority::Normal);
  scheduler.subscribe(makeRequest(QStringLiteral("keep/new"), 2), FetchPriority::Normal);
  const WebCacheRequest inFlight = scheduler.takeNextReady();

  const QList<DownloadScheduler::RemovedTransfer> removed =
      scheduler.removeTransfers([](const WebCacheRequest &request) {
        return request.generation == 1;
      });
  QCOMPARE(removed.size(), 2);
  bool sawInFlight = false;
  bool sawQueued = false;
  for (const auto &entry : removed) {
    if (entry.wasInFlight) {
      sawInFlight = true;
      QCOMPARE(entry.request.attemptId, inFlight.attemptId);
    }
    else {
      sawQueued = true;
    }
  }
  QVERIFY(sawInFlight);
  QVERIFY(sawQueued);
  QCOMPARE(scheduler.inFlightCount(), 0);
  QCOMPARE(scheduler.pendingCount(), 1);
  QCOMPARE(scheduler.takeNextReady().relativePath, QStringLiteral("keep/new"));
}

QTEST_GUILESS_MAIN(TestDownloadScheduler)
#include "tst_downloadscheduler.moc"
