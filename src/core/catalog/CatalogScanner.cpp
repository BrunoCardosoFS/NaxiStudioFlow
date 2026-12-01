#include "CatalogScanner.h"

#include <QDirIterator>
#include <QFileInfo>
#include <QSet>
#include <algorithm>

#include "core/storage/MediaPathResolver.h"

namespace {
const QStringList &audioExtensions() {
  static const QStringList filters = {"*.mp3", "*.wav",  "*.opus",
                                      "*.aac", "*.flac", "*.webm",
                                      "*.m4a", "*.ogg",  "*.wma"};
  return filters;
}
} // namespace

CatalogScannerWorker::CatalogScannerWorker(QObject *parent) : QObject(parent) {}

void CatalogScannerWorker::cancel(int requestId) {
  m_cancelledRequestId.storeRelease(requestId);
}

void CatalogScannerWorker::scanLocal(int requestId, const QString &path,
                                     const QStringList &mirrorPaths,
                                     const QString &search, MediaType mediaType,
                                     const QString &folderId,
                                     const QString &activePath,
                                     bool usingMirror) {
  QVector<CatalogItem> result;
  const FolderDirectoryResolution dirResolution =
      MediaPathResolver::resolveFolderDirectory(path, mirrorPaths, activePath,
                                                usingMirror);
  if (!folderId.isEmpty()) {
    emit folderResolutionObserved(folderId, dirResolution.resolvedDir,
                                  dirResolution.found, dirResolution.usedMirror);
  }
  if (!dirResolution.found) {
    emit scanFinished(requestId, result, path, false);
    return;
  }
  const QString targetDir = dirResolution.resolvedDir;
  result.reserve(256);

  const QString trimmedSearch = search.trimmed();
  QDirIterator it(targetDir, audioExtensions(),
                  QDir::Files | QDir::NoDotAndDotDot);

  while (it.hasNext()) {
    if (m_cancelledRequestId.loadAcquire() >= requestId) {
      return;
    }
    const QString filePath = it.next();
    const QString fileName = it.fileName();

    if (trimmedSearch.isEmpty() ||
        fileName.contains(trimmedSearch, Qt::CaseInsensitive)) {
      CatalogItem item;
      item.itemType = CatalogItemType::File;
      item.title = fileName;
      item.path = filePath;
      item.mediaType = mediaType;
      item.folderId = folderId;
      item.relativePath = fileName;
      result.append(std::move(item));
    }
  }

  if (m_cancelledRequestId.loadAcquire() >= requestId) {
    return;
  }

  std::sort(result.begin(), result.end(),
            [](const CatalogItem &a, const CatalogItem &b) {
              return QString::compare(a.title, b.title, Qt::CaseInsensitive) <
                     0;
            });

  emit scanFinished(requestId, result, targetDir, false);
}

void CatalogScannerWorker::scanGlobal(int requestId,
                                      const QList<CatalogFolderTarget> &folders,
                                      const QString &search) {
  QVector<CatalogItem> result;
  const QString trimmedSearch = search.trimmed();
  QSet<QString> failedNetworkRoots;

  for (const CatalogFolderTarget &folder : folders) {
    if (m_cancelledRequestId.loadAcquire() >= requestId) {
      return;
    }

    if (folder.isCommandFolder) {
      QVector<CatalogItem> matchingCommands;
      matchingCommands.reserve(folder.inlineItems.size());

      for (const CatalogItem &cmd : folder.inlineItems) {
        if (m_cancelledRequestId.loadAcquire() >= requestId) {
          return;
        }
        if (trimmedSearch.isEmpty() ||
            cmd.title.contains(trimmedSearch, Qt::CaseInsensitive) ||
            cmd.commandId.contains(trimmedSearch, Qt::CaseInsensitive)) {
          CatalogItem copy = cmd;
          copy.folderName = folder.title;
          matchingCommands.append(std::move(copy));
        }
      }

      if (!matchingCommands.isEmpty()) {
        CatalogItem header;
        header.itemType = CatalogItemType::FolderHeader;
        header.title = folder.title;
        header.folderName = folder.title;
        header.mediaType = MediaType::Command;

        result.append(std::move(header));
        result.append(std::move(matchingCommands));
      }
      continue;
    }

    const QString normPrimary = MediaPathResolver::normalizePath(folder.path);
    const QString netRoot = MediaPathResolver::networkRootKey(normPrimary);
    const bool skipPrimary =
        !folder.usingMirror && !netRoot.isEmpty() &&
        failedNetworkRoots.contains(netRoot);

    const FolderDirectoryResolution dirResolution =
        skipPrimary
            ? MediaPathResolver::resolveFolderDirectory(
                  QString(), folder.mirrorPaths, folder.activePath, false)
            : MediaPathResolver::resolveFolderDirectory(
                  normPrimary, folder.mirrorPaths, folder.activePath,
                  folder.usingMirror);

    if (!netRoot.isEmpty() &&
        (!dirResolution.found || dirResolution.usedMirror)) {
      failedNetworkRoots.insert(netRoot);
    }
    if (!folder.id.isEmpty()) {
      emit folderResolutionObserved(folder.id, dirResolution.resolvedDir,
                                    dirResolution.found,
                                    dirResolution.usedMirror);
    }
    if (!dirResolution.found) {
      continue;
    }

    QDirIterator it(dirResolution.resolvedDir, audioExtensions(),
                    QDir::Files | QDir::NoDotAndDotDot);
    QVector<CatalogItem> folderFiles;
    folderFiles.reserve(64);

    while (it.hasNext()) {
      if (m_cancelledRequestId.loadAcquire() >= requestId) {
        return;
      }
      const QString filePath = it.next();
      const QString fileName = it.fileName();

      if (trimmedSearch.isEmpty() ||
          fileName.contains(trimmedSearch, Qt::CaseInsensitive)) {
        CatalogItem item;
        item.itemType = CatalogItemType::File;
        item.title = fileName;
        item.path = filePath;
        item.mediaType = folder.mediaType();
        item.folderName = folder.title;
        item.folderId = folder.id;
        item.relativePath = fileName;
        folderFiles.append(std::move(item));
      }
    }

    if (!folderFiles.isEmpty()) {
      std::sort(folderFiles.begin(), folderFiles.end(),
                [](const CatalogItem &a, const CatalogItem &b) {
                  return QString::compare(a.title, b.title,
                                          Qt::CaseInsensitive) < 0;
                });

      CatalogItem header;
      header.itemType = CatalogItemType::FolderHeader;
      header.title = folder.title;
      header.folderName = folder.title;
      header.mediaType = folder.mediaType();

      result.append(std::move(header));
      result.append(std::move(folderFiles));
    }
  }

  if (m_cancelledRequestId.loadAcquire() >= requestId) {
    return;
  }

  emit scanFinished(requestId, result, QString(), true);
}

CatalogScanner::CatalogScanner(QObject *parent)
    : QObject(parent), m_worker(new CatalogScannerWorker()) {
  qRegisterMetaType<QList<CatalogFolderTarget>>("QList<CatalogFolderTarget>");
  qRegisterMetaType<QVector<CatalogItem>>("QVector<CatalogItem>");
  qRegisterMetaType<MediaType>("MediaType");

  m_worker->moveToThread(&m_workerThread);

  connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);

  connect(this, &CatalogScanner::requestScanLocal, m_worker,
          &CatalogScannerWorker::scanLocal, Qt::QueuedConnection);
  connect(this, &CatalogScanner::requestScanGlobal, m_worker,
          &CatalogScannerWorker::scanGlobal, Qt::QueuedConnection);
  connect(this, &CatalogScanner::requestCancel, m_worker,
          &CatalogScannerWorker::cancel, Qt::DirectConnection);

  connect(m_worker, &CatalogScannerWorker::scanFinished, this,
          &CatalogScanner::onScanFinished, Qt::QueuedConnection);
  connect(m_worker, &CatalogScannerWorker::folderResolutionObserved, this,
          &CatalogScanner::folderResolutionObserved, Qt::QueuedConnection);

  m_workerThread.start();
}

CatalogScanner::~CatalogScanner() {
  cancelCurrentScan();
  m_workerThread.quit();
  m_workerThread.wait();
}

void CatalogScanner::cancelCurrentScan() {
  const int current = m_currentRequestId.loadRelaxed();
  if (current > 0) {
    emit requestCancel(current);
  }
}

void CatalogScanner::scanLocal(const QString &path, const QString &search,
                               MediaType mediaType) {
  scanLocal(path, QStringList(), search, mediaType);
}

void CatalogScanner::scanLocal(const QString &path,
                               const QStringList &mirrorPaths,
                               const QString &search, MediaType mediaType,
                               const QString &folderId,
                               const QString &activePath, bool usingMirror) {
  cancelCurrentScan();
  const int reqId = m_currentRequestId.fetchAndAddRelaxed(1) + 1;
  emit requestScanLocal(reqId, path, mirrorPaths, search, mediaType, folderId,
                        activePath, usingMirror);
}

void CatalogScanner::scanGlobal(const QList<CatalogFolderTarget> &folders,
                                const QString &search) {
  cancelCurrentScan();
  const int reqId = m_currentRequestId.fetchAndAddRelaxed(1) + 1;
  emit requestScanGlobal(reqId, folders, search);
}

void CatalogScanner::onScanFinished(int requestId,
                                    const QVector<CatalogItem> &list,
                                    const QString &pathFolder, bool isGlobal) {
  if (requestId != m_currentRequestId.loadAcquire()) {
    return; // Descarte de resultados de buscas canceladas/desatualizadas
  }
  emit finish(list, pathFolder, isGlobal);
}
