#ifndef AUDIOSETTINGSPAGE_H
#define AUDIOSETTINGSPAGE_H

#include <QAudioDevice>
#include <QList>
#include <QWidget>

#include "core/config/AppConfig.h"

class QComboBox;
class QMediaDevices;
class QPushButton;
class QSpinBox;

class AudioSettingsPage : public QWidget {
  Q_OBJECT

public:
  explicit AudioSettingsPage(QWidget *parent = nullptr);

  void setConfig(const AudioConfig &config);
  AudioConfig config() const;
  void resetToDefaults();
  void refreshAudioDevices();

signals:
  void changed();

private:
  void populateDeviceCombo(QComboBox *combo, const AudioDeviceConfig &target,
                           const QList<QAudioDevice> &devices);
  static AudioDeviceConfig readDeviceCombo(const QComboBox *combo);

  QMediaDevices *m_mediaDevices = nullptr;
  QComboBox *m_playlistCombo = nullptr;
  QComboBox *m_cartWallCombo = nullptr;
  QComboBox *m_cueCombo = nullptr;
  QPushButton *m_btnRefreshDevices = nullptr;

  QSpinBox *m_manualNextFadeSpin = nullptr;
  QSpinBox *m_stopFadeSpin = nullptr;

  bool m_syncing = false;
};

#endif // AUDIOSETTINGSPAGE_H
