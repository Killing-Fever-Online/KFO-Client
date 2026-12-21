#include "webcache.h"

#include "testhttpserver.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

class TestWebCache : public QObject {
  Q_OBJECT

private slots:
  void init();
  void cleanup();
  void manifestDrivesCandidateAndCachesFile();
  void requestExactDownloadsCharacterIni();
  void percentEncodesSpacesInRemoteUrl();
  void missingRemoteFileFailsAndCoolsDown();
  void releaseStopsWaitingTransfer();
  void sharedTicketSurvivesFirstRelease();
  void independentRequestsCompleteTogether();
  void directoryListingParsesIndex();

private:
  QString cacheFilePath(const QString &relativePath) const;
  QByteArray readFile(const QString &path) const;

  std::unique_ptr<TestHttpServer> m_server;
  std::unique_ptr<QTemporaryDir> m_cacheDir;
  std::unique_ptr<WebCache> m_cache;
};

void TestWebCache::init()
{
  m_server = std::make_unique<TestHttpServer>();
  QVERIFY(m_server->listen());
  m_cacheDir = std::make_unique<QTemporaryDir>();
  QVERIFY(m_cacheDir->isValid());
  m_cache = std::make_unique<WebCache>(m_cacheDir->path());
  m_cache->setRemoteBase(m_server->baseUrl());
  QVERIFY(m_cache->remoteAssetsActive());
}

void TestWebCache::cleanup()
{
  m_cache.reset();
  m_cacheDir.reset();
  m_server.reset();
}

QString TestWebCache::cacheFilePath(const QString &relativePath) const
{
  return m_cacheDir->filePath(QStringLiteral("127.0.0.1/base/") + relativePath);
}

QByteArray TestWebCache::readFile(const QString &path) const
{
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return file.readAll();
}

void TestWebCache::manifestDrivesCandidateAndCachesFile()
{
  m_server->respond(QStringLiteral("/base/extensions.json"), 200,
                    QByteArrayLiteral("{\"charicon_extensions\":[\".png\"],"
                                      "\"emote_extensions\":[\".webp\"]}"));
  m_server->respond(QStringLiteral("/base/characters/beatrice/char_icon.png"),
                    200, QByteArrayLiteral("png-bytes"));

  QSignalSpy loaded(m_cache.get(), &WebCache::extensionsLoaded);
  QVERIFY(m_cache->fetchExtensions());
  QTRY_COMPARE_WITH_TIMEOUT(loaded.count(), 1, 5000);

  QSignalSpy files(m_cache.get(), &WebCache::fileDownloaded);
  const AssetTicket ticket = m_cache->requestAsset(
      AssetClass::CharIcon, QStringLiteral("characters/beatrice/char_icon"));
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QCOMPARE(ticket.relativePath, QStringLiteral("characters/beatrice/char_icon.png"));
  QVERIFY(ticket.subscription != 0);
  QCOMPARE(m_cache->pendingDownloads(), 1);

  QTRY_COMPARE_WITH_TIMEOUT(files.count(), 1, 5000);
  QCOMPARE(files.takeFirst().at(0).toString(),
           QStringLiteral("characters/beatrice/char_icon.png"));
  QCOMPARE(readFile(cacheFilePath(QStringLiteral("characters/beatrice/char_icon.png"))),
           QByteArrayLiteral("png-bytes"));
  QVERIFY(m_server->requestedPaths().contains(
      QStringLiteral("/base/characters/beatrice/char_icon.png")));
  QCOMPARE(m_cache->pendingDownloads(), 0);

  const AssetTicket cached = m_cache->requestAsset(
      AssetClass::CharIcon, QStringLiteral("characters/beatrice/char_icon"));
  QCOMPARE(cached.state, AssetAvailability::Cached);
  QCOMPARE(cached.relativePath, QStringLiteral("characters/beatrice/char_icon.png"));
  QCOMPARE(cached.subscription, quint64(0));
  QCOMPARE(m_cache->cachedPath(QStringLiteral("characters/beatrice/char_icon"),
                                  {QStringLiteral(".png")}),
           cacheFilePath(QStringLiteral("characters/beatrice/char_icon.png")));
}

void TestWebCache::requestExactDownloadsCharacterIni()
{
  m_server->respond(QStringLiteral("/base/characters/beatrice/char.ini"), 200,
                    QByteArrayLiteral("[Options]\nname = Beatrice\n"));
  QSignalSpy files(m_cache.get(), &WebCache::fileDownloaded);

  // Original-case callers still resolve to the lowercase server path.
  const AssetTicket ticket =
      m_cache->requestExact(QStringLiteral("Characters/Beatrice/Char.ini"));
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QCOMPARE(ticket.relativePath, QStringLiteral("characters/beatrice/char.ini"));

  QTRY_COMPARE_WITH_TIMEOUT(files.count(), 1, 5000);
  QCOMPARE(files.takeFirst().at(0).toString(),
           QStringLiteral("characters/beatrice/char.ini"));
  QCOMPARE(readFile(cacheFilePath(QStringLiteral("characters/beatrice/char.ini"))),
           QByteArrayLiteral("[Options]\nname = Beatrice\n"));
  QCOMPARE(m_server->requestedPaths(),
           QStringList({QStringLiteral("/base/characters/beatrice/char.ini")}));
}

void TestWebCache::percentEncodesSpacesInRemoteUrl()
{
  m_server->respond(
      QStringLiteral("/base/characters/kaiji%20itou/char_icon.png"), 200,
      QByteArrayLiteral("kaiji-icon"));
  QSignalSpy files(m_cache.get(), &WebCache::fileDownloaded);

  const AssetTicket ticket = m_cache->requestExact(
      QStringLiteral("characters/kaiji itou/char_icon.png"));
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QTRY_COMPARE_WITH_TIMEOUT(files.count(), 1, 5000);

  QCOMPARE(m_server->requestedPaths(),
           QStringList({QStringLiteral("/base/characters/kaiji%20itou/char_icon.png")}));
  QCOMPARE(readFile(cacheFilePath(QStringLiteral("characters/kaiji itou/char_icon.png"))),
           QByteArrayLiteral("kaiji-icon"));
}

void TestWebCache::missingRemoteFileFailsAndCoolsDown()
{
  m_server->respond(QStringLiteral("/base/characters/ghost/char_icon.png"), 404,
                    QByteArrayLiteral("missing"));
  QSignalSpy failed(m_cache.get(), &WebCache::downloadFailed);

  const AssetTicket ticket = m_cache->requestExact(
      QStringLiteral("characters/ghost/char_icon.png"));
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
  QCOMPARE(failed.takeFirst().at(0).toString(),
           QStringLiteral("characters/ghost/char_icon.png"));
  QCOMPARE(m_server->requestedPaths().size(), 1);

  const AssetTicket second = m_cache->requestExact(
      QStringLiteral("characters/ghost/char_icon.png"));
  QCOMPARE(second.state, AssetAvailability::Missing);
  QCOMPARE(m_server->requestedPaths().size(), 1);
}

void TestWebCache::releaseStopsWaitingTransfer()
{
  m_server->respond(QStringLiteral("/base/slow.webp"), 200,
                    QByteArrayLiteral("slow-data"), 300);
  QSignalSpy files(m_cache.get(), &WebCache::fileDownloaded);
  QSignalSpy failed(m_cache.get(), &WebCache::downloadFailed);

  const AssetTicket ticket = m_cache->requestExact(QStringLiteral("slow.webp"));
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  m_cache->release(ticket);
  QCOMPARE(m_cache->pendingDownloads(), 0);

  QTest::qWait(500);
  QCOMPARE(files.count(), 0);
  QCOMPARE(failed.count(), 0);
  QVERIFY(!QFile::exists(cacheFilePath(QStringLiteral("slow.webp"))));
}

void TestWebCache::sharedTicketSurvivesFirstRelease()
{
  m_server->respond(QStringLiteral("/base/shared.webp"), 200,
                    QByteArrayLiteral("shared-data"), 200);
  QSignalSpy files(m_cache.get(), &WebCache::fileDownloaded);

  const AssetTicket first = m_cache->requestExact(QStringLiteral("shared.webp"));
  const AssetTicket second = m_cache->requestExact(QStringLiteral("shared.webp"));
  QCOMPARE(first.state, AssetAvailability::Pending);
  QCOMPARE(second.state, AssetAvailability::Pending);
  QVERIFY(first.subscription != second.subscription);
  QCOMPARE(m_cache->pendingDownloads(), 1);

  m_cache->release(first);
  QCOMPARE(m_cache->pendingDownloads(), 1);
  QTRY_COMPARE_WITH_TIMEOUT(files.count(), 1, 5000);
  QCOMPARE(files.takeFirst().at(0).toString(), QStringLiteral("shared.webp"));
  QCOMPARE(readFile(cacheFilePath(QStringLiteral("shared.webp"))),
           QByteArrayLiteral("shared-data"));
  m_cache->release(second);
  QCOMPARE(m_cache->pendingDownloads(), 0);
}

void TestWebCache::independentRequestsCompleteTogether()
{
  m_server->respond(QStringLiteral("/base/one.webp"), 200,
                    QByteArrayLiteral("one-data"), 150);
  m_server->respond(QStringLiteral("/base/two.webp"), 200,
                    QByteArrayLiteral("two-data"), 150);
  QSignalSpy files(m_cache.get(), &WebCache::fileDownloaded);
  QSignalSpy failed(m_cache.get(), &WebCache::downloadFailed);

  const AssetTicket one =
      m_cache->requestExact(QStringLiteral("one.webp"), FetchPriority::High);
  const AssetTicket two =
      m_cache->requestExact(QStringLiteral("two.webp"), FetchPriority::High);
  QCOMPARE(one.state, AssetAvailability::Pending);
  QCOMPARE(two.state, AssetAvailability::Pending);
  QCOMPARE(m_cache->pendingDownloads(), 2);

  QTRY_COMPARE_WITH_TIMEOUT(files.count(), 2, 5000);
  QCOMPARE(failed.count(), 0);
  QStringList downloaded;
  for (int i = 0; i < files.count(); ++i) {
    downloaded.append(files.at(i).at(0).toString());
  }
  downloaded.sort();
  QCOMPARE(downloaded, QStringList({QStringLiteral("one.webp"),
                                    QStringLiteral("two.webp")}));
  QCOMPARE(m_cache->pendingDownloads(), 0);
}

void TestWebCache::directoryListingParsesIndex()
{
  m_server->respond(QStringLiteral("/base/evidence/"), 200,
                    QByteArrayLiteral("<a href=\"1.png\">1.png</a>"
                                      "<a href=\"folder/\">folder/</a>"));
  QSignalSpy listings(m_cache.get(), &WebCache::directoryListingDownloaded);
  QVERIFY(m_cache->requestDirectory(QStringLiteral("evidence"), 0));

  QTRY_COMPARE_WITH_TIMEOUT(listings.count(), 1, 5000);
  const QList<QVariant> args = listings.takeFirst();
  QCOMPARE(args.at(0).toString(), QStringLiteral("evidence"));
  QCOMPARE(args.at(1).toStringList(), QStringList({QStringLiteral("1.png")}));
  QCOMPARE(args.at(2).toStringList(), QStringList({QStringLiteral("folder")}));
}

QTEST_GUILESS_MAIN(TestWebCache)
#include "tst_webcache.moc"
