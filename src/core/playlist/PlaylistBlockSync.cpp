#include "core/playlist/PlaylistBlockSync.h"

#include <QTimer>

#include "core/playlist/PlaylistListModel.h"
#include "core/storage/BlockRepository.h"

PlaylistBlockSync::PlaylistBlockSync(PlaylistListModel *model,
                                     BlockRepository *repository,
                                     QObject *parent)
    : QObject(parent), m_model(model), m_repository(repository),
      m_debounceTimer(new QTimer(this)) {
  m_debounceTimer->setSingleShot(true);
  connect(m_debounceTimer, &QTimer::timeout, this, &PlaylistBlockSync::flush);

  if (m_model) {
    connect(m_model, &PlaylistListModel::blocksModified, this,
            &PlaylistBlockSync::onBlocksModified);
  }
}

PlaylistBlockSync::~PlaylistBlockSync() {
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
}

void PlaylistBlockSync::setDebounceMs(int ms) {
  m_debounceMs = qMax(0, ms);
  if (m_debounceMs == 0 && m_debounceTimer && m_debounceTimer->isActive()) {
    m_debounceTimer->stop();
    if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
      flush();
    }
  }
}

bool PlaylistBlockSync::loadDayFromTime(const QDate &date,
                                        const QTime &referenceTime) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  m_dirtyBlockIds.clear();

  const QVector<ScheduleBlock> blocks =
      m_repository->loadDayFromTime(date, referenceTime);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    m_enabled = prevEnabled;
    return false;
  }

  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
    scheduleFlush();
  }
  return true;
}

bool PlaylistBlockSync::loadFullDay(const QDate &date) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  m_dirtyBlockIds.clear();

  const QVector<ScheduleBlock> blocks = m_repository->loadOrCreateDay(date);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    m_enabled = prevEnabled;
    return false;
  }

  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
    scheduleFlush();
  }
  return true;
}

void PlaylistBlockSync::flush() {
  if (m_debounceTimer && m_debounceTimer->isActive()) {
    m_debounceTimer->stop();
  }
  if (m_dirtyBlockIds.isEmpty()) {
    return;
  }
  const QVector<QUuid> pending(m_dirtyBlockIds.begin(), m_dirtyBlockIds.end());
  m_dirtyBlockIds.clear();
  if (!saveBlockIds(pending)) {
    for (const QUuid &id : pending) {
      if (!id.isNull()) {
        m_dirtyBlockIds.insert(id);
      }
    }
  }
}

void PlaylistBlockSync::scheduleFlush() {
  if (m_debounceMs <= 0) {
    flush();
    return;
  }
  if (m_debounceTimer) {
    m_debounceTimer->start(m_debounceMs);
  }
}

void PlaylistBlockSync::onBlocksModified(const QVector<QUuid> &blockIds) {
  for (const QUuid &id : blockIds) {
    if (!id.isNull()) {
      m_dirtyBlockIds.insert(id);
    }
  }
  if (!m_enabled || m_dirtyBlockIds.isEmpty()) {
    return;
  }
  scheduleFlush();
}

bool PlaylistBlockSync::saveBlockIds(const QVector<QUuid> &blockIds) {
  if (!m_model || !m_repository || blockIds.isEmpty()) {
    return true;
  }

  QVector<ScheduleBlock> blocksToSave;
  blocksToSave.reserve(blockIds.size());
  QSet<QUuid> seen;

  for (const QUuid &blockId : blockIds) {
    if (blockId.isNull() || seen.contains(blockId)) {
      continue;
    }
    seen.insert(blockId);

    const int markerRow = m_model->rowForUuid(blockId);
    if (auto blk = m_model->extractBlockAtMarkerRow(markerRow)) {
      blocksToSave.append(std::move(*blk));
    }
  }

  if (blocksToSave.isEmpty()) {
    return true;
  }

  if (!m_repository->saveBlocks(blocksToSave)) {
    emit persistenceError(m_repository->lastError());
    return false;
  }
  return true;
}
