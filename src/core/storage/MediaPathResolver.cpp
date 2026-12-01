#include "core/storage/MediaPathResolver.h"

#include <QDir>
#include <QFileInfo>

namespace {
Qt::CaseSensitivity pathCaseSensitivity() {
#ifdef Q_OS_WIN
  return Qt::CaseInsensitive;
#else
  return Qt::CaseSensitive;
#endif
}

bool isRootPath(const QString &cleaned) {
  if (cleaned == QStringLiteral("/")) {
    return true;
  }
#ifdef Q_OS_WIN
  if (cleaned.size() == 3 && cleaned.at(1) == QLatin1Char(':') &&
      cleaned.at(2) == QLatin1Char('/')) {
    return true;
  }
#endif
  return false;
}

bool pathsEqualNormalized(const QString &normA, const QString &normB) {
  return QString::compare(normA, normB, pathCaseSensitivity()) == 0;
}

QString joinNormalizedDirAndRelative(const QString &normDir,
                                     const QString &relativeSubPath) {
  if (normDir.endsWith(QLatin1Char('/'))) {
    return normDir + relativeSubPath;
  }
  return normDir + QLatin1Char('/') + relativeSubPath;
}

bool extractRelativeSubPath(const QString &normalizedFilePath,
                            const QString &normBase, QString &outRelative) {
  if (normBase.isEmpty()) {
    return false;
  }
  const Qt::CaseSensitivity cs = pathCaseSensitivity();
  if (!normalizedFilePath.startsWith(normBase, cs)) {
    return false;
  }
  if (normBase.endsWith(QLatin1Char('/'))) {
    outRelative = normalizedFilePath.mid(normBase.size());
    return !outRelative.isEmpty();
  }
  if (normalizedFilePath.size() <= normBase.size() ||
      normalizedFilePath.at(normBase.size()) != QLatin1Char('/')) {
    return false;
  }
  outRelative = normalizedFilePath.mid(normBase.size() + 1);
  return !outRelative.isEmpty();
}

MediaFileResolution tryResolveInFolder(
    const FolderItem &folder, const QString &relativeSubPath,
    const QStringList *precomputedCandidates = nullptr,
    const QString &skipAlreadyFailedPath = QString()) {
  MediaFileResolution result;
  if (relativeSubPath.isEmpty()) {
    return result;
  }

  const QString normPrimary = MediaPathResolver::normalizePath(folder.path);
  QString prioritizedMirror;
  if (folder.usingMirror && !folder.activePath.isEmpty()) {
    prioritizedMirror = MediaPathResolver::normalizePath(folder.activePath);
    if (!prioritizedMirror.isEmpty()) {
      const QString candidateFile =
          joinNormalizedDirAndRelative(prioritizedMirror, relativeSubPath);
      if (skipAlreadyFailedPath.isEmpty() ||
          !pathsEqualNormalized(candidateFile, skipAlreadyFailedPath)) {
        const QFileInfo fi(candidateFile);
        if (fi.exists() && fi.isFile()) {
          result.resolvedPath = candidateFile;
          result.found = true;
          result.usedMirror =
              normPrimary.isEmpty() ||
              !pathsEqualNormalized(prioritizedMirror, normPrimary);
          result.folderId = folder.id;
          return result;
        }
      }
    }
  }

  const QStringList ownedCandidates =
      precomputedCandidates
          ? QStringList()
          : MediaPathResolver::collectCandidateDirs(folder.path,
                                                    folder.mirrorPaths);
  const QStringList &candidates =
      precomputedCandidates ? *precomputedCandidates : ownedCandidates;

  for (const QString &candidateDir : candidates) {
    if (!prioritizedMirror.isEmpty() &&
        pathsEqualNormalized(candidateDir, prioritizedMirror)) {
      continue;
    }
    const QString candidateFile =
        joinNormalizedDirAndRelative(candidateDir, relativeSubPath);
    if (!skipAlreadyFailedPath.isEmpty() &&
        pathsEqualNormalized(candidateFile, skipAlreadyFailedPath)) {
      continue;
    }
    const QFileInfo fi(candidateFile);
    if (fi.exists() && fi.isFile()) {
      result.resolvedPath = candidateFile;
      result.found = true;
      result.usedMirror =
          normPrimary.isEmpty() ||
          !pathsEqualNormalized(candidateDir, normPrimary);
      result.folderId = folder.id;
      return result;
    }
  }

  return result;
}

MediaFileResolution resolveAgainstFolder(
    const FolderItem &folder, const QString &normalizedOrigPath,
    bool allowFileNameFallback,
    const QString &skipAlreadyFailedPath = QString()) {
  const QStringList candidates =
      MediaPathResolver::collectCandidateDirs(folder.path, folder.mirrorPaths);
  for (const QString &candidateDir : candidates) {
    QString relativeSubPath;
    if (extractRelativeSubPath(normalizedOrigPath, candidateDir,
                               relativeSubPath)) {
      const MediaFileResolution res = tryResolveInFolder(
          folder, relativeSubPath, &candidates, skipAlreadyFailedPath);
      if (res.found) {
        return res;
      }
    }
  }

  if (allowFileNameFallback) {
    const QString fileName = QFileInfo(normalizedOrigPath).fileName();
    const MediaFileResolution res = tryResolveInFolder(
        folder, fileName, &candidates, skipAlreadyFailedPath);
    if (res.found) {
      return res;
    }
  }

  return MediaFileResolution{};
}

QString sanitizeRelativePath(const QString &rawRelative) {
  QString cleaned = QDir::fromNativeSeparators(rawRelative.trimmed());
  while (cleaned.startsWith(QLatin1Char('/'))) {
    cleaned.remove(0, 1);
  }
  while (cleaned.endsWith(QLatin1Char('/'))) {
    cleaned.chop(1);
  }
  if (cleaned.isEmpty()) {
    return QString();
  }

  const QStringList parts =
      cleaned.split(QLatin1Char('/'), Qt::SkipEmptyParts);
  if (parts.isEmpty()) {
    return QString();
  }
  for (const QString &part : parts) {
    if (part == QStringLiteral(".") || part == QStringLiteral("..")) {
      return QString();
    }
  }
  return parts.join(QLatin1Char('/'));
}
} // namespace

bool MediaPathResolver::isCatalogUri(const QString &path) {
  return path.trimmed().startsWith(QLatin1String(kCatalogUriScheme),
                                   Qt::CaseInsensitive);
}

bool MediaPathResolver::parseCatalogUri(const QString &uri, QString &outFolderId,
                                        QString &outRelativePath) {
  outFolderId.clear();
  outRelativePath.clear();

  const QString trimmed = uri.trimmed();
  if (!trimmed.startsWith(QLatin1String(kCatalogUriScheme),
                          Qt::CaseInsensitive)) {
    return false;
  }

  const QString remainder =
      trimmed.mid(static_cast<int>(qstrlen(kCatalogUriScheme)));
  const int slashIdx = remainder.indexOf(QLatin1Char('/'));
  if (slashIdx <= 0) {
    return false;
  }

  const QString folderId = remainder.left(slashIdx).trimmed();
  const QString relPath = sanitizeRelativePath(remainder.mid(slashIdx + 1));
  if (folderId.isEmpty() || folderId == QStringLiteral(".") ||
      folderId == QStringLiteral("..") || relPath.isEmpty()) {
    return false;
  }

  outFolderId = folderId;
  outRelativePath = relPath;
  return true;
}

QString MediaPathResolver::makeCatalogUri(const QString &folderId,
                                          const QString &relativePath) {
  const QString trimmedId = folderId.trimmed();
  const QString cleanRel = sanitizeRelativePath(relativePath);
  if (trimmedId.isEmpty() || cleanRel.isEmpty()) {
    return QString();
  }
  return QStringLiteral("%1%2/%3")
      .arg(QLatin1String(kCatalogUriScheme), trimmedId, cleanRel);
}

QString MediaPathResolver::toCatalogUri(const QString &filePath,
                                        const QVector<FolderItem> &folders,
                                        const QString &preferredFolderId) {
  if (isCatalogUri(filePath)) {
    return filePath.trimmed();
  }

  const QString normFile = normalizePath(filePath);
  if (normFile.isEmpty()) {
    return filePath;
  }

  auto tryFolderBest = [&normFile](const FolderItem &folder, int &outMatchLen,
                                   QString &outRel) -> bool {
    if (folder.isHeader() || folder.isCommandFolder() || folder.id.isEmpty()) {
      return false;
    }
    const QStringList candidates =
        collectCandidateDirs(folder.path, folder.mirrorPaths);
    bool matched = false;
    int localBestLen = -1;
    QString localBestRel;
    for (const QString &dir : candidates) {
      QString rel;
      if (extractRelativeSubPath(normFile, dir, rel) &&
          dir.size() > localBestLen) {
        localBestLen = dir.size();
        localBestRel = rel;
        matched = true;
      }
    }
    if (matched) {
      outMatchLen = localBestLen;
      outRel = localBestRel;
    }
    return matched;
  };

  if (!preferredFolderId.isEmpty()) {
    for (const FolderItem &folder : folders) {
      if (folder.id == preferredFolderId) {
        int matchLen = -1;
        QString rel;
        if (tryFolderBest(folder, matchLen, rel)) {
          const QString uri = makeCatalogUri(folder.id, rel);
          if (!uri.isEmpty()) {
            return uri;
          }
        }
      }
    }
  }

  int bestDirLen = -1;
  QString bestFolderId;
  QString bestRel;

  for (const FolderItem &folder : folders) {
    if (!preferredFolderId.isEmpty() && folder.id == preferredFolderId) {
      continue;
    }
    int matchLen = -1;
    QString rel;
    if (tryFolderBest(folder, matchLen, rel) && matchLen > bestDirLen) {
      bestDirLen = matchLen;
      bestFolderId = folder.id;
      bestRel = rel;
    }
  }

  if (bestDirLen >= 0) {
    const QString uri = makeCatalogUri(bestFolderId, bestRel);
    if (!uri.isEmpty()) {
      return uri;
    }
  }

  return filePath;
}

QString MediaPathResolver::normalizePath(const QString &path) {
  const QString trimmed = path.trimmed();
  if (trimmed.isEmpty()) {
    return QString();
  }

  QString cleaned = QDir::cleanPath(QDir::fromNativeSeparators(trimmed));
  while (cleaned.size() > 1 && cleaned.endsWith(QLatin1Char('/')) &&
         !isRootPath(cleaned)) {
    cleaned.chop(1);
  }
  return cleaned;
}

QString MediaPathResolver::networkRootKey(const QString &normalizedPath) {
  if (!normalizedPath.startsWith(QStringLiteral("//"))) {
    return QString();
  }
  const int hostStart = 2;
  const int slashAfterHost = normalizedPath.indexOf(QLatin1Char('/'), hostStart);
  if (slashAfterHost <= hostStart) {
    return QString();
  }
  const int shareStart = slashAfterHost + 1;
  const int slashAfterShare =
      normalizedPath.indexOf(QLatin1Char('/'), shareStart);
  const QString root = (slashAfterShare > shareStart)
                           ? normalizedPath.left(slashAfterShare)
                           : normalizedPath;
  if (root.size() <= shareStart) {
    return QString();
  }
#ifdef Q_OS_WIN
  return root.toLower();
#else
  return root;
#endif
}

bool MediaPathResolver::pathsEqual(const QString &a, const QString &b) {
  return pathsEqualNormalized(normalizePath(a), normalizePath(b));
}

QStringList MediaPathResolver::collectCandidateDirs(const QString &primaryPath,
                                                    const QStringList &mirrorPaths) {
  QStringList result;
  auto appendUnique = [&result](const QString &raw) {
    const QString norm = normalizePath(raw);
    if (norm.isEmpty()) {
      return;
    }
    for (const QString &existing : std::as_const(result)) {
      if (pathsEqualNormalized(existing, norm)) {
        return;
      }
    }
    result.append(norm);
  };

  appendUnique(primaryPath);
  for (const QString &mirror : mirrorPaths) {
    appendUnique(mirror);
  }
  return result;
}

FolderDirectoryResolution MediaPathResolver::resolveFolderDirectory(
    const QString &primaryPath, const QStringList &mirrorPaths,
    const QString &preferredActivePath, bool preferActivePath) {
  FolderDirectoryResolution res;

  const QString normPrimary = normalizePath(primaryPath);
  const QString normPreferred =
      preferActivePath ? normalizePath(preferredActivePath) : QString();

  if (preferActivePath && !normPreferred.isEmpty()) {
    const QFileInfo fi(normPreferred);
    if (fi.exists() && fi.isDir()) {
      res.resolvedDir = normPreferred;
      res.found = true;
      if (!normPrimary.isEmpty() &&
          pathsEqualNormalized(normPreferred, normPrimary)) {
        res.usedMirror = false;
        res.matchedMirrorIndex = -1;
      } else {
        res.usedMirror = true;
        res.matchedMirrorIndex = -1;
        for (int i = 0; i < mirrorPaths.size(); ++i) {
          if (pathsEqualNormalized(normalizePath(mirrorPaths.at(i)),
                                   normPreferred)) {
            res.matchedMirrorIndex = i;
            break;
          }
        }
      }
      return res;
    }
  }

  if (!normPrimary.isEmpty() &&
      (normPreferred.isEmpty() ||
       !pathsEqualNormalized(normPrimary, normPreferred))) {
    const QFileInfo fi(normPrimary);
    if (fi.exists() && fi.isDir()) {
      res.resolvedDir = normPrimary;
      res.found = true;
      res.usedMirror = false;
      res.matchedMirrorIndex = -1;
      return res;
    }
  }

  for (int i = 0; i < mirrorPaths.size(); ++i) {
    const QString normMirror = normalizePath(mirrorPaths.at(i));
    if (normMirror.isEmpty()) {
      continue;
    }
    if (!normPrimary.isEmpty() &&
        pathsEqualNormalized(normMirror, normPrimary)) {
      continue;
    }
    if (!normPreferred.isEmpty() &&
        pathsEqualNormalized(normMirror, normPreferred)) {
      continue;
    }
    const QFileInfo fi(normMirror);
    if (fi.exists() && fi.isDir()) {
      res.resolvedDir = normMirror;
      res.found = true;
      res.usedMirror = true;
      res.matchedMirrorIndex = i;
      return res;
    }
  }

  return res;
}

FolderDirectoryResolution
MediaPathResolver::resolveFolderDirectory(const FolderItem &folder) {
  return resolveFolderDirectory(folder.path, folder.mirrorPaths,
                                folder.activePath, folder.usingMirror);
}

MediaFileResolution
MediaPathResolver::resolveCatalogUriInFolder(const FolderItem &folder,
                                             const QString &relativePath) {
  if (folder.isHeader() || folder.isCommandFolder()) {
    return MediaFileResolution{};
  }
  const QString cleanRel = sanitizeRelativePath(relativePath);
  if (cleanRel.isEmpty()) {
    return MediaFileResolution{};
  }
  return tryResolveInFolder(folder, cleanRel);
}

MediaFileResolution MediaPathResolver::resolveMediaFile(
    const QString &originalPath, const QVector<FolderItem> &folders,
    const QString &preferredFolderId) {
  MediaFileResolution result;
  result.resolvedPath = originalPath;
  result.folderId = preferredFolderId;

  const QString trimmed = originalPath.trimmed();
  if (trimmed.isEmpty()) {
    return result;
  }

  if (trimmed.startsWith(QLatin1String(kCatalogUriScheme),
                         Qt::CaseInsensitive)) {
    QString uriFolderId;
    QString relativePath;
    if (!parseCatalogUri(trimmed, uriFolderId, relativePath)) {
      return result;
    }

    result.folderId = uriFolderId;
    for (const FolderItem &folder : folders) {
      if (folder.isHeader() || folder.isCommandFolder() ||
          folder.id != uriFolderId) {
        continue;
      }
      const MediaFileResolution res = tryResolveInFolder(folder, relativePath);
      if (res.found) {
        return res;
      }
    }
    return result;
  }

  const QFileInfo directFi(trimmed);
  if (directFi.exists() && directFi.isFile()) {
    result.resolvedPath = originalPath;
    result.found = true;
    result.usedMirror = false;
    return result;
  }

  const QString normalizedOrig = normalizePath(trimmed);

  if (!preferredFolderId.isEmpty()) {
    for (const FolderItem &folder : folders) {
      if (folder.isHeader() || folder.isCommandFolder() ||
          folder.id != preferredFolderId) {
        continue;
      }
      const MediaFileResolution res =
          resolveAgainstFolder(folder, normalizedOrig, true, normalizedOrig);
      if (res.found) {
        return res;
      }
    }
  }

  for (const FolderItem &folder : folders) {
    if (folder.isHeader() || folder.isCommandFolder()) {
      continue;
    }
    if (!preferredFolderId.isEmpty() && folder.id == preferredFolderId) {
      continue;
    }
    const MediaFileResolution res =
        resolveAgainstFolder(folder, normalizedOrig, false, normalizedOrig);
    if (res.found) {
      return res;
    }
  }

  return result;
}
