#include "pendingcharselection.h"

#include <QtTest>

class TestPendingCharSelection : public QObject {
  Q_OBJECT

private slots:
  void matchingDownloadCompletesSelection();
  void unrelatedDownloadAndFailureKeepSelection();
  void matchingFailureClearsSelection();
  void pathMatchIsCaseInsensitive();
  void newRequestReplacesPreviousSelection();
  void emptyCharacterIsNotPending();
};

void TestPendingCharSelection::matchingDownloadCompletesSelection()
{
  PendingCharSelection pending;
  pending.request(QStringLiteral("beatrice"));
  QVERIFY(pending.isPending());

  QCOMPARE(pending.onDownloaded(QStringLiteral("characters/beatrice/char.ini")),
           QStringLiteral("beatrice"));
  QVERIFY(!pending.isPending());
  // A second success has nothing pending to complete.
  QVERIFY(pending.onDownloaded(QStringLiteral("characters/beatrice/char.ini")).isEmpty());
}

void TestPendingCharSelection::unrelatedDownloadAndFailureKeepSelection()
{
  PendingCharSelection pending;
  pending.request(QStringLiteral("beatrice"));

  QVERIFY(pending.onDownloaded(QStringLiteral("characters/kaiji itou/char.ini")).isEmpty());
  QVERIFY(pending.isPending());

  pending.onDownloadFailed(QStringLiteral("characters/kaiji itou/char.ini"));
  QVERIFY(pending.isPending());
  QCOMPARE(pending.characterName(), QStringLiteral("beatrice"));
}

void TestPendingCharSelection::matchingFailureClearsSelection()
{
  PendingCharSelection pending;
  pending.request(QStringLiteral("beatrice"));
  pending.onDownloadFailed(QStringLiteral("characters/beatrice/char.ini"));
  QVERIFY(!pending.isPending());
}

void TestPendingCharSelection::pathMatchIsCaseInsensitive()
{
  PendingCharSelection pending;
  pending.request(QStringLiteral("Kaiji Itou"));
  QCOMPARE(pending.onDownloaded(QStringLiteral("Characters/Kaiji Itou/Char.ini")),
           QStringLiteral("Kaiji Itou"));
}

void TestPendingCharSelection::newRequestReplacesPreviousSelection()
{
  PendingCharSelection pending;
  pending.request(QStringLiteral("kaiji itou"));
  pending.request(QStringLiteral("beatrice"));

  // The previous character's late completion must not complete the new one.
  QVERIFY(pending.onDownloaded(QStringLiteral("characters/kaiji itou/char.ini")).isEmpty());
  QVERIFY(pending.isPending());
  QCOMPARE(pending.onDownloaded(QStringLiteral("characters/beatrice/char.ini")),
           QStringLiteral("beatrice"));
}

void TestPendingCharSelection::emptyCharacterIsNotPending()
{
  PendingCharSelection pending;
  pending.request(QString());
  QVERIFY(!pending.isPending());
  QVERIFY(pending.onDownloaded(QStringLiteral("characters//char.ini")).isEmpty());

  pending.request(QStringLiteral("../escape"));
  QVERIFY(!pending.isPending());
  QVERIFY(pending.onDownloaded(QStringLiteral("escape/char.ini")).isEmpty());
  pending.request(QStringLiteral("Beatrice/Suit"));
  QVERIFY(!pending.isPending());
}

QTEST_GUILESS_MAIN(TestPendingCharSelection)
#include "tst_pendingcharselection.moc"
