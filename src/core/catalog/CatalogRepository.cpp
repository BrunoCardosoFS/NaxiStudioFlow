#include "CatalogRepository.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include "core/storage/AppPaths.h"
#include "core/storage/MediaPathResolver.h"

QJsonArray CatalogRepository::getFoldersJson(const QString &dbPath) {
  QFile catalogFile(AppPaths::catalogFilePath(dbPath));
  if (!catalogFile.open(QFile::ReadOnly)) {
    return QJsonArray();
  }

  const QByteArray data = catalogFile.readAll();
  catalogFile.close();

  QJsonParseError parseError;
  QJsonDocument jsonDocument = QJsonDocument::fromJson(data, &parseError);
  if (parseError.error != QJsonParseError::NoError || !jsonDocument.isObject()) {
    return QJsonArray();
  }

  const QJsonValue foldersVal =
      jsonDocument.object().value(QStringLiteral("folders"));
  return foldersVal.isArray() ? foldersVal.toArray() : QJsonArray();
}

QVector<FolderItem> CatalogRepository::loadFolders(const QString &dbPath) {
  const QJsonArray foldersArray = getFoldersJson(dbPath);
  QVector<FolderItem> items;
  items.reserve(foldersArray.size());

  for (const QJsonValue &val : foldersArray) {
    if (!val.isObject()) {
      continue;
    }
    const QJsonObject obj = val.toObject();
    FolderItem item;
    item.itemType = FolderItemType::Folder;
    item.id = obj.value(QStringLiteral("id")).toString();
    item.title = obj.value(QStringLiteral("title")).toString();
    item.path = MediaPathResolver::normalizePath(
        obj.value(QStringLiteral("path")).toString());
    item.type = mediaTypeFromString(obj.value(QStringLiteral("type")).toString(),
                                    MediaType::Other);

#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity pathCs = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity pathCs = Qt::CaseSensitive;
#endif

    auto appendMirror = [&item, pathCs](const QString &candidate) {
      const QString norm = MediaPathResolver::normalizePath(candidate);
      if (norm.isEmpty()) {
        return;
      }
      if (!item.path.isEmpty() &&
          QString::compare(norm, item.path, pathCs) == 0) {
        return;
      }
      for (const QString &existing : std::as_const(item.mirrorPaths)) {
        if (QString::compare(existing, norm, pathCs) == 0) {
          return;
        }
      }
      item.mirrorPaths.append(norm);
    };

    const QJsonValue singleMirrorVal = obj.value(QStringLiteral("mirrorPath"));
    if (singleMirrorVal.isString()) {
      appendMirror(singleMirrorVal.toString());
    }

    const QJsonValue mirrorsArrayVal = obj.value(QStringLiteral("mirrorPaths"));
    if (mirrorsArrayVal.isArray()) {
      const QJsonArray arr = mirrorsArrayVal.toArray();
      for (const QJsonValue &mirrorVal : arr) {
        if (mirrorVal.isString()) {
          appendMirror(mirrorVal.toString());
        }
      }
    }

    if (item.isCommandFolder() && obj.value("items").isArray()) {
      const QJsonArray inlineItems = obj.value("items").toArray();
      item.items.reserve(inlineItems.size());
      for (const QJsonValue &itemVal : inlineItems) {
        if (!itemVal.isObject()) {
          continue;
        }
        const QJsonObject itemObj = itemVal.toObject();
        const QString cmdStr =
            itemObj.value("command").toString().trimmed().toLower();
        const CommandType cmdType = commandTypeFromString(cmdStr);
        if (cmdType == CommandType::None) {
          continue;
        }

        CatalogItem ci;
        ci.itemType = CatalogItemType::Command;
        ci.mediaType = MediaType::Command;
        ci.commandType = cmdType;
        ci.commandId = cmdStr;
        ci.title = itemObj.value("title").toString().trimmed();
        if (ci.title.isEmpty()) {
          ci.title = (cmdType == CommandType::Pause)
                         ? QStringLiteral("Pausa")
                         : cmdStr;
        }
        ci.folderName = item.title;
        item.items.append(std::move(ci));
      }
    }

    items.append(std::move(item));
  }

  return items;
}

QString
CatalogRepository::generateUniqueFolderId(const QString &title,
                                          const QSet<QString> &existingIds) {
  QString decomposed = title.normalized(QString::NormalizationForm_KD);
  QString slug;
  slug.reserve(decomposed.size());
  bool prevHyphen = false;
  for (const QChar &ch : std::as_const(decomposed)) {
    if (ch.category() == QChar::Mark_NonSpacing) {
      continue;
    }
    if (ch.isLetterOrNumber() && ch.unicode() < 128) {
      slug.append(ch.toLower());
      prevHyphen = false;
    } else if (!slug.isEmpty() && !prevHyphen) {
      slug.append(QLatin1Char('-'));
      prevHyphen = true;
    }
  }
  while (slug.endsWith(QLatin1Char('-'))) {
    slug.chop(1);
  }
  if (slug.isEmpty()) {
    slug = QStringLiteral("folder-") +
           QUuid::createUuid().toString(QUuid::Id128).left(8);
  }

  if (!existingIds.contains(slug)) {
    return slug;
  }

  int suffix = 2;
  while (true) {
    const QString candidate =
        QStringLiteral("%1-%2").arg(slug).arg(suffix++);
    if (!existingIds.contains(candidate)) {
      return candidate;
    }
  }
}

bool CatalogRepository::saveFolders(const QString &dbPath,
                                    const QVector<FolderItem> &mediaFolders,
                                    QString *errorMessage) {
  if (errorMessage) {
    errorMessage->clear();
  }

  const QString catalogPath = AppPaths::catalogFilePath(dbPath);
  QJsonObject root;
  QJsonArray preservedCommandFolders;

  QFile existingFile(catalogPath);
  if (existingFile.exists() && existingFile.open(QFile::ReadOnly)) {
    QJsonParseError parseError;
    const QJsonDocument doc =
        QJsonDocument::fromJson(existingFile.readAll(), &parseError);
    existingFile.close();
    if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
      root = doc.object();
      const QJsonValue foldersVal = root.value(QStringLiteral("folders"));
      if (foldersVal.isArray()) {
        const QJsonArray existingArr = foldersVal.toArray();
        for (const QJsonValue &val : existingArr) {
          if (!val.isObject()) {
            continue;
          }
          const QJsonObject obj = val.toObject();
          if (mediaTypeFromString(obj.value(QStringLiteral("type")).toString(),
                                  MediaType::Other) == MediaType::Command) {
            preservedCommandFolders.append(obj);
          }
        }
      }
    }
  }

  if (!root.contains(QStringLiteral("version")) ||
      !root.value(QStringLiteral("version")).isDouble()) {
    root.insert(QStringLiteral("version"), 1);
  }

#ifdef Q_OS_WIN
  constexpr Qt::CaseSensitivity pathCs = Qt::CaseInsensitive;
#else
  constexpr Qt::CaseSensitivity pathCs = Qt::CaseSensitive;
#endif

  QSet<QString> usedIds;
  for (const QJsonValue &cmdVal : std::as_const(preservedCommandFolders)) {
    const QString cmdId =
        cmdVal.toObject().value(QStringLiteral("id")).toString().trimmed();
    if (!cmdId.isEmpty()) {
      usedIds.insert(cmdId);
    }
  }

  QJsonArray outFolders;
  for (const FolderItem &folder : mediaFolders) {
    if (folder.isHeader() || folder.isCommandFolder()) {
      continue;
    }

    QString folderId = folder.id.trimmed();
    if (folderId.isEmpty() || usedIds.contains(folderId)) {
      folderId = generateUniqueFolderId(folder.title, usedIds);
    }
    usedIds.insert(folderId);

    const QString normPath = MediaPathResolver::normalizePath(folder.path);
    QStringList dedupedMirrors;
    for (const QString &mirror : folder.mirrorPaths) {
      const QString normMirror = MediaPathResolver::normalizePath(mirror);
      if (normMirror.isEmpty()) {
        continue;
      }
      if (!normPath.isEmpty() &&
          QString::compare(normMirror, normPath, pathCs) == 0) {
        continue;
      }
      bool duplicate = false;
      for (const QString &existing : std::as_const(dedupedMirrors)) {
        if (QString::compare(existing, normMirror, pathCs) == 0) {
          duplicate = true;
          break;
        }
      }
      if (!duplicate) {
        dedupedMirrors.append(normMirror);
      }
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("id"), folderId);
    obj.insert(QStringLiteral("title"), folder.title.trimmed());
    obj.insert(QStringLiteral("type"), mediaTypeToString(folder.type));
    obj.insert(QStringLiteral("path"), normPath);
    if (!dedupedMirrors.isEmpty()) {
      QJsonArray mirrorArr;
      for (const QString &m : std::as_const(dedupedMirrors)) {
        mirrorArr.append(m);
      }
      obj.insert(QStringLiteral("mirrorPaths"), mirrorArr);
    }
    outFolders.append(obj);
  }

  for (const QJsonValue &cmdVal : std::as_const(preservedCommandFolders)) {
    outFolders.append(cmdVal);
  }

  root.insert(QStringLiteral("folders"), outFolders);

  const QString parentDir = QFileInfo(catalogPath).absolutePath();
  if (!QDir().mkpath(parentDir)) {
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to create catalog directory: %1")
              .arg(parentDir);
    }
    return false;
  }

  const QByteArray payload =
      QJsonDocument(root).toJson(QJsonDocument::Indented);
  QSaveFile outFile(catalogPath);
  if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to open catalog file for writing: %1")
              .arg(catalogPath);
    }
    return false;
  }

  if (outFile.write(payload) != payload.size() || !outFile.commit()) {
    outFile.cancelWriting();
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to commit catalog file: %1").arg(catalogPath);
    }
    return false;
  }

  return true;
}
