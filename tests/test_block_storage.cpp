#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include "core/catalog/CatalogItem.h"
#include "core/catalog/CatalogListModel.h"
#include "core/catalog/FolderItem.h"
#include "core/models.h"
#include "core/playlist/PlaylistBlockSync.h"
#include "core/playlist/PlaylistListModel.h"
#include "core/storage/AppPaths.h"
#include "core/storage/BlockModels.h"
#include "core/storage/BlockRepository.h"
#include "core/storage/BlockTemplateLoader.h"
#include "core/storage/DataBootstrap.h"
#include "core/storage/MediaPathResolver.h"
#include "ui/widgets/playlist/PlaylistItemDelegate.h"
#include "ui/widgets/playlist/PlaylistView.h"

namespace {
bool writeTextFile(const QString &path, const QByteArray &data) {
  QFileInfo fi(path);
  QDir().mkpath(fi.absolutePath());
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return false;
  }
  const qint64 written = f.write(data);
  f.close();
  return written == data.size();
}
} // namespace

class TestBlockStorage : public QObject {
  Q_OBJECT

private slots:
  void bootstrapCreatesHalfHourDefaultTemplateWithoutOverwrite();
  void weekdayNumberingAndTemplateCascade();
  void sqliteYearPartitioningAndPersistenceRoundTrip();
  void softDeleteForServerItemsAndMoveAcrossBlocks();
  void loadDayFromTimeSelectsOngoingBlock();
  void playlistBlockSyncPersistsAllMutationsInRealTime();
  void catalogUriParsingResolutionAndDragDrop();
  void debouncedPersistenceCoalescesRapidMutations();
  void blockLocallyModifiedFlagPersistsOnUserMutations();
  void sqliteQueryPlansAvoidTempBTreeAndFilterByTime();
  void catalogUriMirrorActivePathAndScaleBenchmark();
};

void TestBlockStorage::bootstrapCreatesHalfHourDefaultTemplateWithoutOverwrite() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  const DataBootstrapResult res1 = DataBootstrap::initialize(tempDir.path());
  QVERIFY2(res1.ok, qPrintable(res1.errorMessage));
  QVERIFY(QFileInfo::exists(AppPaths::blockTemplatesDir(tempDir.path())));

  const QString defaultTplPath =
      AppPaths::defaultBlockTemplatePath(tempDir.path());
  QVERIFY(QFileInfo::exists(defaultTplPath));

  QVector<ScheduleBlock> blocks;
  QString err;
  QVERIFY2(BlockTemplateLoader::loadTemplateFile(
               defaultTplPath, QDate(2026, 11, 30), blocks, &err),
           qPrintable(err));
  QCOMPARE(blocks.size(), 48);
  QCOMPARE(blocks.first().time, QStringLiteral("00:00"));
  QCOMPARE(blocks.at(1).time, QStringLiteral("00:30"));
  QCOMPARE(blocks.last().time, QStringLiteral("23:30"));

  // Customizing default.json must NOT be overwritten on subsequent bootstrap
  const QByteArray customJson =
      R"({"version":1,"blocks":[{"time":"08:00","title":"Morning","commercial":[],"music":[]}]})";
  QVERIFY(writeTextFile(defaultTplPath, customJson));

  const DataBootstrapResult res2 = DataBootstrap::initialize(tempDir.path());
  QVERIFY(res2.ok);
  QVERIFY(BlockTemplateLoader::loadTemplateFile(
      defaultTplPath, QDate(2026, 11, 30), blocks));
  QCOMPARE(blocks.size(), 1);
  QCOMPARE(blocks.first().time, QStringLiteral("08:00"));
  QCOMPARE(blocks.first().title, QStringLiteral("Morning"));
}

void TestBlockStorage::weekdayNumberingAndTemplateCascade() {
  // 1=Sunday, 2=Monday, ..., 7=Saturday
  QCOMPARE(AppPaths::weekdayNumberSundayFirst(QDate(2026, 11, 29)), 1); // Sun
  QCOMPARE(AppPaths::weekdayNumberSundayFirst(QDate(2026, 11, 30)), 2); // Mon
  QCOMPARE(AppPaths::weekdayNumberSundayFirst(QDate(2026, 12, 5)), 7);  // Sat

  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path(), false, false).ok);

  // Without any template files -> programmatic 48 half-hour fallback
  QString usedPath;
  const QDate monday(2026, 11, 30);
  QVector<ScheduleBlock> fallbackBlocks =
      BlockTemplateLoader::loadTemplateForDate(tempDir.path(), monday,
                                               &usedPath);
  QVERIFY(usedPath.isEmpty());
  QCOMPARE(fallbackBlocks.size(), 48);
  QCOMPARE(fallbackBlocks.first().origin, ItemOrigin::Template);

  // Add default.json -> should be picked up for Monday
  const QByteArray defaultJson =
      R"({"version":1,"blocks":[{"time":"10:00","title":"Default Show","commercial":[],"music":[]}]})";
  QVERIFY(writeTextFile(AppPaths::defaultBlockTemplatePath(tempDir.path()),
                        defaultJson));

  QVector<ScheduleBlock> fromDefault =
      BlockTemplateLoader::loadTemplateForDate(tempDir.path(), monday,
                                               &usedPath);
  QCOMPARE(usedPath, AppPaths::defaultBlockTemplatePath(tempDir.path()));
  QCOMPARE(fromDefault.size(), 1);
  QCOMPARE(fromDefault.first().title, QStringLiteral("Default Show"));

  // Add 2.json (Monday) -> takes precedence over default.json
  const QByteArray mondayJson = R"({
    "version": 1,
    "blocks": [
      {
        "time": "14:00",
        "title": "Segunda Especial",
        "commercial": [
          {
            "type": "media",
            "mediaType": "commercial",
            "title": "Spot 01",
            "path": "catalog://comerciais/spot01.mp3",
            "durationMs": 30000
          }
        ],
        "music": [
          {
            "type": "media",
            "mediaType": "music",
            "title": "Track 01",
            "path": "catalog://dance/track01.mp3",
            "durationMs": 180000,
            "mix": {
              "startPoint": 500,
              "endPoint": 175000,
              "mixStart": 1000,
              "mixEnd": 170000,
              "fadeInEndPoint": 1500,
              "fadeOutStartPoint": 172000,
              "startVolume": 0.8,
              "endVolume": 0.9,
              "volumeUpStartPoint": 2000,
              "volumeUpEndPoint": 3000,
              "volumeDownStartPoint": 165000,
              "volumeDownEndPoint": 168000
            }
          },
          {
            "type": "command",
            "command": "pause",
            "title": "Pausa"
          }
        ]
      }
    ]
  })";
  QVERIFY(writeTextFile(AppPaths::weekdayBlockTemplatePath(tempDir.path(), 2),
                        mondayJson));

  QVector<ScheduleBlock> fromMonday =
      BlockTemplateLoader::loadTemplateForDate(tempDir.path(), monday,
                                               &usedPath);
  QCOMPARE(usedPath, AppPaths::weekdayBlockTemplatePath(tempDir.path(), 2));
  QCOMPARE(fromMonday.size(), 1);
  QCOMPARE(fromMonday.first().title, QStringLiteral("Segunda Especial"));
  QCOMPARE(fromMonday.first().commercialItems.size(), 1);
  QCOMPARE(fromMonday.first().commercialItems.first().path,
           QStringLiteral("catalog://comerciais/spot01.mp3"));
  QCOMPARE(fromMonday.first().musicItems.size(), 2);
  QVERIFY(fromMonday.first().musicItems.first().hasCustomMix);
  QCOMPARE(fromMonday.first().musicItems.first().startPoint, 500);
  QCOMPARE(fromMonday.first().musicItems.first().mixEnd, 170000);
  QCOMPARE(fromMonday.first().musicItems.at(1).type, ItemType::Command);
  QCOMPARE(fromMonday.first().musicItems.at(1).commandType,
           CommandType::Pause);
}

void TestBlockStorage::sqliteYearPartitioningAndPersistenceRoundTrip() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path()).ok);

  BlockRepository repo(tempDir.path());

  const QDate dec2026(2026, 12, 31);
  const QDate jan2027(2027, 1, 1);

  bool created2026 = false;
  QVector<ScheduleBlock> blocks2026 =
      repo.loadOrCreateDay(dec2026, &created2026);
  QVERIFY(created2026);
  QCOMPARE(blocks2026.size(), 48);
  QVERIFY(QFileInfo::exists(
      AppPaths::blocksYearDatabasePath(tempDir.path(), 2026)));
  QVERIFY(!QFileInfo::exists(
      AppPaths::blocksYearDatabasePath(tempDir.path(), 2027)));

  bool created2027 = false;
  QVector<ScheduleBlock> blocks2027 =
      repo.loadOrCreateDay(jan2027, &created2027);
  QVERIFY(created2027);
  QCOMPARE(blocks2027.size(), 48);
  QVERIFY(QFileInfo::exists(
      AppPaths::blocksYearDatabasePath(tempDir.path(), 2027)));

  // Second call loads from SQLite rather than re-creating from template
  bool createdAgain = true;
  QVector<ScheduleBlock> reloaded2026 =
      repo.loadOrCreateDay(dec2026, &createdAgain);
  QVERIFY(!createdAgain);
  QCOMPARE(reloaded2026.size(), 48);
  QCOMPARE(reloaded2026.first().id, blocks2026.first().id);
}

void TestBlockStorage::softDeleteForServerItemsAndMoveAcrossBlocks() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path(), false, false).ok);

  BlockRepository repo(tempDir.path());
  const QDate date(2026, 11, 30);

  ScheduleBlock blockA;
  blockA.id = QUuid::createUuid();
  blockA.date = date;
  blockA.time = QStringLiteral("14:00");
  blockA.title = QStringLiteral("Bloco A");
  blockA.origin = ItemOrigin::Server;
  blockA.serverBlockId = QStringLiteral("srv-blk-a");

  BlockInsertionRecord srvStay;
  srvStay.id = QUuid::createUuid();
  srvStay.section = BlockType::Music;
  srvStay.position = 0;
  srvStay.type = ItemType::Media;
  srvStay.mediaType = MediaType::Music;
  srvStay.title = QStringLiteral("Server Keep");
  srvStay.path = QStringLiteral("catalog://dance/keep.mp3");
  srvStay.durationMs = 120000;
  srvStay.origin = ItemOrigin::Server;
  srvStay.serverInsertionId = QStringLiteral("srv-ins-1");
  srvStay.author = QStringLiteral("admin");

  BlockInsertionRecord srvRemove;
  srvRemove.id = QUuid::createUuid();
  srvRemove.section = BlockType::Music;
  srvRemove.position = 1;
  srvRemove.type = ItemType::Media;
  srvRemove.mediaType = MediaType::Music;
  srvRemove.title = QStringLiteral("Server Remove");
  srvRemove.path = QStringLiteral("catalog://dance/remove.mp3");
  srvRemove.durationMs = 120000;
  srvRemove.origin = ItemOrigin::Server;
  srvRemove.serverInsertionId = QStringLiteral("srv-ins-2");

  BlockInsertionRecord manualRemove;
  manualRemove.id = QUuid::createUuid();
  manualRemove.section = BlockType::Music;
  manualRemove.position = 2;
  manualRemove.type = ItemType::Media;
  manualRemove.mediaType = MediaType::Music;
  manualRemove.title = QStringLiteral("Manual Remove");
  manualRemove.path = QStringLiteral("D:/Local/manual.mp3");
  manualRemove.durationMs = 90000;
  manualRemove.origin = ItemOrigin::Manual;

  blockA.musicItems = {srvStay, srvRemove, manualRemove};

  ScheduleBlock blockB;
  blockB.id = QUuid::createUuid();
  blockB.date = date;
  blockB.time = QStringLiteral("14:30");
  blockB.title = QStringLiteral("Bloco B");
  blockB.origin = ItemOrigin::Server;
  blockB.serverBlockId = QStringLiteral("srv-blk-b");

  QVERIFY2(repo.saveDay(date, {blockA, blockB}), qPrintable(repo.lastError()));

  // Now move srvStay from blockA -> blockB, and remove srvRemove + manualRemove
  blockA.musicItems.clear();
  srvStay.section = BlockType::Commercial;
  srvStay.position = 0;
  blockB.commercialItems = {srvStay};

  QVERIFY2(repo.saveBlocks({blockA, blockB}), qPrintable(repo.lastError()));

  const QVector<ScheduleBlock> loadedActive = repo.loadDay(date, false);
  QCOMPARE(loadedActive.size(), 2);
  QVERIFY(loadedActive.at(0).musicItems.isEmpty());
  QCOMPARE(loadedActive.at(1).commercialItems.size(), 1);
  QCOMPARE(loadedActive.at(1).commercialItems.first().id, srvStay.id);
  QCOMPARE(loadedActive.at(1).commercialItems.first().origin,
           ItemOrigin::Server);

  // includeRemoved = true should still show srvRemove (soft-deleted) but NOT manualRemove
  const QVector<ScheduleBlock> loadedAll = repo.loadDay(date, true);
  QCOMPARE(loadedAll.at(0).musicItems.size(), 1);
  QCOMPARE(loadedAll.at(0).musicItems.first().id, srvRemove.id);
  QVERIFY(loadedAll.at(0).musicItems.first().isRemoved);
  QVERIFY(loadedAll.at(0).musicItems.first().isLocallyModified);
}

void TestBlockStorage::loadDayFromTimeSelectsOngoingBlock() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path()).ok);

  BlockRepository repo(tempDir.path());
  const QDate date(2026, 11, 30);

  // At 14:05 -> starts at 14:00 (index 28 of 48 -> 20 blocks remaining)
  const QVector<ScheduleBlock> at1405 =
      repo.loadDayFromTime(date, QTime(14, 5));
  QVERIFY(!at1405.isEmpty());
  QCOMPARE(at1405.first().time, QStringLiteral("14:00"));
  QCOMPARE(at1405.size(), 20);

  // At 14:30 -> starts at 14:30
  const QVector<ScheduleBlock> at1430 =
      repo.loadDayFromTime(date, QTime(14, 30));
  QCOMPARE(at1430.first().time, QStringLiteral("14:30"));

  // At 23:45 -> starts at 23:30 (last block)
  const QVector<ScheduleBlock> at2345 =
      repo.loadDayFromTime(date, QTime(23, 45));
  QCOMPARE(at2345.size(), 1);
  QCOMPARE(at2345.first().time, QStringLiteral("23:30"));
}

void TestBlockStorage::playlistBlockSyncPersistsAllMutationsInRealTime() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path()).ok);

  const QDate date(2026, 11, 30);

  {
    BlockRepository repo(tempDir.path());
    PlaylistListModel model;
    PlaylistBlockSync sync(&model, &repo);
    QVERIFY(sync.loadDayFromTime(date, QTime(14, 0)));
    QCOMPARE(model.extractAllBlocks().size(), 20);

    // Row 0: BlockMarker 14:00
    // Row 1: StartMarker(Commercial)
    // Row 2: EndMarker(Commercial)
    // Row 3: StartMarker(Music)
    // Row 4: EndMarker(Music)
    QVERIFY(model.insertCatalogItem(2, QStringLiteral("Spot.mp3"),
                                    QStringLiteral("catalog://comerciais/Spot.mp3"),
                                    MediaType::Commercial, 15000));
    QVERIFY(model.insertCatalogItem(5, QStringLiteral("Song A.mp3"),
                                    QStringLiteral("catalog://dance/Song A.mp3"),
                                    MediaType::Music, 180000));
    QVERIFY(model.insertCommandItem(6, QStringLiteral("Pausa"),
                                    CommandType::Pause,
                                    QStringLiteral("pause")));
    QVERIFY(model.insertCatalogItem(7, QStringLiteral("Song B.mp3"),
                                    QStringLiteral("D:/Avulsas/Song B.mp3"),
                                    MediaType::Music, 200000));

    // Reorder: move Song B (row 7) before Pausa (row 6)
    QVERIFY(model.moveItem(7, 6));

    // Edit mix metadata of Song B (now at row 6)
    model.updateItemMixMetadata(6, 200000, 1000, 195000, 2000, 190000, 2500,
                                192000, 0.75f, 0.85f, 3000, 4000, 185000,
                                188000, true);

    // Remove Spot.mp3 (row 2)
    QVERIFY(model.removeItem(2));
    // Mark first music item as Finished in memory; must NOT be persisted to SQLite
    model.markRowFinished(4);
    sync.flush();
  }

  // Reload in a brand new repository + model to confirm full persistence
  BlockRepository repo2(tempDir.path());
  PlaylistListModel model2;
  PlaylistBlockSync sync2(&model2, &repo2);
  QVERIFY(sync2.loadDayFromTime(date, QTime(14, 0)));

  const QVector<ScheduleBlock> blocks = model2.extractAllBlocks();
  QCOMPARE(blocks.size(), 20);
  const ScheduleBlock &blk1400 = blocks.first();
  QCOMPARE(blk1400.time, QStringLiteral("14:00"));
  QVERIFY(blk1400.commercialItems.isEmpty());
  QCOMPARE(blk1400.musicItems.size(), 3);

  QCOMPARE(blk1400.musicItems.at(0).path,
           QStringLiteral("catalog://dance/Song A.mp3"));
  QCOMPARE(blk1400.musicItems.at(1).path,
           QStringLiteral("D:/Avulsas/Song B.mp3"));
  QVERIFY(blk1400.musicItems.at(1).hasCustomMix);
  QCOMPARE(blk1400.musicItems.at(1).startPoint, 1000);
  QCOMPARE(blk1400.musicItems.at(1).mixEnd, 190000);
  QCOMPARE(blk1400.musicItems.at(2).type, ItemType::Command);
  QCOMPARE(blk1400.musicItems.at(2).commandType, CommandType::Pause);

  // Playback status must NOT persist Finished/Playing/Mixing (first entry is Next, rest Default)
  bool sawFirstEntry = false;
  for (int i = 0; i < model2.rowCount(); ++i) {
    const PlaylistItem *it = model2.itemAt(i);
    if (it && it->isEntry()) {
      QCOMPARE(it->status, sawFirstEntry ? PlaylistItemStatus::Default
                                         : PlaylistItemStatus::Next);
      sawFirstEntry = true;
    }
  }
}

void TestBlockStorage::catalogUriParsingResolutionAndDragDrop() {
  QString folderId;
  QString relPath;
  QVERIFY(MediaPathResolver::parseCatalogUri(
      QStringLiteral("catalog://dance/Calvin Harris - One Kiss.mp3"),
      folderId, relPath));
  QCOMPARE(folderId, QStringLiteral("dance"));
  QCOMPARE(relPath, QStringLiteral("Calvin Harris - One Kiss.mp3"));

  // Reject path traversal
  QVERIFY(!MediaPathResolver::parseCatalogUri(
      QStringLiteral("catalog://dance/../secret.mp3"), folderId, relPath));
  QVERIFY(!MediaPathResolver::parseCatalogUri(
      QStringLiteral("catalog:///missing.mp3"), folderId, relPath));

  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  const QString primaryDir = tempDir.path() + QStringLiteral("/primary");
  const QString mirrorDir = tempDir.path() + QStringLiteral("/mirror");
  const QString extraDir = tempDir.path() + QStringLiteral("/extra");
  QDir().mkpath(primaryDir);
  QDir().mkpath(mirrorDir);
  QDir().mkpath(extraDir);

  const QString mirrorTrack = mirrorDir + QStringLiteral("/Track Mirror.mp3");
  const QString absTrack = extraDir + QStringLiteral("/External.mp3");
  QVERIFY(writeTextFile(mirrorTrack, QByteArray("mp3")));
  QVERIFY(writeTextFile(absTrack, QByteArray("mp3")));

  FolderItem folder;
  folder.itemType = FolderItemType::Folder;
  folder.id = QStringLiteral("dance");
  folder.title = QStringLiteral("Dance");
  folder.path = primaryDir;
  folder.mirrorPaths = {mirrorDir};
  folder.type = MediaType::Music;

  const QVector<FolderItem> folders = {folder};

  // Resolve catalog:// URI through mirror fallback
  const MediaFileResolution uriRes = MediaPathResolver::resolveMediaFile(
      QStringLiteral("catalog://dance/Track Mirror.mp3"), folders);
  QVERIFY(uriRes.found);
  QVERIFY(uriRes.usedMirror);
  QCOMPARE(uriRes.folderId, QStringLiteral("dance"));
  QCOMPARE(QDir::cleanPath(uriRes.resolvedPath), QDir::cleanPath(mirrorTrack));

  // Absolute path outside catalog still resolves directly
  const MediaFileResolution absRes =
      MediaPathResolver::resolveMediaFile(absTrack, folders);
  QVERIFY(absRes.found);
  QCOMPARE(QDir::cleanPath(absRes.resolvedPath), QDir::cleanPath(absTrack));

  // Drag-and-Drop from CatalogListModel -> PlaylistView produces catalog:// URI
  CatalogListModel catalogModel;
  CatalogItem catItem;
  catItem.itemType = CatalogItemType::File;
  catItem.title = QStringLiteral("Track Mirror.mp3");
  catItem.path = mirrorTrack;
  catItem.mediaType = MediaType::Music;
  catItem.durationMs = 185000;
  catItem.folderId = QStringLiteral("dance");
  catalogModel.setItems({catItem});

  QMimeData *mime = catalogModel.mimeData({catalogModel.index(0, 0)});
  QVERIFY(mime != nullptr);
  QVERIFY(mime->hasFormat(QStringLiteral("application/x-catalog-item")));

  PlaylistListModel plistModel;
  plistModel.clear();
  ScheduleBlock emptyBlock;
  emptyBlock.id = QUuid::createUuid();
  emptyBlock.date = QDate(2026, 11, 30);
  emptyBlock.time = QStringLiteral("14:00");
  plistModel.loadBlocks({emptyBlock});

  PlaylistView view;
  PlaylistItemDelegate delegate;
  view.setModel(&plistModel);
  view.setItemDelegate(&delegate);
  view.resize(400, 400);
  view.show();
  QCoreApplication::processEvents();

  // Drop onto row 4 (EndMarker of Music section)
  const QRect endMarkerRect = view.visualRect(plistModel.index(4, 0));
  QVERIFY(endMarkerRect.isValid());
  const QPoint dropPos(endMarkerRect.center().x(), endMarkerRect.top() + 2);

  QDragEnterEvent enterEv(dropPos, Qt::CopyAction, mime, Qt::LeftButton,
                          Qt::NoModifier);
  QApplication::sendEvent(view.viewport(), &enterEv);
  QVERIFY(enterEv.isAccepted());

  QDragMoveEvent moveEv(dropPos, Qt::CopyAction, mime, Qt::LeftButton,
                        Qt::NoModifier);
  QApplication::sendEvent(view.viewport(), &moveEv);
  QVERIFY(moveEv.isAccepted());

  QDropEvent dropEv(dropPos, Qt::CopyAction, mime, Qt::LeftButton,
                    Qt::NoModifier);
  QApplication::sendEvent(view.viewport(), &dropEv);

  QVERIFY(dropEv.isAccepted());
  const PlaylistItem *inserted = plistModel.itemAt(4);
  QVERIFY(inserted != nullptr);
  QCOMPARE(inserted->type, ItemType::Media);
  QCOMPARE(inserted->path, QStringLiteral("catalog://dance/Track Mirror.mp3"));
  QCOMPARE(inserted->origin, ItemOrigin::Manual);

  delete mime;
}

void TestBlockStorage::debouncedPersistenceCoalescesRapidMutations() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path()).ok);

  const QDate date(2026, 11, 30);
  // Pre-seed a template with 2 media items without durations so load triggers
  // synchronous duration resolution via cache/resolver.
  const QByteArray tplJson = R"({
    "version": 1,
    "blocks": [
      {
        "time": "14:00",
        "title": "Tarde",
        "commercial": [],
        "music": [
          {"type":"media","mediaType":"music","title":"Cached1.mp3","path":"catalog://dance/Cached1.mp3"},
          {"type":"media","mediaType":"music","title":"Cached2.mp3","path":"catalog://dance/Cached2.mp3"}
        ]
      }
    ]
  })";
  QVERIFY(writeTextFile(AppPaths::defaultBlockTemplatePath(tempDir.path()),
                        tplJson));

  {
    BlockRepository repo(tempDir.path());
    PlaylistListModel model;
    model.setDurationResolver([](const QString &) { return qint64(123000); });
    PlaylistBlockSync sync(&model, &repo);
    sync.setDebounceMs(50);

    QVERIFY(sync.loadFullDay(date));
    // Synchronous duration probes during loadFullDay must schedule flush instead
    // of stranding dirty block IDs.
    QVERIFY(sync.hasPendingDirtyBlocks());
    QTRY_VERIFY_WITH_TIMEOUT(!sync.hasPendingDirtyBlocks(), 1000);

    // Burst of mutations should coalesce via debounce without calling flush()
    // Row 4 = Cached1.mp3, Row 5 = Cached2.mp3, Row 6 = EndMarker(Music)
    QVERIFY(model.insertCatalogItem(6, QStringLiteral("Extra1.mp3"),
                                    QStringLiteral("catalog://dance/Extra1.mp3"),
                                    MediaType::Music, 100000));
    QVERIFY(model.insertCatalogItem(7, QStringLiteral("Extra2.mp3"),
                                    QStringLiteral("catalog://dance/Extra2.mp3"),
                                    MediaType::Music, 110000));
    QVERIFY(sync.hasPendingDirtyBlocks());
    QTRY_VERIFY_WITH_TIMEOUT(!sync.hasPendingDirtyBlocks(), 1000);
  }

  BlockRepository repo2(tempDir.path());
  const QVector<ScheduleBlock> reloaded = repo2.loadDay(date);
  QCOMPARE(reloaded.size(), 1);
  QCOMPARE(reloaded.first().musicItems.size(), 4);
  QCOMPARE(reloaded.first().musicItems.at(0).durationMs, qint64(123000));
  QCOMPARE(reloaded.first().musicItems.at(1).durationMs, qint64(123000));
  QCOMPARE(reloaded.first().musicItems.at(2).title, QStringLiteral("Extra1.mp3"));
  QCOMPARE(reloaded.first().musicItems.at(3).title, QStringLiteral("Extra2.mp3"));
}

void TestBlockStorage::blockLocallyModifiedFlagPersistsOnUserMutations() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path()).ok);

  const QDate date(2026, 11, 30);
  {
    BlockRepository repo(tempDir.path());
    PlaylistListModel model;
    PlaylistBlockSync sync(&model, &repo);
    QVERIFY(sync.loadDayFromTime(date, QTime(14, 0)));

    // Insert into 14:00 (row 4 is Music EndMarker) and leave 14:30 untouched
    QVERIFY(model.insertCatalogItem(4, QStringLiteral("Song.mp3"),
                                    QStringLiteral("catalog://dance/Song.mp3"),
                                    MediaType::Music, 180000));
    sync.flush();
  }

  BlockRepository repo2(tempDir.path());
  const QVector<ScheduleBlock> blocks = repo2.loadDayFromTime(date, QTime(14, 0));
  QVERIFY(blocks.size() >= 2);
  QCOMPARE(blocks.at(0).time, QStringLiteral("14:00"));
  QVERIFY(blocks.at(0).isLocallyModified);
  QCOMPARE(blocks.at(1).time, QStringLiteral("14:30"));
  QVERIFY(!blocks.at(1).isLocallyModified);
}

void TestBlockStorage::sqliteQueryPlansAvoidTempBTreeAndFilterByTime() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path()).ok);

  const QDate date(2026, 11, 30);
  {
    BlockRepository repo(tempDir.path());
    QVector<ScheduleBlock> blocks = repo.loadOrCreateDay(date);
    QCOMPARE(blocks.size(), 48);

    // Reference time before first block (e.g., custom template starting at 06:00)
    // still falls back to earliest block and returns full day.
    const QVector<ScheduleBlock> early =
        repo.loadDayFromTime(date, QTime(0, 0));
    QCOMPARE(early.size(), 48);
    QCOMPARE(early.first().time, QStringLiteral("00:00"));

    // Mid-day loads only ongoing + future blocks directly
    const QVector<ScheduleBlock> mid = repo.loadDayFromTime(date, QTime(20, 15));
    QCOMPARE(mid.first().time, QStringLiteral("20:00"));
    QCOMPARE(mid.size(), 8);
  }

  const QString dbPath = AppPaths::blocksYearDatabasePath(tempDir.path(), 2026);
  const QString connName = QStringLiteral("test_plan_check");
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName);
    db.setDatabaseName(dbPath);
    QVERIFY(db.open());

    QSqlQuery q(db);
    QVERIFY(q.exec(QStringLiteral(
        "EXPLAIN QUERY PLAN SELECT id, block_time, title, origin, "
        "server_block_id, is_locally_modified "
        "FROM blocks WHERE block_date = '2026-11-30' AND block_time >= '14:00' "
        "ORDER BY block_time ASC, id ASC;")));
    while (q.next()) {
      const QString detail = q.value(3).toString();
      QVERIFY2(!detail.contains(QStringLiteral("TEMP B-TREE"),
                                Qt::CaseInsensitive),
               qPrintable(detail));
    }

    QVERIFY(q.exec(QStringLiteral(
        "EXPLAIN QUERY PLAN SELECT i.id, i.block_id, i.section, i.position "
        "FROM blocks b INNER JOIN insertions i ON i.block_id = b.id "
        "WHERE b.block_date = '2026-11-30' AND b.block_time >= '14:00' "
        "AND i.is_removed = 0;")));
    while (q.next()) {
      const QString detail = q.value(3).toString();
      QVERIFY2(!detail.contains(QStringLiteral("TEMP B-TREE"),
                                Qt::CaseInsensitive),
               qPrintable(detail));
    }
    db.close();
  }
  QSqlDatabase::removeDatabase(connName);
}

void TestBlockStorage::catalogUriMirrorActivePathAndScaleBenchmark() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  QVERIFY(DataBootstrap::initialize(tempDir.path(), false, false).ok);

  const QString mirrorDir = tempDir.path() + QStringLiteral("/mirror");
  const QString mirrorTrack = mirrorDir + QStringLiteral("/FastMirror.mp3");
  QVERIFY(writeTextFile(mirrorTrack, QByteArray("mp3")));

  FolderItem folder;
  folder.itemType = FolderItemType::Folder;
  folder.id = QStringLiteral("dance");
  folder.title = QStringLiteral("Dance");
  // Non-existent path simulating offline share while FolderListModel already
  // resolved activePath to mirrorDir.
  folder.path = tempDir.path() + QStringLiteral("/offline_primary");
  folder.mirrorPaths = {mirrorDir};
  folder.activePath = mirrorDir;
  folder.usingMirror = true;
  folder.accessible = true;
  folder.type = MediaType::Music;

  const MediaFileResolution res = MediaPathResolver::resolveCatalogUriInFolder(
      folder, QStringLiteral("FastMirror.mp3"));
  QVERIFY(res.found);
  QVERIFY(res.usedMirror);
  QCOMPARE(QDir::cleanPath(res.resolvedPath), QDir::cleanPath(mirrorTrack));

  // Scale check: 48 blocks * 25 items = 1,200 insertions
  const QDate date(2026, 12, 1);
  QVector<ScheduleBlock> blocks =
      BlockTemplateLoader::generateDefaultHalfHourBlocks(date);
  for (ScheduleBlock &blk : blocks) {
    blk.musicItems.reserve(25);
    for (int i = 0; i < 25; ++i) {
      BlockInsertionRecord rec;
      rec.id = QUuid::createUuid();
      rec.section = BlockType::Music;
      rec.position = i;
      rec.type = ItemType::Media;
      rec.mediaType = MediaType::Music;
      rec.title = QStringLiteral("Track_%1.mp3").arg(i);
      rec.path = QStringLiteral("catalog://dance/Track_%1.mp3").arg(i);
      rec.durationMs = 180000;
      rec.endPoint = 180000;
      rec.mixEnd = 175000;
      rec.fadeOutStartPoint = 176000;
      blk.musicItems.append(std::move(rec));
    }
  }

  BlockRepository repo(tempDir.path());
  QElapsedTimer timer;
  timer.start();
  QVERIFY2(repo.saveDay(date, blocks), qPrintable(repo.lastError()));
  const QVector<ScheduleBlock> loaded = repo.loadDay(date);
  QCOMPARE(loaded.size(), 48);
  QCOMPARE(loaded.first().musicItems.size(), 25);

  PlaylistListModel model;
  model.loadBlocks(loaded);
  QCOMPARE(model.rowCount(), 48 * 30);
  const qint64 elapsedMs = timer.elapsed();
  qInfo() << "Scale benchmark (48 blocks x 25 items save+load+model) elapsed ms:"
          << elapsedMs;
  QVERIFY2(elapsedMs < 5000, "Scale benchmark exceeded 5s threshold");
}

QTEST_MAIN(TestBlockStorage)
#include "test_block_storage.moc"
