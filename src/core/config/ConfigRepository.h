#ifndef CONFIGREPOSITORY_H
#define CONFIGREPOSITORY_H

#include <QAudioDevice>
#include <QList>
#include <QString>

#include "core/config/AppConfig.h"

class QSettings;

class ConfigRepository {
public:
  static AppConfig defaultConfig();
  static AppConfig load(const QString &dataDir,
                        QString *errorMessage = nullptr,
                        bool *loadedFromDisk = nullptr);
  static bool save(const QString &dataDir, const AppConfig &config,
                   QString *errorMessage = nullptr);

  static QString normalizeLanguageCode(const QString &code);
  static QString resolveStartupLocale(const AppConfig &config,
                                      bool loadedFromDisk = true,
                                      const QSettings *legacySettings = nullptr,
                                      const QString &systemLocaleName = QString());

  static QString encodeDeviceId(const QByteArray &rawId);
  static QAudioDevice
  resolveAudioDevice(const AudioDeviceConfig &deviceCfg,
                     const QList<QAudioDevice> &availableDevices,
                     bool *outMatchedExact = nullptr);
  static QAudioDevice resolveAudioDevice(const AudioDeviceConfig &deviceCfg,
                                         bool *outMatchedExact = nullptr);
};

#endif // CONFIGREPOSITORY_H
