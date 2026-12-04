#include "ConfigRepository.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMediaDevices>
#include <QSaveFile>
#include <QSettings>

#include <algorithm>

#include "core/storage/AppPaths.h"

namespace {
QJsonObject serializeDevice(const AudioDeviceConfig &dev) {
  QJsonObject obj;
  obj.insert(QStringLiteral("id"), dev.id);
  obj.insert(QStringLiteral("description"), dev.description);
  return obj;
}

AudioDeviceConfig parseDevice(const QJsonValue &val) {
  AudioDeviceConfig dev;
  if (!val.isObject()) {
    return dev;
  }
  const QJsonObject obj = val.toObject();
  dev.id = obj.value(QStringLiteral("id")).toString().trimmed();
  dev.description =
      obj.value(QStringLiteral("description")).toString().trimmed();
  return dev;
}

AppConfig clampConfig(AppConfig cfg) {
  cfg.version = AppConfig::kCurrentSchemaVersion;
  cfg.general.language =
      ConfigRepository::normalizeLanguageCode(cfg.general.language);
  cfg.audio.manualNextFadeMs =
      std::clamp<qint64>(cfg.audio.manualNextFadeMs, 0,
                         AudioConfig::kMaxManualNextFadeMs);
  cfg.audio.stopFadeMs = std::clamp<qint64>(cfg.audio.stopFadeMs, 0,
                                            AudioConfig::kMaxStopFadeMs);
  cfg.playlist.futureBlocksCount =
      std::clamp(cfg.playlist.futureBlocksCount,
                 PlaylistConfig::kMinFutureBlocksCount,
                 PlaylistConfig::kMaxFutureBlocksCount);
  cfg.playlist.finishedHistoryCount =
      std::clamp(cfg.playlist.finishedHistoryCount,
                 PlaylistConfig::kMinFinishedHistoryCount,
                 PlaylistConfig::kMaxFinishedHistoryCount);
  cfg.server.baseUrl = cfg.server.baseUrl.trimmed();
  cfg.server.stationId = cfg.server.stationId.trimmed();
  cfg.server.syncIntervalSeconds =
      std::clamp(cfg.server.syncIntervalSeconds,
                 ServerConfig::kMinSyncIntervalSeconds,
                 ServerConfig::kMaxSyncIntervalSeconds);
  return cfg;
}

QString mapLocaleToSupported(const QString &localeName) {
  const QString trimmed = localeName.trimmed();
  if (trimmed.startsWith(QLatin1String("en"), Qt::CaseInsensitive)) {
    return QStringLiteral("en_US");
  }
  if (trimmed.startsWith(QLatin1String("pt"), Qt::CaseInsensitive)) {
    return QStringLiteral("pt_BR");
  }
  return trimmed.isEmpty() ? QStringLiteral("pt_BR") : trimmed;
}
} // namespace

AppConfig ConfigRepository::defaultConfig() { return AppConfig{}; }

AppConfig ConfigRepository::load(const QString &dataDir, QString *errorMessage,
                                 bool *loadedFromDisk) {
  if (loadedFromDisk) {
    *loadedFromDisk = false;
  }
  if (errorMessage) {
    errorMessage->clear();
  }

  AppConfig cfg = defaultConfig();
  const QString path = AppPaths::settingsFilePath(dataDir);
  if (!QFileInfo::exists(path)) {
    return cfg;
  }

  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to open settings file: %1").arg(path);
    }
    return cfg;
  }

  const QByteArray raw = file.readAll();
  file.close();

  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
  if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
    if (errorMessage) {
      *errorMessage = QStringLiteral("Invalid JSON in settings file (%1): %2")
                          .arg(path, parseError.errorString());
    }
    return cfg;
  }

  const QJsonObject root = doc.object();
  if (root.contains(QStringLiteral("general")) &&
      root.value(QStringLiteral("general")).isObject()) {
    const QJsonObject gen = root.value(QStringLiteral("general")).toObject();
    if (gen.contains(QStringLiteral("language"))) {
      cfg.general.language =
          gen.value(QStringLiteral("language")).toString().trimmed();
    }
    if (gen.contains(QStringLiteral("startupMode"))) {
      cfg.general.startupMode = startupWindowModeFromString(
          gen.value(QStringLiteral("startupMode")).toString(),
          cfg.general.startupMode);
    }
    if (gen.contains(QStringLiteral("confirmOnCloseWhilePlaying")) &&
        gen.value(QStringLiteral("confirmOnCloseWhilePlaying")).isBool()) {
      cfg.general.confirmOnCloseWhilePlaying =
          gen.value(QStringLiteral("confirmOnCloseWhilePlaying")).toBool();
    }
  }

  if (root.contains(QStringLiteral("audio")) &&
      root.value(QStringLiteral("audio")).isObject()) {
    const QJsonObject aud = root.value(QStringLiteral("audio")).toObject();
    if (aud.contains(QStringLiteral("playlistDevice"))) {
      cfg.audio.playlistDevice =
          parseDevice(aud.value(QStringLiteral("playlistDevice")));
    }
    if (aud.contains(QStringLiteral("cartWallDevice"))) {
      cfg.audio.cartWallDevice =
          parseDevice(aud.value(QStringLiteral("cartWallDevice")));
    }
    if (aud.contains(QStringLiteral("cueDevice"))) {
      cfg.audio.cueDevice = parseDevice(aud.value(QStringLiteral("cueDevice")));
    }
    if (aud.contains(QStringLiteral("manualNextFadeMs")) &&
        aud.value(QStringLiteral("manualNextFadeMs")).isDouble()) {
      cfg.audio.manualNextFadeMs = static_cast<qint64>(
          aud.value(QStringLiteral("manualNextFadeMs")).toDouble());
    }
    if (aud.contains(QStringLiteral("stopFadeMs")) &&
        aud.value(QStringLiteral("stopFadeMs")).isDouble()) {
      cfg.audio.stopFadeMs = static_cast<qint64>(
          aud.value(QStringLiteral("stopFadeMs")).toDouble());
    }
  }

  if (root.contains(QStringLiteral("playlist")) &&
      root.value(QStringLiteral("playlist")).isObject()) {
    const QJsonObject pl = root.value(QStringLiteral("playlist")).toObject();
    if (pl.contains(QStringLiteral("futureBlocksCount")) &&
        pl.value(QStringLiteral("futureBlocksCount")).isDouble()) {
      cfg.playlist.futureBlocksCount =
          pl.value(QStringLiteral("futureBlocksCount")).toInt();
    }
    if (pl.contains(QStringLiteral("finishedHistoryCount")) &&
        pl.value(QStringLiteral("finishedHistoryCount")).isDouble()) {
      cfg.playlist.finishedHistoryCount =
          pl.value(QStringLiteral("finishedHistoryCount")).toInt();
    }
  }

  if (root.contains(QStringLiteral("server")) &&
      root.value(QStringLiteral("server")).isObject()) {
    const QJsonObject srv = root.value(QStringLiteral("server")).toObject();
    if (srv.contains(QStringLiteral("enabled")) &&
        srv.value(QStringLiteral("enabled")).isBool()) {
      cfg.server.enabled = srv.value(QStringLiteral("enabled")).toBool();
    }
    if (srv.contains(QStringLiteral("baseUrl"))) {
      cfg.server.baseUrl =
          srv.value(QStringLiteral("baseUrl")).toString().trimmed();
    }
    if (srv.contains(QStringLiteral("stationId"))) {
      cfg.server.stationId =
          srv.value(QStringLiteral("stationId")).toString().trimmed();
    }
    if (srv.contains(QStringLiteral("syncIntervalSeconds")) &&
        srv.value(QStringLiteral("syncIntervalSeconds")).isDouble()) {
      cfg.server.syncIntervalSeconds =
          srv.value(QStringLiteral("syncIntervalSeconds")).toInt();
    }
  }

  if (loadedFromDisk) {
    *loadedFromDisk = true;
  }
  return clampConfig(std::move(cfg));
}

bool ConfigRepository::save(const QString &dataDir, const AppConfig &config,
                            QString *errorMessage) {
  if (errorMessage) {
    errorMessage->clear();
  }

  const QString cfgDir = AppPaths::configDir(dataDir);
  if (!QDir().mkpath(cfgDir)) {
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to create config directory: %1").arg(cfgDir);
    }
    return false;
  }

  const AppConfig sanitized = clampConfig(config);

  QJsonObject generalObj;
  generalObj.insert(QStringLiteral("language"), sanitized.general.language);
  generalObj.insert(QStringLiteral("startupMode"),
                    startupWindowModeToString(sanitized.general.startupMode));
  generalObj.insert(QStringLiteral("confirmOnCloseWhilePlaying"),
                    sanitized.general.confirmOnCloseWhilePlaying);

  QJsonObject audioObj;
  audioObj.insert(QStringLiteral("playlistDevice"),
                  serializeDevice(sanitized.audio.playlistDevice));
  audioObj.insert(QStringLiteral("cartWallDevice"),
                  serializeDevice(sanitized.audio.cartWallDevice));
  audioObj.insert(QStringLiteral("cueDevice"),
                  serializeDevice(sanitized.audio.cueDevice));
  audioObj.insert(QStringLiteral("manualNextFadeMs"),
                  sanitized.audio.manualNextFadeMs);
  audioObj.insert(QStringLiteral("stopFadeMs"), sanitized.audio.stopFadeMs);

  QJsonObject playlistObj;
  playlistObj.insert(QStringLiteral("futureBlocksCount"),
                     sanitized.playlist.futureBlocksCount);
  playlistObj.insert(QStringLiteral("finishedHistoryCount"),
                     sanitized.playlist.finishedHistoryCount);

  QJsonObject serverObj;
  serverObj.insert(QStringLiteral("enabled"), sanitized.server.enabled);
  serverObj.insert(QStringLiteral("baseUrl"), sanitized.server.baseUrl);
  serverObj.insert(QStringLiteral("stationId"), sanitized.server.stationId);
  serverObj.insert(QStringLiteral("syncIntervalSeconds"),
                   sanitized.server.syncIntervalSeconds);

  QJsonObject root;
  root.insert(QStringLiteral("version"), AppConfig::kCurrentSchemaVersion);
  root.insert(QStringLiteral("general"), generalObj);
  root.insert(QStringLiteral("audio"), audioObj);
  root.insert(QStringLiteral("playlist"), playlistObj);
  root.insert(QStringLiteral("server"), serverObj);

  const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
  const QString path = AppPaths::settingsFilePath(dataDir);

  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to open settings file for writing: %1")
              .arg(path);
    }
    return false;
  }

  if (file.write(payload) != payload.size() || !file.commit()) {
    file.cancelWriting();
    if (errorMessage) {
      *errorMessage =
          QStringLiteral("Failed to commit settings file: %1").arg(path);
    }
    return false;
  }

  return true;
}

QString ConfigRepository::normalizeLanguageCode(const QString &code) {
  const QString trimmed = code.trimmed();
  if (trimmed.isEmpty() ||
      trimmed.compare(QLatin1String("auto"), Qt::CaseInsensitive) == 0) {
    return QString();
  }
  if (trimmed.compare(QLatin1String("pt_BR"), Qt::CaseInsensitive) == 0 ||
      trimmed.compare(QLatin1String("pt-BR"), Qt::CaseInsensitive) == 0 ||
      trimmed.compare(QLatin1String("pt"), Qt::CaseInsensitive) == 0) {
    return QStringLiteral("pt_BR");
  }
  if (trimmed.compare(QLatin1String("en_US"), Qt::CaseInsensitive) == 0 ||
      trimmed.compare(QLatin1String("en-US"), Qt::CaseInsensitive) == 0 ||
      trimmed.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0) {
    return QStringLiteral("en_US");
  }
  return QString();
}

QString ConfigRepository::resolveStartupLocale(
    const AppConfig &config, bool loadedFromDisk,
    const QSettings *legacySettings, const QString &systemLocaleName) {
  const QString configured = normalizeLanguageCode(config.general.language);
  if (!configured.isEmpty()) {
    return configured;
  }

  if (!loadedFromDisk && legacySettings &&
      legacySettings->contains(QStringLiteral("lang"))) {
    const QString legacy =
        normalizeLanguageCode(legacySettings->value(QStringLiteral("lang"))
                                  .toString());
    if (!legacy.isEmpty()) {
      return legacy;
    }
  }

  const QString sys = systemLocaleName.trimmed().isEmpty()
                          ? QLocale::system().name()
                          : systemLocaleName.trimmed();
  return mapLocaleToSupported(sys);
}

QString ConfigRepository::encodeDeviceId(const QByteArray &rawId) {
  return QString::fromLatin1(rawId.toBase64());
}

QAudioDevice ConfigRepository::resolveAudioDevice(
    const AudioDeviceConfig &deviceCfg,
    const QList<QAudioDevice> &availableDevices, bool *outMatchedExact) {
  if (outMatchedExact) {
    *outMatchedExact = false;
  }

  if (deviceCfg.isDefault()) {
    if (outMatchedExact) {
      *outMatchedExact = true;
    }
    return QMediaDevices::defaultAudioOutput();
  }

  if (!deviceCfg.id.isEmpty()) {
    for (const QAudioDevice &dev : availableDevices) {
      if (encodeDeviceId(dev.id()) == deviceCfg.id) {
        if (outMatchedExact) {
          *outMatchedExact = true;
        }
        return dev;
      }
    }
  }

  if (!deviceCfg.description.isEmpty()) {
    for (const QAudioDevice &dev : availableDevices) {
      if (dev.description().compare(deviceCfg.description,
                                    Qt::CaseInsensitive) == 0) {
        if (outMatchedExact) {
          *outMatchedExact = true;
        }
        return dev;
      }
    }
  }

  return QMediaDevices::defaultAudioOutput();
}

QAudioDevice ConfigRepository::resolveAudioDevice(
    const AudioDeviceConfig &deviceCfg, bool *outMatchedExact) {
  return resolveAudioDevice(deviceCfg, QMediaDevices::audioOutputs(),
                            outMatchedExact);
}
