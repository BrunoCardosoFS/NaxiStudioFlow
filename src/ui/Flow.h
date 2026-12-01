#ifndef FLOW_H
#define FLOW_H

#include <QCloseEvent>
#include <QHash>
#include <QList>
#include <QLocale>
#include <QMainWindow>
#include <QPointer>
#include <QSettings>
#include <QUuid>

#include <memory>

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

class Flow : public QMainWindow {
  Q_OBJECT

public:
  Flow(QWidget *parent = nullptr);
  ~Flow();

private slots:
  void on_btnFull_clicked();
  void openMixEditorForPlaylistItem(const QUuid &itemUuid);

private:
  Ui::Flow *ui;

  QSettings *settings = new QSettings("NaxStudio", "Flow", this);
  QString m_dataDir;
  CatalogWidget *catalogWidget = nullptr;
  PlaylistManager *playlistManager = nullptr;
  PlaylistItemDelegate *playlistDelegate = nullptr;
  std::unique_ptr<BlockRepository> m_blockRepository;
  PlaylistBlockSync *m_playlistBlockSync = nullptr;
  QPointer<MixEditor> m_mixEditor;
  mutable QHash<QString, QString> m_resolvedMediaPathCache;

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
