#ifndef CATALOGITEM_H
#define CATALOGITEM_H

#include <QString>
#include <QtGlobal>

#include "core/models.h"

enum class CatalogItemType { File, Command, FolderHeader, Loading };

struct CatalogItem {
  CatalogItemType itemType = CatalogItemType::File;
  QString title;
  QString path;
  MediaType mediaType = MediaType::Jingle;
  qint64 durationMs = 0;
  QString folderName;
  QString folderId;
  QString relativePath;
  CommandType commandType = CommandType::None;
  QString commandId;

  qint8 rawMediaType() const { return static_cast<qint8>(mediaType); }
  bool isCommand() const { return itemType == CatalogItemType::Command; }
  bool isHeader() const { return itemType == CatalogItemType::FolderHeader; }
  bool isLoading() const { return itemType == CatalogItemType::Loading; }
};

enum CatalogRoles {
  CatalogItemTypeRole = Qt::UserRole + 100,
  CatalogPathRole,
  CatalogMediaTypeRole,
  CatalogDurationRole,
  CatalogFolderNameRole,
  CatalogCommandTypeRole,
  CatalogCommandIdRole,
  CatalogFolderIdRole
};

#endif // CATALOGITEM_H
