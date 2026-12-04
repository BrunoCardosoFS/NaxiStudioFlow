#include "CatalogSettingsPage.h"

#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "core/catalog/CatalogRepository.h"
#include "core/storage/MediaPathResolver.h"
#include "ui/widgets/catalog/FolderItemDelegate.h"

namespace {
constexpr int kFolderIndexRole = Qt::UserRole;
} // namespace

CatalogSettingsPage::CatalogSettingsPage(QWidget *parent) : QWidget(parent) {
  auto *rootLayout = new QVBoxLayout(this);
  rootLayout->setContentsMargins(20, 20, 20, 20);
  rootLayout->setSpacing(14);

  auto *headerLabel = new QLabel(tr("Catálogo"), this);
  headerLabel->setProperty("pageTitle", true);
  rootLayout->addWidget(headerLabel);

  auto *subtitleLabel =
      new QLabel(tr("Gerencie as pastas de mídia e configure caminhos espelho "
                    "locais como alternativa."),
                 this);
  subtitleLabel->setProperty("mutedText", true);
  subtitleLabel->setWordWrap(true);
  rootLayout->addWidget(subtitleLabel);

  auto *contentRow = new QHBoxLayout();
  contentRow->setSpacing(14);

  // Left card: Folder list
  auto *listCard = new QWidget(this);
  listCard->setProperty("settingsCard", true);
  listCard->setMinimumWidth(230);
  listCard->setMaximumWidth(270);

  auto *listLayout = new QVBoxLayout(listCard);
  listLayout->setContentsMargins(12, 12, 12, 12);
  listLayout->setSpacing(8);

  auto *listTitle = new QLabel(tr("Pastas cadastradas"), listCard);
  listTitle->setProperty("cardTitle", true);
  listLayout->addWidget(listTitle);

  m_folderList = new QListWidget(listCard);
  m_folderList->setObjectName(QStringLiteral("listCatalogFolders"));
  m_folderList->setSelectionMode(QAbstractItemView::SingleSelection);
  m_folderList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_folderList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  m_folderList->setFocusPolicy(Qt::NoFocus);
  m_folderList->setMouseTracking(true);
  m_folderList->viewport()->setMouseTracking(true);
  m_folderList->viewport()->installEventFilter(this);
  m_folderList->setItemDelegate(new FolderItemDelegate(m_folderList));
  listLayout->addWidget(m_folderList, 1);

  auto *folderBtns = new QHBoxLayout();
  folderBtns->setSpacing(6);

  m_btnAddFolder = new QPushButton(tr("Adicionar"), listCard);
  m_btnAddFolder->setObjectName(QStringLiteral("btnAddCatalogFolder"));
  m_btnAddFolder->setCursor(Qt::PointingHandCursor);
  m_btnAddFolder->setMinimumHeight(32);

  m_btnRemoveFolder = new QPushButton(tr("Remover"), listCard);
  m_btnRemoveFolder->setObjectName(QStringLiteral("btnRemoveCatalogFolder"));
  m_btnRemoveFolder->setCursor(Qt::PointingHandCursor);
  m_btnRemoveFolder->setMinimumHeight(32);

  folderBtns->addWidget(m_btnAddFolder);
  folderBtns->addWidget(m_btnRemoveFolder);
  listLayout->addLayout(folderBtns);

  contentRow->addWidget(listCard);

  // Right scrollable area containing Folder details card
  auto *detailScroll = new QScrollArea(this);
  detailScroll->setObjectName(QStringLiteral("catalogDetailScrollArea"));
  detailScroll->setWidgetResizable(true);
  detailScroll->setFrameShape(QFrame::NoFrame);
  detailScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

  auto *detailScrollHost = new QWidget(detailScroll);
  detailScrollHost->setObjectName(QStringLiteral("catalogDetailScrollHost"));
  auto *detailScrollLayout = new QVBoxLayout(detailScrollHost);
  detailScrollLayout->setContentsMargins(0, 0, 4, 0);
  detailScrollLayout->setSpacing(0);

  m_detailPanel = new QWidget(detailScrollHost);
  m_detailPanel->setProperty("settingsCard", true);

  auto *detailLayout = new QVBoxLayout(m_detailPanel);
  detailLayout->setContentsMargins(16, 14, 16, 16);
  detailLayout->setSpacing(10);

  auto *detailTitle = new QLabel(tr("Detalhes da Pasta"), m_detailPanel);
  detailTitle->setProperty("cardTitle", true);
  detailLayout->addWidget(detailTitle);

  auto *form = new QFormLayout();
  form->setContentsMargins(0, 4, 0, 0);
  form->setSpacing(10);
  form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

  m_titleEdit = new QLineEdit(m_detailPanel);
  m_titleEdit->setObjectName(QStringLiteral("editFolderTitle"));
  m_titleEdit->setPlaceholderText(tr("Ex.: Pop Internacional"));
  m_titleEdit->setMinimumHeight(34);

  m_idEdit = new QLineEdit(m_detailPanel);
  m_idEdit->setObjectName(QStringLiteral("editFolderId"));
  m_idEdit->setReadOnly(true);
  m_idEdit->setMinimumHeight(34);
  m_idEdit->setToolTip(tr("Identificador usado nas referências portáveis "
                          "catalog://<id>/<arquivo>."));

  m_typeCombo = new QComboBox(m_detailPanel);
  m_typeCombo->setObjectName(QStringLiteral("comboFolderType"));
  m_typeCombo->setMinimumHeight(34);
  m_typeCombo->addItem(QIcon(QStringLiteral(":/images/catalog/jingle.svg")),
                       tr("Vinhetas"), static_cast<int>(MediaType::Jingle));
  m_typeCombo->addItem(QIcon(QStringLiteral(":/images/catalog/music.svg")),
                       tr("Músicas"), static_cast<int>(MediaType::Music));
  m_typeCombo->addItem(QIcon(QStringLiteral(":/images/catalog/commercial.svg")),
                       tr("Comerciais"),
                       static_cast<int>(MediaType::Commercial));
  m_typeCombo->addItem(QIcon(QStringLiteral(":/images/catalog/other.svg")),
                       tr("Outros"), static_cast<int>(MediaType::Other));

  auto *primaryPathRow = new QHBoxLayout();
  primaryPathRow->setSpacing(8);
  m_primaryPathEdit = new QLineEdit(m_detailPanel);
  m_primaryPathEdit->setObjectName(QStringLiteral("editFolderPrimaryPath"));
  m_primaryPathEdit->setPlaceholderText(
      tr("Caminho principal da pasta no disco ou rede"));
  m_primaryPathEdit->setMinimumHeight(34);

  m_btnBrowsePrimary = new QPushButton(tr("Procurar..."), m_detailPanel);
  m_btnBrowsePrimary->setObjectName(QStringLiteral("btnBrowsePrimaryPath"));
  m_btnBrowsePrimary->setCursor(Qt::PointingHandCursor);
  m_btnBrowsePrimary->setMinimumHeight(34);

  primaryPathRow->addWidget(m_primaryPathEdit, 1);
  primaryPathRow->addWidget(m_btnBrowsePrimary);

  form->addRow(tr("Título"), m_titleEdit);
  form->addRow(tr("ID"), m_idEdit);
  form->addRow(tr("Categoria"), m_typeCombo);
  form->addRow(tr("Caminho primário"), primaryPathRow);
  detailLayout->addLayout(form);

  m_statusLabel = new QLabel(m_detailPanel);
  m_statusLabel->setObjectName(QStringLiteral("labelFolderPathStatus"));
  m_statusLabel->setProperty("mutedText", true);
  m_statusLabel->setWordWrap(true);
  detailLayout->addWidget(m_statusLabel);

  auto *mirrorTitle = new QLabel(
      tr("Caminhos espelho locais (ordem de prioridade)"), m_detailPanel);
  mirrorTitle->setProperty("cardTitle", true);
  detailLayout->addWidget(mirrorTitle);

  m_mirrorList = new QListWidget(m_detailPanel);
  m_mirrorList->setObjectName(QStringLiteral("listMirrorPaths"));
  m_mirrorList->setMinimumHeight(120);
  m_mirrorList->setMaximumHeight(200);
  detailLayout->addWidget(m_mirrorList);

  auto *mirrorBtns = new QHBoxLayout();
  mirrorBtns->setSpacing(6);

  m_btnAddMirror = new QPushButton(tr("Adicionar espelho..."), m_detailPanel);
  m_btnAddMirror->setObjectName(QStringLiteral("btnAddMirrorPath"));
  m_btnAddMirror->setCursor(Qt::PointingHandCursor);
  m_btnAddMirror->setMinimumHeight(30);

  m_btnRemoveMirror = new QPushButton(tr("Remover"), m_detailPanel);
  m_btnRemoveMirror->setObjectName(QStringLiteral("btnRemoveMirrorPath"));
  m_btnRemoveMirror->setCursor(Qt::PointingHandCursor);
  m_btnRemoveMirror->setMinimumHeight(30);

  m_btnMoveMirrorUp = new QPushButton(tr("Subir"), m_detailPanel);
  m_btnMoveMirrorUp->setObjectName(QStringLiteral("btnMoveMirrorUp"));
  m_btnMoveMirrorUp->setCursor(Qt::PointingHandCursor);
  m_btnMoveMirrorUp->setMinimumHeight(30);

  m_btnMoveMirrorDown = new QPushButton(tr("Descer"), m_detailPanel);
  m_btnMoveMirrorDown->setObjectName(QStringLiteral("btnMoveMirrorDown"));
  m_btnMoveMirrorDown->setCursor(Qt::PointingHandCursor);
  m_btnMoveMirrorDown->setMinimumHeight(30);

  mirrorBtns->addWidget(m_btnAddMirror);
  mirrorBtns->addWidget(m_btnRemoveMirror);
  mirrorBtns->addStretch(1);
  mirrorBtns->addWidget(m_btnMoveMirrorUp);
  mirrorBtns->addWidget(m_btnMoveMirrorDown);
  detailLayout->addLayout(mirrorBtns);

  detailScrollLayout->addWidget(m_detailPanel);
  detailScrollLayout->addStretch(1);
  detailScroll->setWidget(detailScrollHost);

  contentRow->addWidget(detailScroll, 1);
  rootLayout->addLayout(contentRow, 1);

  connect(m_folderList, &QListWidget::currentItemChanged, this,
          &CatalogSettingsPage::onFolderItemChanged);
  connect(m_btnAddFolder, &QPushButton::clicked, this,
          &CatalogSettingsPage::onAddFolderClicked);
  connect(m_btnRemoveFolder, &QPushButton::clicked, this,
          &CatalogSettingsPage::onRemoveFolderClicked);
  connect(m_titleEdit, &QLineEdit::textEdited, this,
          &CatalogSettingsPage::onTitleEdited);
  connect(m_typeCombo, &QComboBox::currentIndexChanged, this,
          &CatalogSettingsPage::onTypeChanged);
  connect(m_primaryPathEdit, &QLineEdit::textEdited, this,
          &CatalogSettingsPage::onPrimaryPathEdited);
  connect(m_btnBrowsePrimary, &QPushButton::clicked, this,
          &CatalogSettingsPage::onBrowsePrimaryPathClicked);
  connect(m_btnAddMirror, &QPushButton::clicked, this,
          &CatalogSettingsPage::onAddMirrorClicked);
  connect(m_btnRemoveMirror, &QPushButton::clicked, this,
          &CatalogSettingsPage::onRemoveMirrorClicked);
  connect(m_btnMoveMirrorUp, &QPushButton::clicked, this,
          &CatalogSettingsPage::onMoveMirrorUpClicked);
  connect(m_btnMoveMirrorDown, &QPushButton::clicked, this,
          &CatalogSettingsPage::onMoveMirrorDownClicked);
  connect(m_mirrorList, &QListWidget::currentRowChanged, this,
          [this](int) { onMirrorSelectionChanged(); });

  syncDetailFromSelectedFolder();
}

void CatalogSettingsPage::setFolders(const QVector<FolderItem> &loadedFolders) {
  m_syncing = true;
  m_folders.clear();
  m_persistedIds.clear();
  m_modified = false;

  for (const FolderItem &f : loadedFolders) {
    if (f.isHeader() || f.isCommandFolder()) {
      continue;
    }
    m_folders.append(f);
    if (!f.id.trimmed().isEmpty()) {
      m_persistedIds.insert(f.id.trimmed());
    }
  }

  int firstDisplayFolderIdx = -1;
  if (!m_folders.isEmpty()) {
    static const QList<MediaType> categoryOrder = {
        MediaType::Jingle,
        MediaType::Music,
        MediaType::Commercial,
        MediaType::Other,
    };
    for (MediaType cat : categoryOrder) {
      for (int i = 0; i < m_folders.size(); ++i) {
        if (m_folders.at(i).type == cat) {
          firstDisplayFolderIdx = i;
          break;
        }
      }
      if (firstDisplayFolderIdx >= 0) {
        break;
      }
    }
    if (firstDisplayFolderIdx < 0) {
      firstDisplayFolderIdx = 0;
    }
  }

  rebuildFolderList(firstDisplayFolderIdx);
  m_syncing = false;
  syncDetailFromSelectedFolder();
}

QVector<FolderItem> CatalogSettingsPage::mediaFolders() const {
  return m_folders;
}

bool CatalogSettingsPage::validate(QString *errorMessage) const {
  if (errorMessage) {
    errorMessage->clear();
  }

  for (int i = 0; i < m_folders.size(); ++i) {
    const FolderItem &f = m_folders.at(i);
    if (f.title.trimmed().isEmpty()) {
      if (errorMessage) {
        *errorMessage =
            tr("A pasta na posição %1 precisa ter um título.").arg(i + 1);
      }
      return false;
    }
    if (!f.hasAnyPath()) {
      if (errorMessage) {
        *errorMessage = tr("A pasta \"%1\" precisa ter um caminho primário ou "
                           "pelo menos um espelho local.")
                            .arg(f.title.trimmed());
      }
      return false;
    }
  }
  return true;
}

void CatalogSettingsPage::markSaved() {
  m_modified = false;
  m_persistedIds.clear();
  for (const FolderItem &f : std::as_const(m_folders)) {
    if (!f.id.trimmed().isEmpty()) {
      m_persistedIds.insert(f.id.trimmed());
    }
  }
}

  void CatalogSettingsPage::rebuildFolderList(int selectFolderIndex) {
    const bool prevSyncing = m_syncing;
    m_syncing = true;

    m_folderList->clear();

      static const QList<MediaType> categoryOrder = {
          MediaType::Jingle,
          MediaType::Music,
          MediaType::Commercial,
          MediaType::Other,
      };

      auto categoryTitle = [](MediaType type) -> QString {
        switch (type) {
        case MediaType::Jingle:
          return tr("Vinhetas");
        case MediaType::Music:
          return tr("Músicas");
        case MediaType::Commercial:
          return tr("Comerciais");
        default:
          return tr("Outros");
        }
      };

      QListWidgetItem *selectedItem = nullptr;

      for (MediaType cat : categoryOrder) {
        QList<int> indicesInCat;
        for (int i = 0; i < m_folders.size(); ++i) {
          const MediaType normalized =
              (m_folders.at(i).type == MediaType::Jingle ||
               m_folders.at(i).type == MediaType::Music ||
               m_folders.at(i).type == MediaType::Commercial)
                  ? m_folders.at(i).type
                  : MediaType::Other;
          if (normalized == cat) {
            indicesInCat.append(i);
          }
        }
        if (indicesInCat.isEmpty()) {
          continue;
        }

        auto *headerItem = new QListWidgetItem(categoryTitle(cat));
        headerItem->setFlags(Qt::ItemIsEnabled);
        headerItem->setData(FolderItemTypeRole,
                            static_cast<int>(FolderItemType::CategoryHeader));
        headerItem->setData(FolderTypeRole, static_cast<int>(cat));
        headerItem->setData(kFolderIndexRole, -1);
        m_folderList->addItem(headerItem);

        for (int folderIdx : indicesInCat) {
          const FolderItem &f = m_folders.at(folderIdx);
          const QString label = f.title.trimmed().isEmpty() ? tr("(Sem título)")
                                                            : f.title.trimmed();
          auto *item = new QListWidgetItem(label);
          item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
          item->setData(FolderItemTypeRole,
                        static_cast<int>(FolderItemType::Folder));
          item->setData(FolderTypeRole, static_cast<int>(f.type));
          item->setData(kFolderIndexRole, folderIdx);
          m_folderList->addItem(item);

          if (folderIdx == selectFolderIndex) {
            selectedItem = item;
          }
        }
      }

        if (selectedItem) {
          m_selectedIndex = selectFolderIndex;
          m_folderList->setCurrentItem(selectedItem);
          selectedItem->setSelected(true);
        } else {
          m_selectedIndex = -1;
          m_folderList->setCurrentItem(nullptr);
        }

        m_btnRemoveFolder->setEnabled(m_selectedIndex >= 0);
        m_syncing = prevSyncing;
      }

      QListWidgetItem *CatalogSettingsPage::itemForFolderIndex(int folderIndex)
          const {
        if (folderIndex < 0) {
          return nullptr;
        }
        for (int row = 0; row < m_folderList->count(); ++row) {
          QListWidgetItem *item = m_folderList->item(row);
          if (item && item->data(kFolderIndexRole).toInt() == folderIndex) {
            return item;
          }
        }
        return nullptr;
      }

      void CatalogSettingsPage::syncDetailFromSelectedFolder() {
        const bool prevSyncing = m_syncing;
        m_syncing = true;

        const bool hasSelection =
            m_selectedIndex >= 0 && m_selectedIndex < m_folders.size();
        m_detailPanel->setEnabled(hasSelection);
        m_btnRemoveFolder->setEnabled(hasSelection);

        if (!hasSelection) {
          m_titleEdit->clear();
          m_idEdit->clear();
          m_typeCombo->setCurrentIndex(0);
          m_primaryPathEdit->clear();
          m_mirrorList->clear();
          m_statusLabel->setText(
              tr("Selecione uma pasta à esquerda ou clique em Adicionar."));
          updateMirrorButtonsState();
          m_syncing = prevSyncing;
          return;
        }

        const FolderItem &f = m_folders.at(m_selectedIndex);
        m_titleEdit->setText(f.title);
        m_idEdit->setText(f.id);

        const int typeIdx = m_typeCombo->findData(static_cast<int>(f.type));
        m_typeCombo->setCurrentIndex(typeIdx >= 0 ? typeIdx : 0);

        m_primaryPathEdit->setText(f.path);

        m_mirrorList->clear();
        for (const QString &mirror : f.mirrorPaths) {
          m_mirrorList->addItem(mirror);
        }

        refreshPathStatusLabel(f);
        updateMirrorButtonsState();
        m_syncing = prevSyncing;
      }

      void CatalogSettingsPage::refreshPathStatusLabel(
          const FolderItem &folder) {
        if (!folder.hasAnyPath()) {
          m_statusLabel->setText(tr("Status: nenhum caminho configurado."));
          return;
        }
        const FolderDirectoryResolution res =
            MediaPathResolver::resolveFolderDirectory(folder.path,
                                                      folder.mirrorPaths);
        if (!res.found) {
          m_statusLabel->setText(tr("Status: nenhum caminho acessível no "
                                    "momento (verifique disco/rede)."));
        } else if (res.usedMirror) {
          m_statusLabel->setText(
              tr("Status: usando espelho local (%1).").arg(res.resolvedDir));
        } else {
          m_statusLabel->setText(tr("Status: caminho primário acessível."));
        }
      }

      void CatalogSettingsPage::updateMirrorButtonsState() {
        const int row = m_mirrorList->currentRow();
        const int count = m_mirrorList->count();
        const bool validRow = row >= 0 && row < count;
        m_btnRemoveMirror->setEnabled(validRow);
        m_btnMoveMirrorUp->setEnabled(validRow && row > 0);
        m_btnMoveMirrorDown->setEnabled(validRow && row < count - 1);
      }

      QSet<QString> CatalogSettingsPage::collectExistingIds(int excludeIndex)
          const {
        QSet<QString> ids = m_persistedIds;
        for (int i = 0; i < m_folders.size(); ++i) {
          if (i == excludeIndex) {
            continue;
          }
          const QString id = m_folders.at(i).id.trimmed();
          if (!id.isEmpty()) {
            ids.insert(id);
          }
        }
        return ids;
      }

      void CatalogSettingsPage::markModified() {
        m_modified = true;
        if (!m_syncing) {
          emit changed();
        }
      }

        bool CatalogSettingsPage::eventFilter(QObject * watched,
                                              QEvent * event) {
          if (m_folderList && watched == m_folderList->viewport()) {
            if (event->type() == QEvent::MouseMove) {
              auto *mouseEvent = static_cast<QMouseEvent *>(event);
              const QModelIndex index =
                  m_folderList->indexAt(mouseEvent->pos());
              if (index.isValid() &&
                  index.data(FolderItemTypeRole).toInt() ==
                      static_cast<int>(FolderItemType::Folder)) {
                m_folderList->viewport()->setCursor(Qt::PointingHandCursor);
                return false;
              }
              m_folderList->viewport()->setCursor(Qt::ArrowCursor);
            } else if (event->type() == QEvent::Leave) {
              m_folderList->viewport()->setCursor(Qt::ArrowCursor);
            }
          }
          return QWidget::eventFilter(watched, event);
        }

        void CatalogSettingsPage::onFolderItemChanged(
            QListWidgetItem * current, QListWidgetItem * previous) {
          Q_UNUSED(previous);
          if (m_syncing) {
            return;
          }
          if (!current) {
            if (m_folders.isEmpty()) {
              m_selectedIndex = -1;
              syncDetailFromSelectedFolder();
            }
            return;
          }

          const int folderIdx = current->data(kFolderIndexRole).toInt();
          if (folderIdx < 0 || folderIdx >= m_folders.size()) {
            if (QListWidgetItem *prevFolder =
                    itemForFolderIndex(m_selectedIndex)) {
              m_syncing = true;
              m_folderList->setCurrentItem(prevFolder);
              prevFolder->setSelected(true);
              m_syncing = false;
            }
            return;
          }

          m_selectedIndex = folderIdx;
          syncDetailFromSelectedFolder();
        }

        void CatalogSettingsPage::onAddFolderClicked() {
          FolderItem folder;
          folder.itemType = FolderItemType::Folder;
          folder.title = tr("Nova Pasta");
          folder.type = MediaType::Music;
          folder.id = CatalogRepository::generateUniqueFolderId(
              folder.title, collectExistingIds());

          m_folders.append(folder);
          const int newRow = m_folders.size() - 1;
          rebuildFolderList(newRow);
          syncDetailFromSelectedFolder();
          m_titleEdit->setFocus();
          m_titleEdit->selectAll();
          markModified();
        }

        void CatalogSettingsPage::onRemoveFolderClicked() {
          if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
            return;
          }
          m_folders.removeAt(m_selectedIndex);
          const int nextRow = m_folders.isEmpty()
                                  ? -1
                                  : qMin(m_selectedIndex, m_folders.size() - 1);
          rebuildFolderList(nextRow);
          syncDetailFromSelectedFolder();
          markModified();
        }

        void CatalogSettingsPage::onTitleEdited(const QString &text) {
          if (m_syncing || m_selectedIndex < 0 ||
              m_selectedIndex >= m_folders.size()) {
            return;
          }
          FolderItem &f = m_folders[m_selectedIndex];
          f.title = text;

          // Keep ID stable for already-persisted folders; auto-slug for
          // brand-new ones
          if (!m_persistedIds.contains(f.id)) {
            f.id = CatalogRepository::generateUniqueFolderId(
                f.title, collectExistingIds(m_selectedIndex));
            m_idEdit->setText(f.id);
          }

            if (QListWidgetItem *item = itemForFolderIndex(m_selectedIndex)) {
              item->setText(f.title.trimmed().isEmpty() ? tr("(Sem título)")
                                                        : f.title.trimmed());
            }
            markModified();
          }

          void CatalogSettingsPage::onTypeChanged(int index) {
            if (m_syncing || m_selectedIndex < 0 ||
                m_selectedIndex >= m_folders.size() || index < 0) {
              return;
            }
            FolderItem &f = m_folders[m_selectedIndex];
            f.type =
                static_cast<MediaType>(m_typeCombo->itemData(index).toInt());
            rebuildFolderList(m_selectedIndex);
            markModified();
          }

          void CatalogSettingsPage::onPrimaryPathEdited(const QString &text) {
            if (m_syncing || m_selectedIndex < 0 ||
                m_selectedIndex >= m_folders.size()) {
              return;
            }
            FolderItem &f = m_folders[m_selectedIndex];
            f.path = MediaPathResolver::normalizePath(text);
            refreshPathStatusLabel(f);
            markModified();
          }

          void CatalogSettingsPage::onBrowsePrimaryPathClicked() {
            if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
              return;
            }
            const QString startDir = m_folders.at(m_selectedIndex).path;
            const QString chosen = QFileDialog::getExistingDirectory(
                this, tr("Selecionar pasta primária do catálogo"), startDir);
            if (chosen.isEmpty()) {
              return;
            }
            const QString norm = MediaPathResolver::normalizePath(chosen);
            m_primaryPathEdit->setText(norm);
            m_folders[m_selectedIndex].path = norm;
            refreshPathStatusLabel(m_folders.at(m_selectedIndex));
            markModified();
          }

          void CatalogSettingsPage::onAddMirrorClicked() {
            if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
              return;
            }
            const QString chosen = QFileDialog::getExistingDirectory(
                this, tr("Selecionar caminho espelho local"),
                m_folders.at(m_selectedIndex).path);
            addMirrorPath(chosen);
          }

          void CatalogSettingsPage::addMirrorPath(const QString &path) {
            if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
              return;
            }
            if (path.isEmpty()) {
              return;
            }

            FolderItem &f = m_folders[m_selectedIndex];
            const QString norm = MediaPathResolver::normalizePath(path);
            if (norm.isEmpty() || MediaPathResolver::pathsEqual(norm, f.path)) {
              return;
            }
            for (const QString &existing : std::as_const(f.mirrorPaths)) {
              if (MediaPathResolver::pathsEqual(existing, norm)) {
                return;
              }
            }

            f.mirrorPaths.append(norm);
            m_mirrorList->addItem(norm);
            m_mirrorList->setCurrentRow(m_mirrorList->count() - 1);
            refreshPathStatusLabel(f);
            updateMirrorButtonsState();
            markModified();
          }

          void CatalogSettingsPage::onRemoveMirrorClicked() {
            if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
              return;
            }
            const int row = m_mirrorList->currentRow();
            FolderItem &f = m_folders[m_selectedIndex];
            if (row < 0 || row >= f.mirrorPaths.size()) {
              return;
            }
            f.mirrorPaths.removeAt(row);
            delete m_mirrorList->takeItem(row);
            refreshPathStatusLabel(f);
            updateMirrorButtonsState();
            markModified();
          }

          void CatalogSettingsPage::onMoveMirrorUpClicked() {
            if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
              return;
            }
            const int row = m_mirrorList->currentRow();
            FolderItem &f = m_folders[m_selectedIndex];
            if (row <= 0 || row >= f.mirrorPaths.size()) {
              return;
            }
            f.mirrorPaths.swapItemsAt(row, row - 1);
            QListWidgetItem *item = m_mirrorList->takeItem(row);
            m_mirrorList->insertItem(row - 1, item);
            m_mirrorList->setCurrentRow(row - 1);
            refreshPathStatusLabel(f);
            updateMirrorButtonsState();
            markModified();
          }

          void CatalogSettingsPage::onMoveMirrorDownClicked() {
            if (m_selectedIndex < 0 || m_selectedIndex >= m_folders.size()) {
              return;
            }
            const int row = m_mirrorList->currentRow();
            FolderItem &f = m_folders[m_selectedIndex];
            if (row < 0 || row >= f.mirrorPaths.size() - 1) {
              return;
            }
            f.mirrorPaths.swapItemsAt(row, row + 1);
            QListWidgetItem *item = m_mirrorList->takeItem(row);
            m_mirrorList->insertItem(row + 1, item);
            m_mirrorList->setCurrentRow(row + 1);
            refreshPathStatusLabel(f);
            updateMirrorButtonsState();
            markModified();
          }

          void CatalogSettingsPage::onMirrorSelectionChanged() {
            updateMirrorButtonsState();
          }
