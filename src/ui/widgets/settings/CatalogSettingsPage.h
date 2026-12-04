#ifndef CATALOGSETTINGSPAGE_H
#define CATALOGSETTINGSPAGE_H

#include <QSet>
#include <QString>
#include <QVector>
#include <QWidget>

#include "core/catalog/FolderItem.h"

class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;

class CatalogSettingsPage : public QWidget {
  Q_OBJECT

public:
  explicit CatalogSettingsPage(QWidget *parent = nullptr);

  void setFolders(const QVector<FolderItem> &loadedFolders);
  QVector<FolderItem> mediaFolders() const;
  bool validate(QString *errorMessage = nullptr) const;
  bool isModified() const { return m_modified; }
  void markSaved();
  void addMirrorPath(const QString &path);

signals:
  void changed();

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
  void onFolderItemChanged(QListWidgetItem *current,
                           QListWidgetItem *previous);
  void onAddFolderClicked();
  void onRemoveFolderClicked();
  void onTitleEdited(const QString &text);
  void onTypeChanged(int index);
  void onPrimaryPathEdited(const QString &text);
  void onBrowsePrimaryPathClicked();
  void onAddMirrorClicked();
  void onRemoveMirrorClicked();
  void onMoveMirrorUpClicked();
  void onMoveMirrorDownClicked();
  void onMirrorSelectionChanged();

private:
  void rebuildFolderList(int selectFolderIndex = -1);
  QListWidgetItem *itemForFolderIndex(int folderIndex) const;
  void syncDetailFromSelectedFolder();
  void refreshPathStatusLabel(const FolderItem &folder);
  void updateMirrorButtonsState();
  QSet<QString> collectExistingIds(int excludeIndex = -1) const;
  void markModified();

  QVector<FolderItem> m_folders;
  QSet<QString> m_persistedIds;
  int m_selectedIndex = -1;
  bool m_syncing = false;
  bool m_modified = false;

  QListWidget *m_folderList = nullptr;
  QPushButton *m_btnAddFolder = nullptr;
  QPushButton *m_btnRemoveFolder = nullptr;

  QWidget *m_detailPanel = nullptr;
  QLineEdit *m_titleEdit = nullptr;
  QLineEdit *m_idEdit = nullptr;
  QComboBox *m_typeCombo = nullptr;
  QLineEdit *m_primaryPathEdit = nullptr;
  QPushButton *m_btnBrowsePrimary = nullptr;
  QLabel *m_statusLabel = nullptr;

  QListWidget *m_mirrorList = nullptr;
  QPushButton *m_btnAddMirror = nullptr;
  QPushButton *m_btnRemoveMirror = nullptr;
  QPushButton *m_btnMoveMirrorUp = nullptr;
  QPushButton *m_btnMoveMirrorDown = nullptr;
};

#endif // CATALOGSETTINGSPAGE_H
