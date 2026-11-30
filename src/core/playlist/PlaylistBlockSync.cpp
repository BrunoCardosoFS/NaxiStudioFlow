#include "core/playlist/PlaylistBlockSync.h"

#include "core/playlist/PlaylistListModel.h"
#include "core/storage/BlockRepository.h"

PlaylistBlockSync::PlaylistBlockSync(PlaylistListModel *model,
                                     BlockRepository *repository,
                                     QObject *parent)
    : QObject(parent), m_model(model), m_repository(repository) {
  if (m_model) {
    connect(m_model, &PlaylistListModel::blocksModified, this,
            &PlaylistBlockSync::onBlocksModified);
  }
}

bool PlaylistBlockSync::loadDayFromTime(const QDate &date,
                                        const QTime &referenceTime) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  const bool prevEnabled = m_enabled;
  m_enabled = false;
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
  return true;
}

bool PlaylistBlockSync::loadFullDay(const QDate &date) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  m_dirtyBlockIds.clear();

  const QVector<ScheduleBlock> blocks = m_repository->loadOrCreateDay(date);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    m_enabled = prevEnabled;
    return false;
  }

  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  return true;
}

void PlaylistBlockSync::flush() {
  if (m_dirtyBlockIds.isEmpty()) {
    return;
  }
  const QVector<QUuid> pending(m_dirtyBlockIds.begin(), m_dirtyBlockIds.end());
  m_dirtyBlockIds.clear();
  saveBlockIds(pending);
}

void PlaylistBlockSync::onBlocksModified(const QVector<QUuid> &blockIds) {
  if (!m_enabled) {
    for (const QUuid &id : blockIds) {
      if (!id.isNull()) {
        m_dirtyBlockIds.insert(id);
      }
    }
    return;
  }

  saveBlockIds(blockIds);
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
