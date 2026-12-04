#ifndef CATALOGREPOSITORY_H
#define CATALOGREPOSITORY_H

#include <QJsonArray>
#include <QSet>
#include <QString>
#include <QVector>

#include "core/catalog/FolderItem.h"

class CatalogRepository {
public:
  static QJsonArray getFoldersJson(const QString &dbPath);
  static QVector<FolderItem> loadFolders(const QString &dbPath);
  static bool saveFolders(const QString &dbPath,
                          const QVector<FolderItem> &mediaFolders,
                          QString *errorMessage = nullptr);
  static QString generateUniqueFolderId(const QString &title,
                                        const QSet<QString> &existingIds);
};

#endif // CATALOGREPOSITORY_H
