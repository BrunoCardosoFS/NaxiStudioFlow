#ifndef TODOSETTINGSPAGES_H
#define TODOSETTINGSPAGES_H

#include <QObject>
#include <QWidget>

#include "core/config/AppConfig.h"

class TodoSettingsPages : public QObject {
  Q_OBJECT

public:
  static QWidget *createPlaylistPage(const PlaylistConfig &config,
                                     QWidget *parent = nullptr);
  static QWidget *createServerPage(const ServerConfig &config,
                                   QWidget *parent = nullptr);
  static QWidget *createShortcutsPage(QWidget *parent = nullptr);
  static QWidget *createIntegrationsPage(QWidget *parent = nullptr);
};

#endif // TODOSETTINGSPAGES_H
