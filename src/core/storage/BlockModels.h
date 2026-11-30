#ifndef BLOCKMODELS_H
#define BLOCKMODELS_H

#include <QDate>
#include <QString>
#include <QUuid>
#include <QVector>

#include "core/models.h"

struct BlockInsertionRecord {
  QUuid id;
  BlockType section = BlockType::Music;
  int position = 0;

  ItemType type = ItemType::Media;
  MediaType mediaType = MediaType::Music;
  QString title;
  QString path;

  CommandType commandType = CommandType::None;
  QString commandId;

  qint64 durationMs = 0;

  bool hasCustomMix = false;
  qint64 startPoint = 0;
  qint64 endPoint = 0;
  qint64 mixStart = 0;
  qint64 mixEnd = 0;
  qint64 fadeInEndPoint = 0;
  qint64 fadeOutStartPoint = 0;
  float startVolume = 1.0f;
  float endVolume = 1.0f;
  qint64 volumeUpStartPoint = 0;
  qint64 volumeUpEndPoint = 0;
  qint64 volumeDownStartPoint = 0;
  qint64 volumeDownEndPoint = 0;

  ItemOrigin origin = ItemOrigin::Manual;
  QString serverInsertionId;
  QString author;
  bool isLocallyModified = false;
  bool isRemoved = false;

  static BlockInsertionRecord fromPlaylistItem(const PlaylistItem &item,
                                               BlockType sectionType,
                                               int pos) {
    BlockInsertionRecord rec;
    rec.id = item.uuid.isNull() ? QUuid::createUuid() : item.uuid;
    rec.section = sectionType;
    rec.position = pos;
    rec.type = (item.type == ItemType::Command) ? ItemType::Command
                                                : ItemType::Media;
    rec.mediaType = item.mediaType;
    rec.title = item.title;
    rec.path = item.path;
    rec.commandType = item.commandType;
    rec.commandId = item.commandId;
    rec.durationMs = item.durationMs;
    rec.hasCustomMix = item.hasCustomMix;
    rec.startPoint = item.startPoint;
    rec.endPoint = item.endPoint;
    rec.mixStart = item.mixStart;
    rec.mixEnd = item.mixEnd;
    rec.fadeInEndPoint = item.fadeInEndPoint;
    rec.fadeOutStartPoint = item.fadeOutStartPoint;
    rec.startVolume = item.startVolume;
    rec.endVolume = item.endVolume;
    rec.volumeUpStartPoint = item.volumeUpStartPoint;
    rec.volumeUpEndPoint = item.volumeUpEndPoint;
    rec.volumeDownStartPoint = item.volumeDownStartPoint;
    rec.volumeDownEndPoint = item.volumeDownEndPoint;
    rec.origin = item.origin;
    rec.serverInsertionId = item.serverId;
    rec.author = item.author;
    rec.isLocallyModified = item.isLocallyModified;
    rec.isRemoved = false;
    return rec;
  }

  PlaylistItem toPlaylistItem(const QDate &date) const {
    PlaylistItem item;
    item.uuid = id.isNull() ? QUuid::createUuid() : id;
    item.status = PlaylistItemStatus::Default;
    item.blockType = section;
    item.type = (type == ItemType::Command) ? ItemType::Command
                                            : ItemType::Media;
    item.mediaType = (item.type == ItemType::Command) ? MediaType::Command
                                                      : mediaType;
    item.title = title;
    item.path = path;
    item.commandType = commandType;
    item.commandId = commandId;
    item.durationMs = durationMs;

    item.hasCustomMix = hasCustomMix;
    item.startPoint = startPoint;
    item.endPoint = endPoint;
    item.mixStart = mixStart;
    item.mixEnd = mixEnd;
    item.fadeInEndPoint = fadeInEndPoint;
    item.fadeOutStartPoint = fadeOutStartPoint;
    item.startVolume = startVolume;
    item.endVolume = endVolume;
    item.volumeUpStartPoint = volumeUpStartPoint;
    item.volumeUpEndPoint = volumeUpEndPoint;
    item.volumeDownStartPoint = volumeDownStartPoint;
    item.volumeDownEndPoint = volumeDownEndPoint;

    if (item.type == ItemType::Media && item.durationMs > 0) {
      if (item.endPoint <= 0) {
        item.endPoint = item.durationMs;
      }
      if (item.mixEnd <= item.startPoint) {
        item.mixEnd = item.endPoint;
      }
      if (item.fadeOutStartPoint <= 0) {
        item.fadeOutStartPoint = item.endPoint;
      }
    }

    item.blockDate = date;
    item.origin = origin;
    item.serverId = serverInsertionId;
    item.author = author;
    item.isLocallyModified = isLocallyModified;
    return item;
  }
};

struct ScheduleBlock {
  QUuid id;
  QDate date;
  QString time; // "HH:mm"
  QString title;
  ItemOrigin origin = ItemOrigin::Template;
  QString serverBlockId;
  bool isLocallyModified = false;

  QVector<BlockInsertionRecord> commercialItems;
  QVector<BlockInsertionRecord> musicItems;
};

inline QString blockSectionToString(BlockType section) {
  return (section == BlockType::Commercial) ? QStringLiteral("commercial")
                                            : QStringLiteral("music");
}

inline BlockType blockSectionFromString(const QString &name) {
  return (name.trimmed().toLower() == QStringLiteral("commercial"))
             ? BlockType::Commercial
             : BlockType::Music;
}

#endif // BLOCKMODELS_H
