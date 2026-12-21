#include "backgroundpending.h"

#include <QtTest>

class TestBackgroundPending : public QObject {
  Q_OBJECT

private slots:
  void warmUpFinishesWithoutPresenting();
  void displayRequestPresentsWhenFinished();
  void warmUpJoiningDisplayRequestKeepsPresenting();
  void newWarmUpReplacesDisplayWait();
  void finishIgnoresUnrelatedDownloads();
  void presentationOutlivesImageForMetadataReload();
};

void TestBackgroundPending::warmUpFinishesWithoutPresenting()
{
  BackgroundPending pending;
  QVERIFY(!pending.isWaiting());

  pending.begin(QStringLiteral("def"), false,
                QStringLiteral("background/cafe/defense.webp"), false);
  QVERIFY(pending.isWaiting());
  QVERIFY(!pending.isPresenting());

  QVERIFY(pending.finish(QStringLiteral("background/cafe/defense.webp")));
  QVERIFY(!pending.isWaiting());
  // The prefetched background must not be shown before the message is.
  QVERIFY(!pending.isPresenting());
  QCOMPARE(pending.request().position, QStringLiteral("def"));
  QCOMPARE(pending.request().desk, false);
}

void TestBackgroundPending::displayRequestPresentsWhenFinished()
{
  BackgroundPending pending;
  pending.begin(QStringLiteral("wit"), true,
                QStringLiteral("background/cafe/witness_overlay.webp"), true);
  QVERIFY(pending.isPresenting());

  QVERIFY(pending.finish(QStringLiteral("background/cafe/witness_overlay.webp")));
  QVERIFY(pending.isPresenting());
  QCOMPARE(pending.request().position, QStringLiteral("wit"));
  QCOMPARE(pending.request().desk, true);
}

void TestBackgroundPending::warmUpJoiningDisplayRequestKeepsPresenting()
{
  const QString path = QStringLiteral("background/cafe/defense.webp");
  BackgroundPending pending;
  pending.begin(QStringLiteral("def"), false, path, true);

  // A message prefetch for the same background must not turn the visible
  // load into a silent one.
  pending.begin(QStringLiteral("def"), false, path, false);
  QVERIFY(pending.isPresenting());
  QVERIFY(pending.isWaiting());
}

void TestBackgroundPending::newWarmUpReplacesDisplayWait()
{
  BackgroundPending pending;
  pending.begin(QStringLiteral("def"), false,
                QStringLiteral("background/old/defense.webp"), true);
  pending.begin(QStringLiteral("pro"), false,
                QStringLiteral("background/new/prosecution.webp"), false);
  QVERIFY(!pending.isPresenting());

  // The replaced download no longer ends the wait.
  QVERIFY(!pending.finish(QStringLiteral("background/old/defense.webp")));
  QVERIFY(pending.isWaiting());
  QVERIFY(pending.finish(QStringLiteral("background/new/prosecution.webp")));
  QVERIFY(!pending.isWaiting());
  QVERIFY(!pending.isPresenting());
  QCOMPARE(pending.request().position, QStringLiteral("pro"));
}

void TestBackgroundPending::finishIgnoresUnrelatedDownloads()
{
  BackgroundPending pending;
  pending.begin(QStringLiteral("def"), false,
                QStringLiteral("background/cafe/defense.webp"), false);
  QVERIFY(!pending.finish(QStringLiteral("background/cafe/defense.webp.ini")));
  QVERIFY(!pending.finish(QStringLiteral("background/cafe/design.ini")));
  QVERIFY(pending.isWaiting());
}

void TestBackgroundPending::presentationOutlivesImageForMetadataReload()
{
  BackgroundPending pending;
  pending.begin(QStringLiteral("def"), false,
                QStringLiteral("background/cafe/defense.webp"), true);
  QVERIFY(pending.finish(QStringLiteral("background/cafe/defense.webp")));
  // The metadata arriving after the image still refreshes the shown load.
  QVERIFY(pending.isPresenting());

  pending.clearPresentation();
  QVERIFY(!pending.isPresenting());
}

QTEST_GUILESS_MAIN(TestBackgroundPending)
#include "tst_backgroundpending.moc"
