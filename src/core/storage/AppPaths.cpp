#include "core/storage/AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

#include "core/storage/DataBootstrap.h"

QString AppPaths::defaultDataDir(const QString &applicationDirPath) {
  const QString baseDir = applicationDirPath.trimmed().isEmpty()
                              ? QCoreApplication::applicationDirPath()
                              : applicationDirPath.trimmed();
  if (baseDir.isEmpty()) {
    return QDir::cleanPath(QStringLiteral("../data"));
  }
  return QDir::cleanPath(QDir::fromNativeSeparators(baseDir) +
                         QStringLiteral("/../data"));
}

QString AppPaths::resolveDataDir(const QSettings *settings,
                                 const QString &applicationDirPath,
                                 const QString &envOverride) {
  const QString envValue = !envOverride.isNull()
                               ? envOverride.trimmed()
                               : qEnvironmentVariable(kDataDirEnvVar).trimmed();
  if (!envValue.isEmpty()) {
    return QDir::cleanPath(QDir::fromNativeSeparators(envValue));
  }

  if (settings) {
    const QString configured =
        settings->value(QString::fromLatin1(kDataDirSettingsKey))
            .toString()
            .trimmed();
    if (!configured.isEmpty()) {
      return QDir::cleanPath(QDir::fromNativeSeparators(configured));
    }
  }

  return defaultDataDir(applicationDirPath);
}

QString AppPaths::displayDataDir(const QSettings *settings,
                                 const QString &envOverride) {
  const QString envValue = !envOverride.isNull()
                               ? envOverride.trimmed()
                               : qEnvironmentVariable(kDataDirEnvVar).trimmed();
  if (!envValue.isEmpty()) {
    return QDir::cleanPath(QDir::fromNativeSeparators(envValue));
  }

  if (settings) {
    const QString configured =
        settings->value(QString::fromLatin1(kDataDirSettingsKey))
            .toString()
            .trimmed();
    if (!configured.isEmpty()) {
      return QDir::cleanPath(QDir::fromNativeSeparators(configured));
    }
  }

  return QStringLiteral("../data");
}

QString AppPaths::catalogFilePath(const QString &dataDir) {
  return QDir(dataDir).filePath(QStringLiteral("catalog.json"));
}

QString AppPaths::blocksDir(const QString &dataDir) {
  return QDir(dataDir).filePath(QStringLiteral("blocks"));
}

QString AppPaths::blockTemplatesDir(const QString &dataDir) {
  return QDir(blocksDir(dataDir)).filePath(QStringLiteral("templates"));
}

QString AppPaths::defaultBlockTemplatePath(const QString &dataDir) {
  return QDir(blockTemplatesDir(dataDir))
      .filePath(QStringLiteral("default.json"));
}

QString AppPaths::weekdayBlockTemplatePath(const QString &dataDir,
                                           int weekdaySundayFirst) {
  return QDir(blockTemplatesDir(dataDir))
      .filePath(QStringLiteral("%1.json").arg(weekdaySundayFirst));
}

QString AppPaths::blocksYearDatabasePath(const QString &dataDir, int year) {
  return QDir(blocksDir(dataDir))
      .filePath(QStringLiteral("%1.db").arg(year, 4, 10, QLatin1Char('0')));
}

int AppPaths::weekdayNumberSundayFirst(const QDate &date) {
  if (!date.isValid()) {
    return 1;
  }
  // QDate::dayOfWeek(): 1=Mon..7=Sun -> convert to 1=Sun, 2=Mon..7=Sat
  return (date.dayOfWeek() % 7) + 1;
}

QString AppPaths::profilesDir(const QString &dataDir) {
  return QDir(dataDir).filePath(QStringLiteral("profiles"));
}

QString AppPaths::logsDir(const QString &dataDir) {
  return QDir(dataDir).filePath(QStringLiteral("logs"));
}

QString AppPaths::configDir(const QString &dataDir) {
  return QDir(dataDir).filePath(QStringLiteral("config"));
}

QString AppPaths::settingsFilePath(const QString &dataDir) {
  return QDir(configDir(dataDir)).filePath(QStringLiteral("settings.json"));
}

QByteArray AppPaths::defaultCatalogJson() {
  return DataBootstrap::defaultCatalogJson();
}

QByteArray AppPaths::defaultBlockTemplateJson() {
  return DataBootstrap::defaultBlockTemplateJson();
}

bool AppPaths::ensureDataStructure(const QString &dataDir,
                                   bool createDefaultCatalog,
                                   bool createDefaultBlockTemplate) {
  return DataBootstrap::initialize(dataDir, createDefaultCatalog,
                                   createDefaultBlockTemplate)
      .ok;
}
