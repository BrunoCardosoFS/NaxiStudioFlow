#include "CatalogListModel.h"

#include <QDataStream>
#include <QIODevice>

CatalogListModel::CatalogListModel(QObject *parent)
    : QAbstractListModel(parent) {}

int CatalogListModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return m_items.size();
}

QVariant CatalogListModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
    return QVariant();
  }

  const CatalogItem &item = m_items.at(index.row());

  switch (role) {
  case Qt::DisplayRole:
  case Qt::ToolTipRole:
    return item.title;
  case CatalogItemTypeRole:
    return static_cast<int>(item.itemType);
  case CatalogPathRole:
    return item.path;
  case CatalogMediaTypeRole:
    return static_cast<int>(item.mediaType);
  case CatalogDurationRole:
    return item.durationMs;
  case CatalogFolderNameRole:
    return item.folderName;
  case CatalogCommandTypeRole:
    return static_cast<int>(item.commandType);
  case CatalogCommandIdRole:
    return item.commandId;
  case CatalogFolderIdRole:
    return item.folderId;
  default:
    return QVariant();
  }
}

Qt::ItemFlags CatalogListModel::flags(const QModelIndex &index) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
    return Qt::NoItemFlags;
  }

  const CatalogItem &item = m_items.at(index.row());
  if (item.isHeader() || item.isLoading()) {
    // Cabeçalho de pasta ou estado carregando: visível mas não selecionável e
    // não arrastável
    return Qt::ItemIsEnabled;
  }

  return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

QStringList CatalogListModel::mimeTypes() const {
  return {"application/x-catalog-item", "text/uri-list"};
}

QMimeData *CatalogListModel::mimeData(const QModelIndexList &indexes) const {
  QMimeData *mime = new QMimeData();
  for (const QModelIndex &idx : indexes) {
    if (!idx.isValid() || idx.row() < 0 || idx.row() >= m_items.size()) {
      continue;
    }
    const CatalogItem &item = m_items.at(idx.row());
    if (item.isHeader() || item.isLoading()) {
      continue;
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << item.title << item.path << item.rawMediaType() << item.durationMs
           << static_cast<qint8>(item.itemType)
           << static_cast<qint8>(item.commandType) << item.commandId
           << item.folderId << item.relativePath;
    mime->setData("application/x-catalog-item", data);
    break; // Arrasto de item único
  }
  return mime;
}

void CatalogListModel::setItems(const QVector<CatalogItem> &items) {
  beginResetModel();
  m_items = items;
  endResetModel();
}

void CatalogListModel::showLoading(const QString &message) {
  beginResetModel();
  m_items.clear();
  CatalogItem item;
  item.itemType = CatalogItemType::Loading;
  item.title = message.isEmpty() ? "Carregando..." : message;
  m_items.append(std::move(item));
  endResetModel();
}

void CatalogListModel::clear() {
  beginResetModel();
  m_items.clear();
  endResetModel();
}

bool CatalogListModel::isLoading() const {
  return m_items.size() == 1 && m_items.first().isLoading();
}

const CatalogItem *CatalogListModel::itemAt(int row) const {
  if (row < 0 || row >= m_items.size()) {
    return nullptr;
  }
  return &m_items.at(row);
}
