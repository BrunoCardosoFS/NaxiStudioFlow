#include "core/storage/BlockRepository.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include <algorithm>

#include "core/storage/AppPaths.h"
#include "core/storage/BlockTemplateLoader.h"

namespace {
QString utcNowIso() {
  return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

QString uuidToDbString(const QUuid &uuid) {
  return uuid.toString(QUuid::WithoutBraces);
}

QUuid dbStringToUuid(const QString &str) { return QUuid::fromString(str); }

QString nonNullText(const QString &value) {
  return value.isNull() ? QStringLiteral("") : value;
}
} // namespace

BlockRepository::BlockRepository(const QString &dataDir)
    : m_dataDir(QDir::cleanPath(dataDir)),
      m_connectionPrefix(
          QStringLiteral("naxflow_blocks_%1_")
              .arg(QUuid::createUuid().toString(QUuid::WithoutBraces))) {}

BlockRepository::~BlockRepository() { closeAll(); }

QString BlockRepository::connectionNameForYear(int year) const {
  return m_connectionPrefix + QString::number(year);
}

void BlockRepository::closeAll() {
  const QList<QString> connNames = m_yearConnections.values();
  m_yearConnections.clear();
  for (const QString &connName : connNames) {
    if (QSqlDatabase::contains(connName)) {
      {
        QSqlDatabase db = QSqlDatabase::database(connName, false);
        if (db.isOpen()) {
          db.close();
        }
      }
      QSqlDatabase::removeDatabase(connName);
    }
  }
}

bool BlockRepository::openYearDatabase(int year, QSqlDatabase &outDb) {
  m_lastError.clear();
  if (m_dataDir.isEmpty() || year <= 0) {
    m_lastError = QStringLiteral("Invalid data directory or year.");
    return false;
  }

  const QString connName = m_yearConnections.value(year);
  if (!connName.isEmpty() && QSqlDatabase::contains(connName)) {
    outDb = QSqlDatabase::database(connName);
    if (outDb.isOpen()) {
      return true;
    }
  }

  const QString dbPath = AppPaths::blocksYearDatabasePath(m_dataDir, year);
  const QString parentDir = QFileInfo(dbPath).absolutePath();
  if (!QDir().mkpath(parentDir)) {
    m_lastError =
        QStringLiteral("Failed to create blocks directory: %1").arg(parentDir);
    return false;
  }

  const QString newConnName = connectionNameForYear(year);
  QSqlDatabase db = QSqlDatabase::contains(newConnName)
                        ? QSqlDatabase::database(newConnName)
                        : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                    newConnName);
  db.setDatabaseName(dbPath);
  if (!db.open()) {
    m_lastError = db.lastError().text();
    QSqlDatabase::removeDatabase(newConnName);
    return false;
  }

  m_yearConnections.insert(year, newConnName);
  if (!initializeSchema(db)) {
    return false;
  }

  outDb = db;
  return true;
}

bool BlockRepository::initializeSchema(QSqlDatabase &db) {
  QSqlQuery q(db);

  const QStringList pragmas = {
      QStringLiteral("PRAGMA foreign_keys = ON;"),
      QStringLiteral("PRAGMA journal_mode = WAL;"),
      QStringLiteral("PRAGMA synchronous = NORMAL;"),
      QStringLiteral("PRAGMA busy_timeout = 5000;"),
  };
  for (const QString &stmt : pragmas) {
    if (!q.exec(stmt)) {
      m_lastError = q.lastError().text();
      return false;
    }
  }

  static const char *kCreateBlocksTable = R"SQL(
    CREATE TABLE IF NOT EXISTS blocks (
      id                  TEXT PRIMARY KEY,
      block_date          TEXT NOT NULL,
      block_time          TEXT NOT NULL,
      title               TEXT NOT NULL DEFAULT '',
      origin              TEXT NOT NULL DEFAULT 'template',
      server_block_id     TEXT,
      is_locally_modified INTEGER NOT NULL DEFAULT 0,
      created_at          TEXT NOT NULL,
      updated_at          TEXT NOT NULL
    );
  )SQL";

  static const char *kCreateBlocksIdx = R"SQL(
    CREATE INDEX IF NOT EXISTS idx_blocks_date_time
      ON blocks (block_date, block_time);
  )SQL";

  static const char *kCreateInsertionsTable = R"SQL(
    CREATE TABLE IF NOT EXISTS insertions (
      id                  TEXT PRIMARY KEY,
      block_id            TEXT NOT NULL,
      section             TEXT NOT NULL,
      position            INTEGER NOT NULL,
      item_type           TEXT NOT NULL,
      media_type          TEXT NOT NULL,
      title               TEXT NOT NULL DEFAULT '',
      path                TEXT NOT NULL DEFAULT '',
      command_type        TEXT NOT NULL DEFAULT '',
      command_id          TEXT NOT NULL DEFAULT '',
      duration_ms         INTEGER NOT NULL DEFAULT 0,
      has_custom_mix      INTEGER NOT NULL DEFAULT 0,
      start_point_ms      INTEGER NOT NULL DEFAULT 0,
      end_point_ms        INTEGER NOT NULL DEFAULT 0,
      mix_start_ms        INTEGER NOT NULL DEFAULT 0,
      mix_end_ms          INTEGER NOT NULL DEFAULT 0,
      fade_in_end_ms      INTEGER NOT NULL DEFAULT 0,
      fade_out_start_ms   INTEGER NOT NULL DEFAULT 0,
      start_volume        REAL NOT NULL DEFAULT 1.0,
      end_volume          REAL NOT NULL DEFAULT 1.0,
      vol_up_start_ms     INTEGER NOT NULL DEFAULT 0,
      vol_up_end_ms       INTEGER NOT NULL DEFAULT 0,
      vol_down_start_ms   INTEGER NOT NULL DEFAULT 0,
      vol_down_end_ms     INTEGER NOT NULL DEFAULT 0,
      origin              TEXT NOT NULL DEFAULT 'manual',
      server_insertion_id TEXT,
      author              TEXT NOT NULL DEFAULT '',
      is_locally_modified INTEGER NOT NULL DEFAULT 0,
      is_removed          INTEGER NOT NULL DEFAULT 0,
      created_at          TEXT NOT NULL,
      updated_at          TEXT NOT NULL,
      FOREIGN KEY (block_id) REFERENCES blocks(id) ON DELETE CASCADE
    );
  )SQL";

  static const char *kCreateInsertionsIdx = R"SQL(
    CREATE INDEX IF NOT EXISTS idx_insertions_block_section_pos
      ON insertions (block_id, section, is_removed, position);
  )SQL";

  static const char *kCreateInsertionsServerIdx = R"SQL(
    CREATE INDEX IF NOT EXISTS idx_insertions_server_id
      ON insertions (server_insertion_id)
      WHERE server_insertion_id IS NOT NULL;
  )SQL";

  const QStringList ddlStatements = {
      QString::fromUtf8(kCreateBlocksTable),
      QString::fromUtf8(kCreateBlocksIdx),
      QString::fromUtf8(kCreateInsertionsTable),
      QString::fromUtf8(kCreateInsertionsIdx),
      QString::fromUtf8(kCreateInsertionsServerIdx),
      QStringLiteral("PRAGMA user_version = 1;"),
  };

  for (const QString &ddl : ddlStatements) {
    if (!q.exec(ddl)) {
      m_lastError = q.lastError().text();
      return false;
    }
  }
  return true;
}

bool BlockRepository::ensureYearDatabase(int year) {
  QSqlDatabase db;
  return openYearDatabase(year, db);
}

bool BlockRepository::hasBlocksForDate(const QDate &date) {
  if (!date.isValid()) {
    return false;
  }

  QSqlDatabase db;
  if (!openYearDatabase(date.year(), db)) {
    return false;
  }

  QSqlQuery q(db);
  q.prepare(QStringLiteral(
      "SELECT 1 FROM blocks WHERE block_date = ? LIMIT 1;"));
  q.addBindValue(date.toString(Qt::ISODate));
  if (!q.exec()) {
    m_lastError = q.lastError().text();
    return false;
  }
  return q.next();
}

QVector<ScheduleBlock> BlockRepository::loadDay(const QDate &date,
                                                bool includeRemoved) {
  QVector<ScheduleBlock> blocks;
  if (!date.isValid()) {
    return blocks;
  }

  QSqlDatabase db;
  if (!openYearDatabase(date.year(), db)) {
    return blocks;
  }

  QHash<QString, int> blockIndexById;
  {
    QSqlQuery qb(db);
    qb.prepare(QStringLiteral(
        "SELECT id, block_date, block_time, title, origin, server_block_id, "
        "is_locally_modified "
        "FROM blocks WHERE block_date = ? ORDER BY block_time ASC, id ASC;"));
    qb.addBindValue(date.toString(Qt::ISODate));
    if (!qb.exec()) {
      m_lastError = qb.lastError().text();
      return blocks;
    }

    while (qb.next()) {
      ScheduleBlock block;
      const QString idStr = qb.value(0).toString();
      block.id = dbStringToUuid(idStr);
      block.date = QDate::fromString(qb.value(1).toString(), Qt::ISODate);
      block.time = qb.value(2).toString();
      block.title = qb.value(3).toString();
      block.origin = itemOriginFromString(qb.value(4).toString(),
                                          ItemOrigin::Template);
      block.serverBlockId = qb.value(5).toString();
      block.isLocallyModified = (qb.value(6).toInt() != 0);

      blockIndexById.insert(idStr, blocks.size());
      blocks.append(std::move(block));
    }
  }

  if (blocks.isEmpty()) {
    return blocks;
  }

  QSqlQuery qi(db);
  const QString removedClause =
      includeRemoved ? QString() : QStringLiteral(" AND i.is_removed = 0 ");
  qi.prepare(QStringLiteral(
                 "SELECT i.id, i.block_id, i.section, i.position, i.item_type, "
                 "i.media_type, i.title, i.path, i.command_type, i.command_id, "
                 "i.duration_ms, i.has_custom_mix, i.start_point_ms, "
                 "i.end_point_ms, i.mix_start_ms, i.mix_end_ms, "
                 "i.fade_in_end_ms, i.fade_out_start_ms, i.start_volume, "
                 "i.end_volume, i.vol_up_start_ms, i.vol_up_end_ms, "
                 "i.vol_down_start_ms, i.vol_down_end_ms, i.origin, "
                 "i.server_insertion_id, i.author, i.is_locally_modified, "
                 "i.is_removed "
                 "FROM insertions i "
                 "INNER JOIN blocks b ON b.id = i.block_id "
                 "WHERE b.block_date = ? %1 "
                 "ORDER BY i.block_id ASC, i.section ASC, i.position ASC;")
                 .arg(removedClause));
  qi.addBindValue(date.toString(Qt::ISODate));
  if (!qi.exec()) {
    m_lastError = qi.lastError().text();
    return blocks;
  }

  while (qi.next()) {
    const QString blockIdStr = qi.value(1).toString();
    const int idx = blockIndexById.value(blockIdStr, -1);
    if (idx < 0) {
      continue;
    }

    BlockInsertionRecord rec;
    rec.id = dbStringToUuid(qi.value(0).toString());
    rec.section = blockSectionFromString(qi.value(2).toString());
    rec.position = qi.value(3).toInt();

    const QString itemTypeStr = qi.value(4).toString().trimmed().toLower();
    rec.type = (itemTypeStr == QStringLiteral("command")) ? ItemType::Command
                                                          : ItemType::Media;
    rec.mediaType = mediaTypeFromString(qi.value(5).toString());
    rec.title = qi.value(6).toString();
    rec.path = qi.value(7).toString();
    rec.commandType = commandTypeFromString(qi.value(8).toString());
    rec.commandId = qi.value(9).toString();
    rec.durationMs = qi.value(10).toLongLong();

    rec.hasCustomMix = (qi.value(11).toInt() != 0);
    rec.startPoint = qi.value(12).toLongLong();
    rec.endPoint = qi.value(13).toLongLong();
    rec.mixStart = qi.value(14).toLongLong();
    rec.mixEnd = qi.value(15).toLongLong();
    rec.fadeInEndPoint = qi.value(16).toLongLong();
    rec.fadeOutStartPoint = qi.value(17).toLongLong();
    rec.startVolume = qi.value(18).toFloat();
    rec.endVolume = qi.value(19).toFloat();
    rec.volumeUpStartPoint = qi.value(20).toLongLong();
    rec.volumeUpEndPoint = qi.value(21).toLongLong();
    rec.volumeDownStartPoint = qi.value(22).toLongLong();
    rec.volumeDownEndPoint = qi.value(23).toLongLong();

    rec.origin =
        itemOriginFromString(qi.value(24).toString(), ItemOrigin::Manual);
    rec.serverInsertionId = qi.value(25).toString();
    rec.author = qi.value(26).toString();
    rec.isLocallyModified = (qi.value(27).toInt() != 0);
    rec.isRemoved = (qi.value(28).toInt() != 0);

    if (rec.section == BlockType::Commercial) {
      blocks[idx].commercialItems.append(std::move(rec));
    } else {
      blocks[idx].musicItems.append(std::move(rec));
    }
  }

  return blocks;
}

QVector<ScheduleBlock>
BlockRepository::loadOrCreateDay(const QDate &date,
                                 bool *createdFromTemplate) {
  if (createdFromTemplate) {
    *createdFromTemplate = false;
  }
  if (!date.isValid()) {
    return {};
  }

  if (hasBlocksForDate(date)) {
    return loadDay(date);
  }

  QVector<ScheduleBlock> generated =
      BlockTemplateLoader::loadTemplateForDate(m_dataDir, date);
  if (!saveDay(date, generated)) {
    return generated;
  }

  if (createdFromTemplate) {
    *createdFromTemplate = true;
  }
  return loadDay(date);
}

QVector<ScheduleBlock>
BlockRepository::loadDayFromTime(const QDate &date,
                                 const QTime &referenceTime) {
  QVector<ScheduleBlock> allBlocks = loadOrCreateDay(date);
  if (allBlocks.isEmpty() || !referenceTime.isValid()) {
    return allBlocks;
  }

  int startIdx = 0;
  for (int i = 0; i < allBlocks.size(); ++i) {
    const QTime blockTime =
        QTime::fromString(allBlocks.at(i).time, QStringLiteral("HH:mm"));
    if (blockTime.isValid() && blockTime <= referenceTime) {
      startIdx = i;
    }
  }

  return allBlocks.mid(startIdx);
}

bool BlockRepository::saveDay(const QDate &date,
                              const QVector<ScheduleBlock> &blocks) {
  if (!date.isValid()) {
    m_lastError = QStringLiteral("Invalid date for saveDay.");
    return false;
  }

  QVector<ScheduleBlock> normalized = blocks;
  for (ScheduleBlock &b : normalized) {
    b.date = date;
    if (b.id.isNull()) {
      b.id = QUuid::createUuid();
    }
  }
  return saveBlocksForYear(date.year(), normalized);
}

bool BlockRepository::saveBlock(const ScheduleBlock &block) {
  return saveBlocks({block});
}

bool BlockRepository::saveBlocks(const QVector<ScheduleBlock> &blocks) {
  if (blocks.isEmpty()) {
    return true;
  }

  QHash<int, QVector<ScheduleBlock>> byYear;
  for (const ScheduleBlock &b : blocks) {
    if (!b.date.isValid()) {
      continue;
    }
    byYear[b.date.year()].append(b);
  }

  for (auto it = byYear.constBegin(); it != byYear.constEnd(); ++it) {
    if (!saveBlocksForYear(it.key(), it.value())) {
      return false;
    }
  }
  return true;
}

bool BlockRepository::saveBlocksForYear(
    int year, const QVector<ScheduleBlock> &blocks) {
  if (blocks.isEmpty()) {
    return true;
  }

  QSqlDatabase db;
  if (!openYearDatabase(year, db)) {
    return false;
  }

  if (!db.transaction()) {
    m_lastError = db.lastError().text();
    return false;
  }

  const QString now = utcNowIso();

  QSqlQuery upsertBlock(db);
  upsertBlock.prepare(QStringLiteral(
      "INSERT INTO blocks (id, block_date, block_time, title, origin, "
      "server_block_id, is_locally_modified, created_at, updated_at) "
      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) "
      "ON CONFLICT(id) DO UPDATE SET "
      "block_date = excluded.block_date, "
      "block_time = excluded.block_time, "
      "title = excluded.title, "
      "origin = excluded.origin, "
      "server_block_id = excluded.server_block_id, "
      "is_locally_modified = excluded.is_locally_modified, "
      "updated_at = excluded.updated_at;"));

  QSqlQuery upsertInsertion(db);
  upsertInsertion.prepare(QStringLiteral(
      "INSERT INTO insertions ("
      "id, block_id, section, position, item_type, media_type, title, path, "
      "command_type, command_id, duration_ms, has_custom_mix, start_point_ms, "
      "end_point_ms, mix_start_ms, mix_end_ms, fade_in_end_ms, "
      "fade_out_start_ms, start_volume, end_volume, vol_up_start_ms, "
      "vol_up_end_ms, vol_down_start_ms, vol_down_end_ms, origin, "
      "server_insertion_id, author, is_locally_modified, is_removed, "
      "created_at, updated_at) "
      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
      "?, ?, ?, ?, ?, ?, ?, ?, 0, ?, ?) "
      "ON CONFLICT(id) DO UPDATE SET "
      "block_id = excluded.block_id, "
      "section = excluded.section, "
      "position = excluded.position, "
      "item_type = excluded.item_type, "
      "media_type = excluded.media_type, "
      "title = excluded.title, "
      "path = excluded.path, "
      "command_type = excluded.command_type, "
      "command_id = excluded.command_id, "
      "duration_ms = excluded.duration_ms, "
      "has_custom_mix = excluded.has_custom_mix, "
      "start_point_ms = excluded.start_point_ms, "
      "end_point_ms = excluded.end_point_ms, "
      "mix_start_ms = excluded.mix_start_ms, "
      "mix_end_ms = excluded.mix_end_ms, "
      "fade_in_end_ms = excluded.fade_in_end_ms, "
      "fade_out_start_ms = excluded.fade_out_start_ms, "
      "start_volume = excluded.start_volume, "
      "end_volume = excluded.end_volume, "
      "vol_up_start_ms = excluded.vol_up_start_ms, "
      "vol_up_end_ms = excluded.vol_up_end_ms, "
      "vol_down_start_ms = excluded.vol_down_start_ms, "
      "vol_down_end_ms = excluded.vol_down_end_ms, "
      "origin = excluded.origin, "
      "server_insertion_id = excluded.server_insertion_id, "
      "author = excluded.author, "
      "is_locally_modified = excluded.is_locally_modified, "
      "is_removed = 0, "
      "updated_at = excluded.updated_at;"));

  QHash<QString, QSet<QString>> activeIdsByBlock;

  // Step 1 & 2: Upsert all blocks and their active insertions first so items
  // moved across blocks are re-parented before orphan cleanup runs.
  for (const ScheduleBlock &block : blocks) {
    const QUuid blockUuid = block.id.isNull() ? QUuid::createUuid() : block.id;
    const QString blockIdStr = uuidToDbString(blockUuid);

    upsertBlock.addBindValue(blockIdStr);
    upsertBlock.addBindValue(block.date.toString(Qt::ISODate));
    upsertBlock.addBindValue(nonNullText(block.time));
    upsertBlock.addBindValue(nonNullText(block.title));
    upsertBlock.addBindValue(itemOriginToString(block.origin));
    upsertBlock.addBindValue(block.serverBlockId.isEmpty()
                                 ? QVariant(QMetaType::fromType<QString>())
                                 : QVariant(block.serverBlockId));
    upsertBlock.addBindValue(block.isLocallyModified ? 1 : 0);
    upsertBlock.addBindValue(now);
    upsertBlock.addBindValue(now);

    if (!upsertBlock.exec()) {
      m_lastError = upsertBlock.lastError().text();
      db.rollback();
      return false;
    }

    QSet<QString> &activeIds = activeIdsByBlock[blockIdStr];

    auto saveSection = [&](const QVector<BlockInsertionRecord> &items,
                           BlockType sectionType) -> bool {
      const QString sectionStr = blockSectionToString(sectionType);
      for (int pos = 0; pos < items.size(); ++pos) {
        const BlockInsertionRecord &rec = items.at(pos);
        const QUuid itemUuid = rec.id.isNull() ? QUuid::createUuid() : rec.id;
        const QString itemIdStr = uuidToDbString(itemUuid);
        activeIds.insert(itemIdStr);

        const QString itemTypeStr = (rec.type == ItemType::Command)
                                        ? QStringLiteral("command")
                                        : QStringLiteral("media");
        const QString cmdTypeStr = commandTypeToString(rec.commandType);

        upsertInsertion.addBindValue(itemIdStr);
        upsertInsertion.addBindValue(blockIdStr);
        upsertInsertion.addBindValue(sectionStr);
        upsertInsertion.addBindValue(pos);
        upsertInsertion.addBindValue(itemTypeStr);
        upsertInsertion.addBindValue(mediaTypeToString(rec.mediaType));
        upsertInsertion.addBindValue(nonNullText(rec.title));
        upsertInsertion.addBindValue(nonNullText(rec.path));
        upsertInsertion.addBindValue(nonNullText(cmdTypeStr));
        upsertInsertion.addBindValue(nonNullText(rec.commandId));
        upsertInsertion.addBindValue(rec.durationMs);
        upsertInsertion.addBindValue(rec.hasCustomMix ? 1 : 0);
        upsertInsertion.addBindValue(rec.startPoint);
        upsertInsertion.addBindValue(rec.endPoint);
        upsertInsertion.addBindValue(rec.mixStart);
        upsertInsertion.addBindValue(rec.mixEnd);
        upsertInsertion.addBindValue(rec.fadeInEndPoint);
        upsertInsertion.addBindValue(rec.fadeOutStartPoint);
        upsertInsertion.addBindValue(static_cast<double>(rec.startVolume));
        upsertInsertion.addBindValue(static_cast<double>(rec.endVolume));
        upsertInsertion.addBindValue(rec.volumeUpStartPoint);
        upsertInsertion.addBindValue(rec.volumeUpEndPoint);
        upsertInsertion.addBindValue(rec.volumeDownStartPoint);
        upsertInsertion.addBindValue(rec.volumeDownEndPoint);
        upsertInsertion.addBindValue(itemOriginToString(rec.origin));
        upsertInsertion.addBindValue(
            rec.serverInsertionId.isEmpty()
                ? QVariant(QMetaType::fromType<QString>())
                : QVariant(rec.serverInsertionId));
        upsertInsertion.addBindValue(nonNullText(rec.author));
        upsertInsertion.addBindValue(rec.isLocallyModified ? 1 : 0);
        upsertInsertion.addBindValue(now);
        upsertInsertion.addBindValue(now);

        if (!upsertInsertion.exec()) {
          m_lastError = upsertInsertion.lastError().text();
          return false;
        }
      }
      return true;
    };

    if (!saveSection(block.commercialItems, BlockType::Commercial) ||
        !saveSection(block.musicItems, BlockType::Music)) {
      db.rollback();
      return false;
    }
  }

  // Step 3: Reconcile removed insertions per saved block (soft-delete server
  // items, physical delete manual/template items).
  QSqlQuery selectExisting(db);
  selectExisting.prepare(QStringLiteral(
      "SELECT id, origin, server_insertion_id FROM insertions "
      "WHERE block_id = ? AND is_removed = 0;"));

  QSqlQuery softDeleteQuery(db);
  softDeleteQuery.prepare(QStringLiteral(
      "UPDATE insertions SET is_removed = 1, is_locally_modified = 1, "
      "updated_at = ? WHERE id = ?;"));

  QSqlQuery hardDeleteQuery(db);
  hardDeleteQuery.prepare(
      QStringLiteral("DELETE FROM insertions WHERE id = ?;"));

  for (auto it = activeIdsByBlock.constBegin(); it != activeIdsByBlock.constEnd();
       ++it) {
    const QString &blockIdStr = it.key();
    const QSet<QString> &activeIds = it.value();

    selectExisting.addBindValue(blockIdStr);
    if (!selectExisting.exec()) {
      m_lastError = selectExisting.lastError().text();
      db.rollback();
      return false;
    }

    QVector<QPair<QString, bool>> toRemove;
    while (selectExisting.next()) {
      const QString existingId = selectExisting.value(0).toString();
      if (!activeIds.contains(existingId)) {
        const QString originStr = selectExisting.value(1).toString();
        const QString serverId = selectExisting.value(2).toString();
        const bool isServerItem =
            (originStr == QStringLiteral("server")) || !serverId.isEmpty();
        toRemove.append({existingId, isServerItem});
      }
    }

    for (const auto &entry : toRemove) {
      if (entry.second) {
        softDeleteQuery.addBindValue(now);
        softDeleteQuery.addBindValue(entry.first);
        if (!softDeleteQuery.exec()) {
          m_lastError = softDeleteQuery.lastError().text();
          db.rollback();
          return false;
        }
      } else {
        hardDeleteQuery.addBindValue(entry.first);
        if (!hardDeleteQuery.exec()) {
          m_lastError = hardDeleteQuery.lastError().text();
          db.rollback();
          return false;
        }
      }
    }
  }

  if (!db.commit()) {
    m_lastError = db.lastError().text();
    db.rollback();
    return false;
  }

  return true;
}
