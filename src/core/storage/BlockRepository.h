#ifndef BLOCKREPOSITORY_H
#define BLOCKREPOSITORY_H

#include <QDate>
#include <QHash>
#include <QString>
#include <QTime>
#include <QVector>

#include "core/storage/BlockModels.h"

class QSqlDatabase;

class BlockRepository {
public:
  explicit BlockRepository(const QString &dataDir);
  ~BlockRepository();

  BlockRepository(const BlockRepository &) = delete;
  BlockRepository &operator=(const BlockRepository &) = delete;

  QString dataDir() const { return m_dataDir; }
  QString lastError() const { return m_lastError; }

  bool ensureYearDatabase(int year);
  bool hasBlocksForDate(const QDate &date);

  QVector<ScheduleBlock> loadDay(const QDate &date,
                                 bool includeRemoved = false);
  QVector<ScheduleBlock> loadOrCreateDay(const QDate &date,
                                         bool *createdFromTemplate = nullptr);
  QVector<ScheduleBlock> loadDayFromTime(const QDate &date,
                                         const QTime &referenceTime);

  bool saveDay(const QDate &date, const QVector<ScheduleBlock> &blocks);
  bool saveBlocks(const QVector<ScheduleBlock> &blocks);
  bool saveBlock(const ScheduleBlock &block);

  void closeAll();

private:
  QString m_dataDir;
  QString m_connectionPrefix;
  QHash<int, QString> m_yearConnections;
  QString m_lastError;

  QString connectionNameForYear(int year) const;
  bool openYearDatabase(int year, QSqlDatabase &outDb);
  bool initializeSchema(QSqlDatabase &db);
  QVector<ScheduleBlock> loadDayRange(const QDate &date,
                                      const QString &minBlockTime,
                                      bool includeRemoved);
  bool saveBlocksForYear(int year, const QVector<ScheduleBlock> &blocks,
                         bool skipOrphanCleanup = false);
};

#endif // BLOCKREPOSITORY_H
