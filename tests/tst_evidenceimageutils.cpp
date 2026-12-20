#include "evidenceimageutils.h"

#include <QtTest>

class TestEvidenceImageUtils : public QObject
{
  Q_OBJECT

private slots:
  void localFilesTakePriorityWithoutReorderingRemoteFiles();
  void rejectsNonImagesAndMetadataSidecars();
  void searchFiltersTheWholeListCaseInsensitively();
};

void TestEvidenceImageUtils::localFilesTakePriorityWithoutReorderingRemoteFiles()
{
  const QStringList local = {QStringLiteral("Shared.PNG"),
                             QStringLiteral("local.webp")};
  const QStringList remote = {QStringLiteral("shared.png"),
                              QStringLiteral("remote.webp"),
                              QStringLiteral("REMOTE.WEBP"),
                              QStringLiteral("LOCAL.WEBP"),
                              QStringLiteral("other.png")};

  const QStringList expected = {QStringLiteral("Shared.PNG"),
                                QStringLiteral("local.webp"),
                                QStringLiteral("remote.webp"),
                                QStringLiteral("other.png")};
  QCOMPARE(EvidenceImageUtils::mergeFiles(local, remote), expected);
}

void TestEvidenceImageUtils::rejectsNonImagesAndMetadataSidecars()
{
  QVERIFY(EvidenceImageUtils::isImageFile(QStringLiteral("evidence.webp")));
  QVERIFY(EvidenceImageUtils::isImageFile(QStringLiteral("evidence.PNG")));
  QVERIFY(!EvidenceImageUtils::isImageFile(QStringLiteral("evidence.webp.ini")));
  QVERIFY(!EvidenceImageUtils::isImageFile(QStringLiteral("notes.txt")));
  QVERIFY(!EvidenceImageUtils::isImageFile(QString()));
}

void TestEvidenceImageUtils::searchFiltersTheWholeListCaseInsensitively()
{
  QStringList files;
  for (int i = 0; i < 60; ++i)
  {
    files.append(QString::number(i) + QStringLiteral(".webp"));
  }
  files.append(QStringLiteral("empty.png"));

  QCOMPARE(EvidenceImageUtils::filterByName(files, QStringLiteral("  EMPTY  ")),
           QStringList{QStringLiteral("empty.png")});
  QCOMPARE(EvidenceImageUtils::filterByName(files, QString()), files);
  QVERIFY(EvidenceImageUtils::filterByName(files, QStringLiteral("missing"))
              .isEmpty());
}

QTEST_GUILESS_MAIN(TestEvidenceImageUtils)
#include "tst_evidenceimageutils.moc"
