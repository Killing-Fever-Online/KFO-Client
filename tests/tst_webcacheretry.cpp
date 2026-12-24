#include "webcacheretry.h"

#include <QNetworkReply>
#include <QtTest>

class TestWebCacheRetry : public QObject
{
  Q_OBJECT

private slots:
  void transientFailuresRetryWithBackoff();
  void notFoundHasFiniteNegativeCache();
  void serverErrorsAreTransient();
  void permanentClientErrorsDoNotRetry();
  void fileErrorsDoNotRepeatNetworkRequests();
  void successHasNoFailureAction();
};

void TestWebCacheRetry::transientFailuresRetryWithBackoff()
{
  const auto first = WebCacheRetryPolicy::decide(
      1, 0, QNetworkReply::TimeoutError, false);
  QVERIFY(first.retry);
  QCOMPARE(first.retryDelayMs, WebCacheRetryPolicy::InitialRetryDelayMs);
  QCOMPARE(first.failureCacheMs, 0);

  const auto second = WebCacheRetryPolicy::decide(
      2, 0, QNetworkReply::TimeoutError, false);
  QVERIFY(second.retry);
  QCOMPARE(second.retryDelayMs, WebCacheRetryPolicy::InitialRetryDelayMs * 2);

  const auto final = WebCacheRetryPolicy::decide(
      3, 0, QNetworkReply::TimeoutError, false);
  QVERIFY(!final.retry);
  QCOMPARE(final.failureCacheMs, WebCacheRetryPolicy::TransientFailureCacheMs);
}

void TestWebCacheRetry::notFoundHasFiniteNegativeCache()
{
  const auto decision = WebCacheRetryPolicy::decide(
      1, 404, QNetworkReply::ContentNotFoundError, false);
  QVERIFY(!decision.retry);
  QVERIFY(decision.failureCacheMs > 0);
  QVERIFY(decision.failureCacheMs <= 30000);
}

void TestWebCacheRetry::serverErrorsAreTransient()
{
  for (const int status : {500, 502, 503}) {
    const auto decision = WebCacheRetryPolicy::decide(
        1, status, QNetworkReply::InternalServerError, false);
    QVERIFY2(decision.retry, qPrintable(QString::number(status)));
  }
}

void TestWebCacheRetry::permanentClientErrorsDoNotRetry()
{
  for (const int status : {400, 403, 404, 410}) {
    const auto decision = WebCacheRetryPolicy::decide(
        1, status, QNetworkReply::ContentNotFoundError, false);
    QVERIFY2(!decision.retry, qPrintable(QString::number(status)));
    QVERIFY(decision.failureCacheMs > 0);
  }

  const auto rateLimited = WebCacheRetryPolicy::decide(
      1, 429, QNetworkReply::UnknownContentError, false);
  QVERIFY(rateLimited.retry);
}

void TestWebCacheRetry::fileErrorsDoNotRepeatNetworkRequests()
{
  const auto decision = WebCacheRetryPolicy::decide(1, 200, 0, true);
  QVERIFY(!decision.retry);
  QCOMPARE(decision.failureCacheMs, WebCacheRetryPolicy::TransientFailureCacheMs);
}

void TestWebCacheRetry::successHasNoFailureAction()
{
  const auto decision = WebCacheRetryPolicy::decide(1, 200, 0, false);
  QVERIFY(!decision.retry);
  QCOMPARE(decision.retryDelayMs, 0);
  QCOMPARE(decision.failureCacheMs, 0);
}

QTEST_GUILESS_MAIN(TestWebCacheRetry)
#include "tst_webcacheretry.moc"
