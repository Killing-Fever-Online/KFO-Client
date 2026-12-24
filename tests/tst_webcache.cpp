#include "webcache.h"

#include "testhttpserver.h"
#include "webcacheretry.h"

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
  void missingFileStaysMissingAfterRetryCooldown();
  void themePathsAreNeverRequested();
  void releaseStopsWaitingTransfer();
  void sharedTicketSurvivesFirstRelease();
  void independentRequestsCompleteTogether();
  void directoryListingParsesIndex();
  void directoryListingDecodesCustomObjectionNames();
  void probeRacesCandidatesAndResolvesFirstHit();
  void customObjectionSoundProbeReachesCharacterFolder();
  void probeReportsFailureWhenEveryCandidateFails();
  void probeReleasesRemainingCandidatesAfterHit();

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

void TestWebCache::missingFileStaysMissingAfterRetryCooldown()
{
  m_server->respond(QStringLiteral("/base/characters/ghost/portrait.webp"), 404,
                    QByteArrayLiteral("missing"));
  QSignalSpy failed(m_cache.get(), &WebCache::downloadFailed);

  const AssetTicket ticket = m_cache->requestExact(
      QStringLiteral("characters/ghost/portrait.webp"));
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
  QCOMPARE(m_server->requestedPaths().size(), 1);

  // Wait out the retry policy's failure cooldown: a 404 is still a 404, so
  // the path must not be requested from the server again this session.
  QTest::qWait(WebCacheRetryPolicy::PermanentFailureCacheMs + 500);
  const AssetTicket again = m_cache->requestExact(
      QStringLiteral("characters/ghost/portrait.webp"));
  QCOMPARE(again.state, AssetAvailability::Missing);
  QCOMPARE(m_server->requestedPaths().size(), 1);
}

void TestWebCache::themePathsAreNeverRequested()
{
  // Themes ship with the client: no theme path may reach the asset server.
  const AssetTicket exact = m_cache->requestExact(
      QStringLiteral("themes/default/courtroom_fonts.ini"));
  QCOMPARE(exact.state, AssetAvailability::Missing);

  const AssetTicket asset = m_cache->requestAsset(
      AssetClass::Emote, QStringLiteral("themes/default/server/sticker/x"));
  QCOMPARE(asset.state, AssetAvailability::Missing);

  const AssetProbeTicket probe = m_cache->requestFirstAvailable(
      AssetClass::Sfx, {QStringLiteral("themes/default/sounds/0"),
                        QStringLiteral("themes/default/server/0")});
  QCOMPARE(probe.state, AssetAvailability::Missing);

  QTest::qWait(50);
  QCOMPARE(m_server->requestedPaths().size(), 0);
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

void TestWebCache::directoryListingDecodesCustomObjectionNames()
{
  // The custom_objections listings as the asset host serves them: percent
  // encoded hrefs (spaces, "!", brackets) and a character folder with a space.
  m_server->respond(QStringLiteral("/base/characters/housemd/custom_objections/"),
                    200, QByteArrayLiteral(
                             "<a href=\"../\">../</a>"
                             "<a href=\"huh%21.opus\">huh!.opus</a>"
                             "<a href=\"huh%21.webp\">huh!.webp</a>"
                             "<a href=\"persona%21.opus\">persona!.opus</a>"
                             "<a href=\"persona%21.webp\">persona!.webp</a>"));
  m_server->respond(QStringLiteral("/base/characters/beatrice%20aa/custom_objections/"),
                    200, QByteArrayLiteral(
                             "<a href=\"../\">../</a>"
                             "<a href=\"blue%20truth%20%28x2%29.opus\">blue truth (x2).opus</a>"
                             "<a href=\"blue%20truth%20%28x2%29.webp\">blue truth (x2).webp</a>"
                             "<a href=\"blue%20truth.opus\">blue truth.opus</a>"
                             "<a href=\"blue%20truth.webp\">blue truth.webp</a>"));
  QSignalSpy listings(m_cache.get(), &WebCache::directoryDownloaded);

  QVERIFY(m_cache->requestDirectory(QStringLiteral("characters/housemd/custom_objections")));
  QVERIFY(m_cache->requestDirectory(QStringLiteral("characters/beatrice aa/custom_objections")));

  QTRY_COMPARE_WITH_TIMEOUT(listings.count(), 2, 5000);
  QHash<QString, QStringList> byPath;
  for (int i = 0; i < listings.count(); ++i)
  {
    const QList<QVariant> args = listings.at(i);
    byPath.insert(args.at(0).toString(), args.at(1).toStringList());
  }
  QCOMPARE(byPath.value(QStringLiteral("characters/housemd/custom_objections")),
           QStringList({QStringLiteral("huh!.opus"), QStringLiteral("huh!.webp"),
                        QStringLiteral("persona!.opus"), QStringLiteral("persona!.webp")}));
  QCOMPARE(byPath.value(QStringLiteral("characters/beatrice aa/custom_objections")),
           QStringList({QStringLiteral("blue truth (x2).opus"),
                        QStringLiteral("blue truth (x2).webp"),
                        QStringLiteral("blue truth.opus"),
                        QStringLiteral("blue truth.webp")}));
}

void TestWebCache::probeRacesCandidatesAndResolvesFirstHit()
{
  const QStringList candidates = {
      QStringLiteral("characters/x/sounds/objection.opus"),
      QStringLiteral("characters/x/sounds/objection.mp3"),
      QStringLiteral("characters/x/sounds/objection.wav"),
      QStringLiteral("characters/x/sounds/objection.ogg"),
      QStringLiteral("misc/default/objection.opus"),
      QStringLiteral("misc/default/objection.mp3"),
      QStringLiteral("misc/default/objection.wav"),
      QStringLiteral("misc/default/objection.ogg"),
  };
  for (const QString &candidate : candidates) {
    if (candidate == QStringLiteral("misc/default/objection.wav")) {
      m_server->respond(QStringLiteral("/base/") + candidate, 200,
                        QByteArrayLiteral("objection-sound"));
    }
    else {
      m_server->respond(QStringLiteral("/base/") + candidate, 404,
                        QByteArrayLiteral("missing"), 25);
    }
  }
  QSignalSpy downloads(m_cache.get(), &WebCache::fileDownloaded);
  QSignalSpy probes(m_cache.get(), &WebCache::probeFinished);

  const AssetProbeTicket ticket = m_cache->requestFirstAvailable(
      AssetClass::Sfx,
      {QStringLiteral("characters/x/sounds/objection"),
       QStringLiteral("misc/default/objection")});
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QVERIFY(ticket.probe != 0);

  QTRY_COMPARE_WITH_TIMEOUT(probes.count(), 1, 5000);
  const QList<QVariant> args = probes.takeFirst();
  QCOMPARE(args.at(0).toULongLong(), static_cast<qulonglong>(ticket.probe));
  QCOMPARE(args.at(1).toString(),
           QStringLiteral("misc/default/objection.wav"));
  QVERIFY(downloads.count() >= 1);
  QCOMPARE(downloads.last().at(0).toString(),
           QStringLiteral("misc/default/objection.wav"));
  QCOMPARE(readFile(cacheFilePath(QStringLiteral("misc/default/objection.wav"))),
           QByteArrayLiteral("objection-sound"));
  // The winning candidate is only reached after its predecessors fail; a
  // sequential probe would never have two requests in flight at once.
  QVERIFY2(m_server->maxActiveRequests() >= 2,
           qPrintable(QStringLiteral("max active requests: %1")
                          .arg(m_server->maxActiveRequests())));
  QTRY_COMPARE_WITH_TIMEOUT(m_cache->pendingDownloads(), 0, 5000);
}

void TestWebCache::customObjectionSoundProbeReachesCharacterFolder()
{
  // Same base-path order get_sfx_paths() produces for a multi custom objection
  // sound: the character "sounds/" spelling first, the character folder itself
  // second, then the misc/theme/general fallbacks.
  const QStringList basePaths = {
      QStringLiteral("characters/beatrice aa/sounds/custom_objections/blue truth (x2)"),
      QStringLiteral("characters/beatrice aa/custom_objections/blue truth (x2)"),
      QStringLiteral("themes/AOHDDark/misc/default/sounds/custom_objections/blue truth (x2)"),
      QStringLiteral("themes/AOHDDark/misc/default/custom_objections/blue truth (x2)"),
      QStringLiteral("misc/default/sounds/custom_objections/blue truth (x2)"),
      QStringLiteral("misc/default/custom_objections/blue truth (x2)"),
      QStringLiteral("themes/AOHDDark/sounds/custom_objections/blue truth (x2)"),
      QStringLiteral("themes/AOHDDark/custom_objections/blue truth (x2)"),
      QStringLiteral("themes/default/sounds/custom_objections/blue truth (x2)"),
      QStringLiteral("themes/default/custom_objections/blue truth (x2)"),
      QStringLiteral("sounds/custom_objections/blue truth (x2)"),
      QStringLiteral("custom_objections/blue truth (x2)"),
      QStringLiteral("sounds/general/custom_objections/blue truth (x2)"),
  };
  const QString winner =
      QStringLiteral("characters/beatrice aa/custom_objections/blue truth (x2).opus");
  auto encodedForms = [](const QString &candidate) {
    QString spaced = candidate;
    spaced.replace(QLatin1Char(' '), QStringLiteral("%20"));
    QString fully = spaced;
    fully.replace(QLatin1Char('('), QStringLiteral("%28"));
    fully.replace(QLatin1Char(')'), QStringLiteral("%29"));
    return QStringList{spaced, fully};
  };
  for (const QString &base : basePaths) {
    for (const QString &extension : {QStringLiteral(".opus"), QStringLiteral(".mp3"),
                                     QStringLiteral(".wav"), QStringLiteral(".ogg")}) {
      const QString candidate = base + extension;
      const bool isWinner = candidate == winner;
      for (const QString &form : encodedForms(candidate)) {
        m_server->respond(QStringLiteral("/base/") + form,
                          isWinner ? 200 : 404,
                          isWinner ? QByteArrayLiteral("blue-truth-sound")
                                   : QByteArrayLiteral("missing"));
      }
    }
  }
  QSignalSpy probes(m_cache.get(), &WebCache::probeFinished);
  const AssetProbeTicket ticket =
      m_cache->requestFirstAvailable(AssetClass::Sfx, basePaths);
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QTRY_COMPARE_WITH_TIMEOUT(probes.count(), 1, 8000);
  QCOMPARE(probes.takeFirst().at(1).toString(), winner);
}

void TestWebCache::probeReportsFailureWhenEveryCandidateFails()
{
  const QString base = QStringLiteral("characters/ghost/sounds/ghost");
  for (const QString &extension : {QStringLiteral(".opus"), QStringLiteral(".mp3"),
                                   QStringLiteral(".wav"), QStringLiteral(".ogg")}) {
    m_server->respond(QStringLiteral("/base/") + base + extension, 404,
                      QByteArrayLiteral("missing"));
  }
  QSignalSpy probes(m_cache.get(), &WebCache::probeFinished);

  const AssetProbeTicket ticket =
      m_cache->requestFirstAvailable(AssetClass::Sfx, {base});
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QVERIFY(ticket.probe != 0);

  QTRY_COMPARE_WITH_TIMEOUT(probes.count(), 1, 5000);
  const QList<QVariant> args = probes.takeFirst();
  QCOMPARE(args.at(0).toULongLong(), static_cast<qulonglong>(ticket.probe));
  QVERIFY(args.at(1).toString().isEmpty());
  QTRY_COMPARE_WITH_TIMEOUT(m_cache->pendingDownloads(), 0, 5000);

  // Every candidate is cooling down now, so the probe resolves as missing
  // without touching the server again.
  const int requestsBefore = m_server->requestedPaths().size();
  const AssetProbeTicket second =
      m_cache->requestFirstAvailable(AssetClass::Sfx, {base});
  QCOMPARE(second.state, AssetAvailability::Missing);
  QCOMPARE(second.probe, quint64(0));
  QCOMPARE(m_server->requestedPaths().size(), requestsBefore);
}

void TestWebCache::probeReleasesRemainingCandidatesAfterHit()
{
  const QString fast = QStringLiteral("characters/y/sounds/objection.opus");
  const QString slow = QStringLiteral("characters/y/sounds/objection.mp3");
  m_server->respond(QStringLiteral("/base/") + fast, 200,
                    QByteArrayLiteral("fast-sound"), 20);
  m_server->respond(QStringLiteral("/base/") + slow, 200,
                    QByteArrayLiteral("slow-sound"), 250);
  m_server->respond(QStringLiteral("/base/characters/y/sounds/objection.wav"),
                    200, QByteArrayLiteral("slow-sound"), 250);
  m_server->respond(QStringLiteral("/base/characters/y/sounds/objection.ogg"),
                    200, QByteArrayLiteral("slow-sound"), 250);
  QSignalSpy probes(m_cache.get(), &WebCache::probeFinished);

  const AssetProbeTicket ticket = m_cache->requestFirstAvailable(
      AssetClass::Sfx, {QStringLiteral("characters/y/sounds/objection")});
  QCOMPARE(ticket.state, AssetAvailability::Pending);
  QTRY_COMPARE_WITH_TIMEOUT(probes.count(), 1, 5000);
  QCOMPARE(probes.takeFirst().at(1).toString(), fast);

  QCOMPARE(m_cache->pendingDownloads(), 0);
  QTest::qWait(400);
  QVERIFY(!QFile::exists(cacheFilePath(slow)));
  QVERIFY(!QFile::exists(cacheFilePath(
      QStringLiteral("characters/y/sounds/objection.wav"))));
  QCOMPARE(probes.count(), 0);
}

QTEST_GUILESS_MAIN(TestWebCache)
#include "tst_webcache.moc"
