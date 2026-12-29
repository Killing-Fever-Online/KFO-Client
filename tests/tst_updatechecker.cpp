#include "updatechecker.h"

#include "testhttpserver.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QtTest>

namespace {
const QString kFeedPath = QStringLiteral("/releases?per_page=100");

QByteArray releaseJson(const QString &tag, const QString &publishedAt,
                       bool prerelease)
{
  return QStringLiteral(R"({"tag_name":"%1","name":"%1","published_at":"%2",)"
                        R"("draft":false,"prerelease":%3})")
      .arg(tag, publishedAt,
           prerelease ? QStringLiteral("true") : QStringLiteral("false"))
      .toUtf8();
}

QByteArray releaseList(const QList<QByteArray> &entries)
{
  return "[" + entries.join(',') + "]";
}

struct CheckOutcome {
  bool finished = false;
  UpdateChecker::Result result = UpdateChecker::Result::Failed;
  QString tagName;
};

CheckOutcome runCheck(TestHttpServer &server, int status, const QByteArray &body,
                      const BuildIdentity &build)
{
  server.respond(kFeedPath, status, body);
  UpdateChecker checker(server.url(kFeedPath), build);

  CheckOutcome outcome;
  QObject::connect(&checker, &UpdateChecker::finished, &checker,
                   [&outcome](UpdateChecker::Result result,
                              const AppRelease &release) {
                     outcome.finished = true;
                     outcome.result = result;
                     outcome.tagName = release.tagName;
                   });
  checker.check();

  QElapsedTimer timer;
  timer.start();
  while (!outcome.finished && timer.elapsed() < 5000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  return outcome;
}

BuildIdentity taggedBuild(const QString &tag)
{
  return BuildIdentity{tag, tag, {}};
}
} // namespace

class TestUpdateChecker : public QObject {
  Q_OBJECT

private slots:
  void feedUrlIsTheGitHubRestEndpoint();
  void newerReleaseIsOffered();
  void currentReleaseIsUpToDate();
  void nonJsonResponseFails();
  void httpErrorFails();
  void prereleaseIsSkippedForStableBuild();
  void prereleaseIsOfferedForPrereleaseBuild();
};

void TestUpdateChecker::feedUrlIsTheGitHubRestEndpoint()
{
  QCOMPARE(updateReleasesUrl().toString(),
           QStringLiteral("https://api.github.com/repos/Killing-Fever-Online/"
                          "KFO-Client/releases?per_page=100"));
}

void TestUpdateChecker::newerReleaseIsOffered()
{
  TestHttpServer server;
  QVERIFY(server.listen());

  const QByteArray feed = releaseList({
      releaseJson("nonary-ultra-plus", "2026-12-28T13:19:11Z", false),
      releaseJson("1.0.0", "2026-12-25T21:54:57Z", false),
  });

  const CheckOutcome outcome = runCheck(server, 200, feed, taggedBuild("1.0.0"));

  QVERIFY(outcome.finished);
  QVERIFY(outcome.result == UpdateChecker::Result::UpdateAvailable);
  QCOMPARE(outcome.tagName, QStringLiteral("nonary-ultra-plus"));
}

void TestUpdateChecker::currentReleaseIsUpToDate()
{
  TestHttpServer server;
  QVERIFY(server.listen());

  const QByteArray feed = releaseList({
      releaseJson("nonary-ultra-plus", "2026-12-28T13:19:11Z", false),
      releaseJson("1.0.0", "2026-12-25T21:54:57Z", false),
  });

  const CheckOutcome outcome =
      runCheck(server, 200, feed, taggedBuild("nonary-ultra-plus"));

  QVERIFY(outcome.finished);
  QVERIFY(outcome.result == UpdateChecker::Result::UpToDate);
}

void TestUpdateChecker::nonJsonResponseFails()
{
  TestHttpServer server;
  QVERIFY(server.listen());

  const CheckOutcome outcome = runCheck(
      server, 200, QByteArrayLiteral("<!DOCTYPE html><html></html>"),
      taggedBuild("1.0.0"));

  QVERIFY(outcome.finished);
  QVERIFY(outcome.result == UpdateChecker::Result::Failed);
}

void TestUpdateChecker::httpErrorFails()
{
  TestHttpServer server;
  QVERIFY(server.listen());

  const CheckOutcome outcome =
      runCheck(server, 406, QByteArray(), taggedBuild("1.0.0"));

  QVERIFY(outcome.finished);
  QVERIFY(outcome.result == UpdateChecker::Result::Failed);
}

void TestUpdateChecker::prereleaseIsSkippedForStableBuild()
{
  TestHttpServer server;
  QVERIFY(server.listen());

  const QByteArray feed = releaseList({
      releaseJson("next-beta", "2026-12-30T10:00:00Z", true),
      releaseJson("nonary-ultra-plus", "2026-12-28T13:19:11Z", false),
      releaseJson("1.0.0", "2026-12-25T21:54:57Z", false),
  });

  const CheckOutcome outcome = runCheck(server, 200, feed, taggedBuild("1.0.0"));

  QVERIFY(outcome.finished);
  QVERIFY(outcome.result == UpdateChecker::Result::UpdateAvailable);
  QCOMPARE(outcome.tagName, QStringLiteral("nonary-ultra-plus"));
}

void TestUpdateChecker::prereleaseIsOfferedForPrereleaseBuild()
{
  TestHttpServer server;
  QVERIFY(server.listen());

  const QByteArray feed = releaseList({
      releaseJson("next-beta", "2026-12-30T10:00:00Z", true),
      releaseJson("nonary-ultra-plus", "2026-12-28T13:19:11Z", false),
      releaseJson("1.0.0", "2026-12-25T21:54:57Z", false),
      releaseJson("prev-beta", "2026-12-16T10:00:00Z", true),
  });

  const CheckOutcome outcome =
      runCheck(server, 200, feed, taggedBuild("prev-beta"));

  QVERIFY(outcome.finished);
  QVERIFY(outcome.result == UpdateChecker::Result::UpdateAvailable);
  QCOMPARE(outcome.tagName, QStringLiteral("next-beta"));
}

QTEST_GUILESS_MAIN(TestUpdateChecker)
#include "tst_updatechecker.moc"
