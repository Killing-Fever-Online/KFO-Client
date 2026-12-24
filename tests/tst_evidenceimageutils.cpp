#include "evidenceimageutils.h"

#include <QtTest>

class TestEvidenceImageUtils : public QObject
{
  Q_OBJECT

private slots:
  void localFilesTakePriorityWithoutReorderingRemoteFiles();
  void rejectsNonImagesAndMetadataSidecars();
  void searchFiltersTheWholeListCaseInsensitively();
  void evidencePathsPreserveSubfolders();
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

void TestEvidenceImageUtils::evidencePathsPreserveSubfolders()
{
  QVERIFY(EvidenceImageUtils::isEvidenceListing(QStringLiteral("evidence")));
  QVERIFY(EvidenceImageUtils::isEvidenceListing(QStringLiteral("evidence/cases")));
  QVERIFY(!EvidenceImageUtils::isEvidenceListing(QStringLiteral("evidence2")));
  QVERIFY(!EvidenceImageUtils::isEvidenceListing(QStringLiteral("../evidence")));
  QCOMPARE(EvidenceImageUtils::evidenceSubdirectory(QStringLiteral("evidence")),
           QString());
  QCOMPARE(EvidenceImageUtils::evidenceSubdirectory(
               QStringLiteral("evidence/cases/2026")),
           QStringLiteral("cases/2026"));
  QCOMPARE(EvidenceImageUtils::qualifiedName(QStringLiteral("cases"),
                                              QStringLiteral("empty.png")),
           QStringLiteral("cases/empty.png"));
  QCOMPARE(EvidenceImageUtils::qualifiedName(QString(), QStringLiteral("empty.png")),
           QStringLiteral("empty.png"));
}

QTEST_GUILESS_MAIN(TestEvidenceImageUtils)
#include "tst_evidenceimageutils.moc"
