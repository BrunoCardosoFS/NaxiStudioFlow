#ifndef FOLDERLISTMODEL_H
#define FOLDERLISTMODEL_H

#include <QAbstractListModel>
#include <QHash>
#include <QPointer>
#include <QString>
#include <QThread>
#include <QVector>

#include "core/catalog/FolderItem.h"
#include "core/storage/MediaPathResolver.h"

class FolderListModel : public QAbstractListModel {
  Q_OBJECT
public:
  explicit FolderListModel(QObject *parent = nullptr);
  ~FolderListModel() override;

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  Qt::ItemFlags flags(const QModelIndex &index) const override;

  void loadFromDatabase(const QString &pathDB, bool resolveAsync = false);
  void updateFolderResolution(const QString &folderId,
                              const FolderDirectoryResolution &resolution);
  void clear();

  const QVector<FolderItem> &items() const { return m_items; }
  const QVector<FolderItem> &mediaFolders() const { return m_mediaFoldersCache; }
  const FolderItem *mediaFolderById(const QString &id) const;
  const FolderItem *itemAt(int row) const;
  QModelIndex indexForId(const QString &id) const;
  QModelIndex indexForPath(const QString &path) const;
  QModelIndex firstFolderIndex() const;

signals:
  void folderStatusesResolved();

private:
  QVector<FolderItem> m_items;
  QVector<FolderItem> m_mediaFoldersCache;
  QHash<QString, int> m_mediaFolderIndexById;
  quint64 m_resolutionGeneration = 0;
  QVector<QPointer<QThread>> m_resolutionThreads;
};

#endif // FOLDERLISTMODEL_H
