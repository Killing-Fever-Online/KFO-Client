#include "directorylisting.h"

#include <QtTest>

class TestDirectoryListing : public QObject
{
  Q_OBJECT

private slots:
  void separatesFilesAndFolders();
  void capsFilesWithoutDroppingFolders();
  void rejectsUnsafeLinks();
};

static QString listingHtml()
{
  return QStringLiteral(
      "<a href=\"../\">../</a>"
      "<a href=\"1.png\">1.png</a>"
      "<a href=\"folder/\">folder/</a>"
      "<a href=\"a%20fedora.webp\">a fedora.webp</a>"
      "<a href=\"FOLDER/\">duplicate</a>"
      "<a href=\"1.png\">duplicate</a>"
      "<a href=\"nested/path.png\">nested</a>"
      "<a href=\"https://example.com/x.png\">absolute</a>"
      "<a href=\"bad?.png\">query</a>"
      "<a href=\"other/\">other/</a>");
}

void TestDirectoryListing::separatesFilesAndFolders()
{
  const DirectoryListing::Result result = DirectoryListing::parse(listingHtml(), 0);
  QCOMPARE(result.files, QStringList({QStringLiteral("1.png"),
                                     QStringLiteral("a fedora.webp")}));
  QCOMPARE(result.folders, QStringList({QStringLiteral("folder"),
                                       QStringLiteral("other")}));
}

void TestDirectoryListing::capsFilesWithoutDroppingFolders()
{
  const DirectoryListing::Result result = DirectoryListing::parse(listingHtml(), 1);
  QCOMPARE(result.files, QStringList({QStringLiteral("1.png")}));
  QCOMPARE(result.folders, QStringList({QStringLiteral("folder"),
                                       QStringLiteral("other")}));
}

void TestDirectoryListing::rejectsUnsafeLinks()
{
  const QString html = QStringLiteral(
      "<a href=\"..\">parent</a>"
      "<a href=\"../secret.png\">parent file</a>"
      "<a href=\"folder//\">nested</a>"
      "<a href=\"C:\\temp\\secret.png\">absolute</a>"
      "<a href=\"bad#fragment.png\">fragment</a>");
  const DirectoryListing::Result result = DirectoryListing::parse(html, 0);
  QVERIFY(result.files.isEmpty());
  QVERIFY(result.folders.isEmpty());
}

QTEST_GUILESS_MAIN(TestDirectoryListing)
#include "tst_directorylisting.moc"
