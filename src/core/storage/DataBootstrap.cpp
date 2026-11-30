#include "core/storage/DataBootstrap.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/storage/AppPaths.h"

namespace {
bool writeDefaultFileIfMissing(const QString &filePath, const QByteArray &data,
                               DataBootstrapResult &result) {
  if (QFileInfo::exists(filePath)) {
    return true;
  }

  QFile file(filePath);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    result.errorMessage =
        QStringLiteral("Failed to create default file: %1").arg(filePath);
    return false;
  }
  if (file.write(data) != data.size()) {
    file.close();
    result.errorMessage =
        QStringLiteral("Failed to write default file: %1").arg(filePath);
    return false;
  }
  file.close();
  result.createdFiles.append(QDir::cleanPath(filePath));
  return true;
}
} // namespace

QByteArray DataBootstrap::defaultCatalogJson() {
  QJsonObject pauseItem;
  pauseItem.insert(QStringLiteral("id"), QStringLiteral("pause"));
  pauseItem.insert(QStringLiteral("title"), QStringLiteral("Pausa"));
  pauseItem.insert(QStringLiteral("command"), QStringLiteral("pause"));

  QJsonArray items;
  items.append(pauseItem);

  QJsonObject commandFolder;
  commandFolder.insert(QStringLiteral("id"),
                       QStringLiteral("comandos-playlist"));
  commandFolder.insert(QStringLiteral("title"), QStringLiteral("Comandos"));
  commandFolder.insert(QStringLiteral("type"), QStringLiteral("command"));
  commandFolder.insert(QStringLiteral("items"), items);

  QJsonArray folders;
  folders.append(commandFolder);

  QJsonObject root;
  root.insert(QStringLiteral("version"), 1);
  root.insert(QStringLiteral("folders"), folders);

  return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QByteArray DataBootstrap::defaultBlockTemplateJson() {
  QJsonArray blocks;
  for (int slot = 0; slot < 48; ++slot) {
    const int hour = slot / 2;
    const int minute = (slot % 2) * 30;

    QJsonObject blockObj;
    blockObj.insert(QStringLiteral("time"),
                    QString::asprintf("%02d:%02d", hour, minute));
    blockObj.insert(QStringLiteral("title"), QString());
    blockObj.insert(QStringLiteral("commercial"), QJsonArray());
    blockObj.insert(QStringLiteral("music"), QJsonArray());
    blocks.append(blockObj);
  }

  QJsonObject root;
  root.insert(QStringLiteral("version"), 1);
  root.insert(QStringLiteral("blocks"), blocks);

  return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

DataBootstrapResult DataBootstrap::initialize(const QString &dataDir,
                                              bool createDefaultCatalog,
                                              bool createDefaultBlockTemplate) {
                                                DataBootstrapResult result;
                                                const QString trimmed =
                                                    dataDir.trimmed();
                                                if (trimmed.isEmpty()) {
                                                  result.errorMessage =
                                                      QStringLiteral(
                                                          "Data directory path "
                                                          "is empty.");
                                                  return result;
                                                }

                                                QDir dir;
                                                const QStringList requiredDirs =
                                                    {
                                                        trimmed,
                                                        AppPaths::blocksDir(
                                                            trimmed),
                                                        AppPaths::
                                                            blockTemplatesDir(
                                                                trimmed),
                                                        AppPaths::profilesDir(
                                                            trimmed),
                                                        AppPaths::logsDir(
                                                            trimmed),
                                                        AppPaths::configDir(
                                                            trimmed),
                                                    };

                                                for (const QString &subDir :
                                                     requiredDirs) {
                                                  const QFileInfo fi(subDir);
                                                  if (fi.exists()) {
                                                    if (!fi.isDir()) {
                                                      result.errorMessage =
                                                          QStringLiteral(
                                                              "Expected "
                                                              "directory but "
                                                              "found file: %1")
                                                              .arg(subDir);
                                                      return result;
                                                    }
                                                    continue;
                                                  }

                                                  if (!dir.mkpath(subDir)) {
                                                    result.errorMessage =
                                                        QStringLiteral(
                                                            "Failed to create "
                                                            "directory: %1")
                                                            .arg(subDir);
                                                    return result;
                                                  }
                                                  result.createdDirs.append(
                                                      QDir::cleanPath(subDir));
                                                }

                                                if (createDefaultCatalog) {
                                                    if (!writeDefaultFileIfMissing(
                                                            AppPaths::
                                                                catalogFilePath(
                                                                    trimmed),
                                                            defaultCatalogJson(),
                                                            result)) {
                                                      return result;
                                                    }
                                                  }

                                                  if (createDefaultBlockTemplate) {
                                                    if (!writeDefaultFileIfMissing(
                                                            AppPaths::
                                                                defaultBlockTemplatePath(
                                                                    trimmed),
                                                            defaultBlockTemplateJson(),
                                                            result)) {
                                                      return result;
                                                    }
                                                  }

                                                  result.ok = true;
                                                  return result;
                                                }
