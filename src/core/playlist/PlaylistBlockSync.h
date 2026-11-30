#ifndef PLAYLISTBLOCKSYNC_H
#define PLAYLISTBLOCKSYNC_H

#include <QDate>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTime>
#include <QUuid>
#include <QVector>

class BlockRepository;
class PlaylistListModel;

class PlaylistBlockSync : public QObject {
  Q_OBJECT
public:
  PlaylistBlockSync(PlaylistListModel *model, BlockRepository *repository,
                    QObject *parent = nullptr);
  ~PlaylistBlockSync() override = default;

  bool isEnabled() const { return m_enabled; }
  void setEnabled(bool enabled) { m_enabled = enabled; }

  bool loadDayFromTime(const QDate &date, const QTime &referenceTime);
  bool loadFullDay(const QDate &date);
  void flush();

signals:
  void persistenceError(const QString &message);

private slots:
  void onBlocksModified(const QVector<QUuid> &blockIds);

private:
  PlaylistListModel *m_model = nullptr;
  BlockRepository *m_repository = nullptr;
  bool m_enabled = true;
  QSet<QUuid> m_dirtyBlockIds;

  bool saveBlockIds(const QVector<QUuid> &blockIds);
};

#endif // PLAYLISTBLOCKSYNC_H
