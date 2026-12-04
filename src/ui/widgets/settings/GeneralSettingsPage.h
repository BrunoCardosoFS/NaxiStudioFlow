#ifndef GENERALSETTINGSPAGE_H
#define GENERALSETTINGSPAGE_H

#include <QString>
#include <QWidget>

#include "core/config/AppConfig.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

class GeneralSettingsPage : public QWidget {
  Q_OBJECT

public:
  explicit GeneralSettingsPage(QWidget *parent = nullptr);

  void setConfig(const GeneralConfig &config, const QString &activeLocale,
                 const QString &resolvedDataDir,
                 const QString &displayDataDir = QString());
  GeneralConfig config() const;
  void resetToDefaults();

signals:
  void changed();

private slots:
  void onLanguageChanged();
  void onOpenDataDirClicked();

private:
  void updateRestartNotice();

  QComboBox *m_languageCombo = nullptr;
  QLabel *m_restartNoticeLabel = nullptr;
  QComboBox *m_startupModeCombo = nullptr;
  QCheckBox *m_confirmCloseCheck = nullptr;
  QLineEdit *m_dataDirEdit = nullptr;
  QPushButton *m_btnOpenDataDir = nullptr;

  QString m_activeLocale;
  QString m_dataDir;
  QString m_displayDataDir;
  bool m_syncing = false;
};

#endif // GENERALSETTINGSPAGE_H
