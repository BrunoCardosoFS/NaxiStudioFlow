#ifndef MEDIAPATHRESOLVER_H
#define MEDIAPATHRESOLVER_H

#include <QString>
#include <QStringList>
#include <QVector>

#include "core/catalog/FolderItem.h"

struct FolderDirectoryResolution {
  QString resolvedDir;
  bool found = false;
  bool usedMirror = false;
  int matchedMirrorIndex = -1;
};

struct MediaFileResolution {
  QString resolvedPath;
  bool found = false;
  bool usedMirror = false;
  QString folderId;
};

class MediaPathResolver {
public:
  static constexpr const char *kCatalogUriScheme = "catalog://";

  static bool isCatalogUri(const QString &path);
  static bool parseCatalogUri(const QString &uri, QString &outFolderId,
                              QString &outRelativePath);
  static QString makeCatalogUri(const QString &folderId,
                                const QString &relativePath);
  static QString toCatalogUri(const QString &filePath,
                              const QVector<FolderItem> &folders,
                              const QString &preferredFolderId = QString());

  static QString normalizePath(const QString &path);
  static QString networkRootKey(const QString &normalizedPath);
  static bool pathsEqual(const QString &a, const QString &b);
  static QStringList collectCandidateDirs(const QString &primaryPath,
                                          const QStringList &mirrorPaths);

  static FolderDirectoryResolution
  resolveFolderDirectory(const QString &primaryPath,
                         const QStringList &mirrorPaths,
                         const QString &preferredActivePath = QString(),
                         bool preferActivePath = false);
  static FolderDirectoryResolution
  resolveFolderDirectory(const FolderItem &folder);

  static MediaFileResolution
  resolveCatalogUriInFolder(const FolderItem &folder,
                            const QString &relativePath);

  // Local cascade (primary -> mirrorPaths). Supports both
  // catalog://<folderId>/<relPath> and absolute file paths. Returns found=false
  // when absent so M18 can later plug NaxServer network streaming as step 3.
  static MediaFileResolution
  resolveMediaFile(const QString &originalPath,
                   const QVector<FolderItem> &folders,
                   const QString &preferredFolderId = QString());
};

#endif // MEDIAPATHRESOLVER_H
