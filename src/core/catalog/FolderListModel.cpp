#include "FolderListModel.h"
#include "CatalogRepository.h"

#include <QHash>
#include <QList>
#include <QMetaObject>
#include <QSet>

namespace {
FolderDirectoryResolution
resolveWithNetworkCircuitBreaker(const FolderItem &folder,
                                 QSet<QString> &failedNetworkRoots) {
  const QString normPrimary = MediaPathResolver::normalizePath(folder.path);
  const QString netRoot = MediaPathResolver::networkRootKey(normPrimary);

  if (!netRoot.isEmpty() && failedNetworkRoots.contains(netRoot)) {
    return MediaPathResolver::resolveFolderDirectory(QString(),
                                                     folder.mirrorPaths);
  }

  const FolderDirectoryResolution res = MediaPathResolver::resolveFolderDirectory(
      normPrimary, folder.mirrorPaths);
  if (!netRoot.isEmpty() && (!res.found || res.usedMirror)) {
    failedNetworkRoots.insert(netRoot);
  }
  return res;
}

QVector<FolderDirectoryResolution>
resolveFoldersBatch(const QVector<FolderItem> &mediaFolders) {
  QVector<FolderDirectoryResolution> results;
  results.reserve(mediaFolders.size());
  QSet<QString> failedNetworkRoots;
  for (const FolderItem &folder : mediaFolders) {
    results.append(resolveWithNetworkCircuitBreaker(folder, failedNetworkRoots));
  }
  return results;
}
} // namespace

FolderListModel::FolderListModel(QObject *parent)
    : QAbstractListModel(parent) {}

FolderListModel::~FolderListModel() {
  ++m_resolutionGeneration;
  for (const QPointer<QThread> &thread : std::as_const(m_resolutionThreads)) {
    if (thread && thread->isRunning()) {
      thread->wait();
    }
  }
}

int FolderListModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return m_items.size();
}

QVariant FolderListModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
    return QVariant();
  }

  const FolderItem &item = m_items.at(index.row());

  switch (role) {
  case Qt::DisplayRole:
    return item.title;
  case Qt::ToolTipRole: {
    if (item.isHeader() || item.isCommandFolder()) {
      return item.title;
    }
    if (!item.accessible) {
      return QStringLiteral("%1\n%2").arg(item.title,
                                          tr("Caminho indisponível"));
    }
    if (item.usingMirror) {
      return QStringLiteral("%1\n%2 (%3)").arg(item.title, item.activePath,
                                               tr("Espelho local"));
    }
    return QStringLiteral("%1\n%2").arg(item.title, item.activePath);
  }
  case FolderItemTypeRole:
    return static_cast<int>(item.itemType);
  case FolderPathRole:
    return item.path;
  case FolderTypeRole:
    return static_cast<int>(item.type);
  case FolderIdRole:
    return item.id;
  case FolderMirrorPathsRole:
    return item.mirrorPaths;
  case FolderActivePathRole:
    return item.activePath;
  case FolderUsingMirrorRole:
    return item.usingMirror;
  case FolderAccessibleRole:
    return item.accessible;
  default:
    return QVariant();
  }
}

Qt::ItemFlags FolderListModel::flags(const QModelIndex &index) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
    return Qt::NoItemFlags;
  }

  const FolderItem &item = m_items.at(index.row());
  if (item.isHeader()) {
    return Qt::ItemIsEnabled; // Cabeçalho não selecionável
  }

  return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

void FolderListModel::loadFromDatabase(const QString &pathDB, bool resolveAsync) {
  ++m_resolutionGeneration;
  const quint64 generation = m_resolutionGeneration;

  beginResetModel();
  m_items.clear();
  m_mediaFoldersCache.clear();
  m_mediaFolderIndexById.clear();

  const QVector<FolderItem> loadedFolders = CatalogRepository::loadFolders(pathDB);

  // Agrupa as pastas por categoria (tipo)
  QHash<MediaType, QVector<FolderItem>> groupedFolders;
  m_mediaFoldersCache.reserve(loadedFolders.size());
  m_mediaFolderIndexById.reserve(loadedFolders.size());
  QSet<QString> failedNetworkRoots;

  for (FolderItem item : loadedFolders) {
    if (item.isCommandFolder()) {
      item.activePath.clear();
      item.usingMirror = false;
      item.accessible = true;
    } else {
      if (resolveAsync) {
        if (!item.path.isEmpty()) {
          item.activePath = item.path;
          item.usingMirror = false;
          item.accessible = true;
        } else if (!item.mirrorPaths.isEmpty()) {
          item.activePath = item.mirrorPaths.first();
          item.usingMirror = true;
          item.accessible = true;
        } else {
          item.activePath.clear();
          item.usingMirror = false;
          item.accessible = false;
        }
      } else {
        const FolderDirectoryResolution res =
            resolveWithNetworkCircuitBreaker(item, failedNetworkRoots);
        item.activePath = res.resolvedDir;
        item.usingMirror = res.usedMirror;
        item.accessible = res.found;
      }

      if (!item.id.isEmpty()) {
        m_mediaFolderIndexById.insert(item.id, m_mediaFoldersCache.size());
      }
      m_mediaFoldersCache.append(item);
    }
    groupedFolders[item.type].append(std::move(item));
  }

  // Ordem padrão de exibição das categorias
  QList<MediaType> categoryOrder = {
      MediaType::Command,
      MediaType::Jingle,
      MediaType::Music,
      MediaType::Commercial,
      MediaType::Other,
  };
  for (auto it = groupedFolders.constBegin(); it != groupedFolders.constEnd(); ++it) {
    if (!categoryOrder.contains(it.key())) {
      categoryOrder.append(it.key());
    }
  }

  auto categoryTitle = [](MediaType type) -> QString {
    switch (type) {
    case MediaType::Jingle:
      return tr("Vinhetas");
    case MediaType::Music:
      return tr("Músicas");
    case MediaType::Commercial:
      return tr("Comerciais");
    case MediaType::Command:
      return tr("Comandos");
    default:
      return tr("Outros");
    }
  };

  for (MediaType cat : categoryOrder) {
    if (!groupedFolders.contains(cat) || groupedFolders[cat].isEmpty()) {
      continue;
    }

    // Cabeçalho de Categoria
    FolderItem header;
    header.itemType = FolderItemType::CategoryHeader;
    header.title = categoryTitle(cat);
    header.type = cat;
    m_items.append(header);

    // Pastas pertencentes à categoria
    m_items.append(groupedFolders[cat]);
  }

  endResetModel();

  if (!resolveAsync) {
    emit folderStatusesResolved();
    return;
  }

  if (m_mediaFoldersCache.isEmpty()) {
    emit folderStatusesResolved();
    return;
  }

  m_resolutionThreads.erase(
      std::remove_if(m_resolutionThreads.begin(), m_resolutionThreads.end(),
                     [](const QPointer<QThread> &t) {
                       return !t || t->isFinished();
                     }),
      m_resolutionThreads.end());

  QVector<FolderItem> snapshot = m_mediaFoldersCache;
  QPointer<FolderListModel> self(this);
  QThread *worker = QThread::create([self, generation, snapshot = std::move(snapshot)]() {
    QVector<FolderDirectoryResolution> resolutions =
        resolveFoldersBatch(snapshot);
    if (!self) {
      return;
    }
    QMetaObject::invokeMethod(
        self,
        [self, generation, resolutions = std::move(resolutions)]() {
          if (!self || self->m_resolutionGeneration != generation) {
            return;
          }

          const int count =
              qMin(self->m_mediaFoldersCache.size(), resolutions.size());
          static const QList<int> resolutionRoles = {
              FolderActivePathRole, FolderUsingMirrorRole,
              FolderAccessibleRole, Qt::ToolTipRole};

          for (int i = 0; i < count; ++i) {
            FolderItem &cached = self->m_mediaFoldersCache[i];
            const FolderDirectoryResolution &res = resolutions.at(i);
            const bool changed = (cached.activePath != res.resolvedDir) ||
                                 (cached.usingMirror != res.usedMirror) ||
                                 (cached.accessible != res.found);
            if (!changed) {
              continue;
            }

            cached.activePath = res.resolvedDir;
            cached.usingMirror = res.usedMirror;
            cached.accessible = res.found;

            for (int row = 0; row < self->m_items.size(); ++row) {
              FolderItem &rowItem = self->m_items[row];
              if (rowItem.isHeader() || rowItem.isCommandFolder()) {
                continue;
              }
              const bool sameFolder =
                  !cached.id.isEmpty()
                      ? (rowItem.id == cached.id)
                      : (rowItem.path == cached.path &&
                         rowItem.title == cached.title &&
                         rowItem.type == cached.type);
              if (sameFolder) {
                rowItem.activePath = res.resolvedDir;
                rowItem.usingMirror = res.usedMirror;
                rowItem.accessible = res.found;
                const QModelIndex idx = self->index(row, 0);
                emit self->dataChanged(idx, idx, resolutionRoles);
                break;
              }
            }
          }

          emit self->folderStatusesResolved();
        },
        Qt::QueuedConnection);
  });

  m_resolutionThreads.append(worker);
  connect(worker, &QThread::finished, worker, &QObject::deleteLater);
  worker->start();
}

void FolderListModel::updateFolderResolution(
    const QString &folderId, const FolderDirectoryResolution &resolution) {
  if (folderId.isEmpty()) {
    return;
  }

  const auto it = m_mediaFolderIndexById.constFind(folderId);
  if (it == m_mediaFolderIndexById.constEnd()) {
    return;
  }

  const int cacheIdx = it.value();
  if (cacheIdx < 0 || cacheIdx >= m_mediaFoldersCache.size()) {
    return;
  }

  FolderItem &cached = m_mediaFoldersCache[cacheIdx];
  const bool changed = (cached.activePath != resolution.resolvedDir) ||
                       (cached.usingMirror != resolution.usedMirror) ||
                       (cached.accessible != resolution.found);
  if (!changed) {
    return;
  }

  cached.activePath = resolution.resolvedDir;
  cached.usingMirror = resolution.usedMirror;
  cached.accessible = resolution.found;

  static const QList<int> resolutionRoles = {
      FolderActivePathRole, FolderUsingMirrorRole, FolderAccessibleRole,
      Qt::ToolTipRole};
  for (int row = 0; row < m_items.size(); ++row) {
    FolderItem &rowItem = m_items[row];
    if (!rowItem.isHeader() && !rowItem.isCommandFolder() &&
        rowItem.id == folderId) {
      rowItem.activePath = resolution.resolvedDir;
      rowItem.usingMirror = resolution.usedMirror;
      rowItem.accessible = resolution.found;
      const QModelIndex idx = index(row, 0);
      emit dataChanged(idx, idx, resolutionRoles);
      break;
    }
  }
}

void FolderListModel::clear() {
  ++m_resolutionGeneration;
  beginResetModel();
  m_items.clear();
  m_mediaFoldersCache.clear();
  m_mediaFolderIndexById.clear();
  endResetModel();
}

const FolderItem *FolderListModel::mediaFolderById(const QString &id) const {
  if (id.isEmpty()) {
    return nullptr;
  }
  const auto it = m_mediaFolderIndexById.constFind(id);
  if (it == m_mediaFolderIndexById.constEnd()) {
    return nullptr;
  }
  const int idx = it.value();
  if (idx < 0 || idx >= m_mediaFoldersCache.size()) {
    return nullptr;
  }
  return &m_mediaFoldersCache.at(idx);
}

const FolderItem *FolderListModel::itemAt(int row) const {
  if (row < 0 || row >= m_items.size()) {
    return nullptr;
  }
  return &m_items.at(row);
}

QModelIndex FolderListModel::indexForId(const QString &id) const {
  if (id.isEmpty()) {
    return QModelIndex();
  }
  for (int i = 0; i < m_items.size(); ++i) {
    if (!m_items[i].isHeader() && m_items[i].id == id) {
      return index(i, 0);
    }
  }
  return QModelIndex();
}

QModelIndex FolderListModel::indexForPath(const QString &path) const {
  if (path.isEmpty()) {
    return QModelIndex();
  }
  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items[i].isHeader()) {
      continue;
    }
    if (MediaPathResolver::pathsEqual(m_items[i].path, path) ||
        (!m_items[i].activePath.isEmpty() &&
         MediaPathResolver::pathsEqual(m_items[i].activePath, path))) {
      return index(i, 0);
    }
  }
  return QModelIndex();
}

QModelIndex FolderListModel::firstFolderIndex() const {
  for (int i = 0; i < m_items.size(); ++i) {
    if (!m_items[i].isHeader()) {
      return index(i, 0);
    }
  }
  return QModelIndex();
}
