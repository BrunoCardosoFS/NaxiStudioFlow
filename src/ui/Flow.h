#ifndef FLOW_H
#define FLOW_H

#include <QCache>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QList>
#include <QLocale>
#include <QMainWindow>
#include <QPointer>
#include <QSettings>
#include <QUuid>

#include <memory>

#include "core/config/AppConfig.h"
#include "core/models.h"
#include "ui/widgets/catalog/CatalogWidget.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class Flow;
}
QT_END_NAMESPACE

class BlockRepository;
class PlaylistBlockSync;
class PlaylistManager;
class PlaylistItemDelegate;
class MixEditor;
class SettingsDialog;

class Flow : public QMainWindow {
  Q_OBJECT

public:
  Flow(QWidget *parent = nullptr);
  ~Flow();

private slots:
  void on_btnFull_clicked();
  void openMixEditorForPlaylistItem(const QUuid &itemUuid);
  void openSettingsDialog();
  void onSettingsApplied(const AppConfig &config, bool catalogChanged);

private:
  Ui::Flow *ui;

  QSettings *settings = new QSettings("NaxStudio", "Flow", this);
  QString m_dataDir;
  QString m_activeLocale;
  AppConfig m_appConfig;
  CatalogWidget *catalogWidget = nullptr;
  PlaylistManager *playlistManager = nullptr;
  PlaylistItemDelegate *playlistDelegate = nullptr;
  std::unique_ptr<BlockRepository> m_blockRepository;
  PlaylistBlockSync *m_playlistBlockSync = nullptr;
  struct CachedMediaPath {
    QString resolvedPath;
    bool found = false;
    qint64 timestampMs = 0;
  };

  QPointer<MixEditor> m_mixEditor;
  QPointer<SettingsDialog> m_settingsDialog;
  mutable QCache<QString, CachedMediaPath> m_resolvedMediaPathCache;
  mutable QElapsedTimer m_mediaCacheClock;

  void applyAppConfig(const AppConfig &config);
  QString resolveMediaPath(const QString &path) const;
  void saveLayout();
  void restoreLayout();
  void updateClock();
  void updateTransportButtons(PlaylistStatus status);

protected:
  void changeEvent(QEvent *event) override;
  void closeEvent(QCloseEvent *event) override;
  bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif // FLOW_H
