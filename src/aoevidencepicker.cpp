#include "aoevidencepicker.h"

#include "aoapplication.h"
#include "evidenceimageutils.h"
#include "file_functions.h"
#include "mount_manager.h"
#include "webcache.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QSizePolicy>
#include <QVBoxLayout>

#include <algorithm>

AOEvidencePicker::AOEvidencePicker(AOApplication *p_ao_app, QWidget *parent)
    : QDialog(parent), ao_app(p_ao_app)
{
  setWindowTitle(tr("Choose evidence image"));
  resize(760, 560);

  auto *layout = new QVBoxLayout(this);
  m_search = new QLineEdit(this);
  m_search->setObjectName(QStringLiteral("evidenceImageSearch"));
  m_search->setPlaceholderText(tr("Search all evidence images..."));
  m_search->setToolTip(tr("Filter every page by filename"));
  m_search->setClearButtonEnabled(true);
  m_search->setMinimumHeight(32);
  m_search->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  // Courtroom's theme stylesheet is inherited by this child dialog. Keep the
  // search input visible instead of letting its transparent QLineEdit rule win.
  m_search->setStyleSheet(QStringLiteral(
      "QLineEdit { background-color: #ffffff; color: #000000; "
      "border: 1px solid #808080; padding: 4px; }"));
  layout->addWidget(m_search);

  m_list = new QListWidget(this);
  m_list->setViewMode(QListWidget::IconMode);
  m_list->setMovement(QListView::Static);
  m_list->setResizeMode(QListView::Adjust);
  m_list->setSpacing(8);
  m_list->setIconSize(QSize(96, 96));
  m_list->setGridSize(QSize(128, 136));
  m_list->setSelectionMode(QAbstractItemView::SingleSelection);
  m_list->setUniformItemSizes(true);
  m_list->setWordWrap(true);
  m_list->setTextElideMode(Qt::ElideMiddle);
  layout->addWidget(m_list, 1);

  m_status = new QLabel(this);
  m_status->setWordWrap(true);
  layout->addWidget(m_status);

  auto *pageLayout = new QHBoxLayout;
  m_previous = new QPushButton(tr("Previous"), this);
  m_page_label = new QLabel(this);
  m_page_label->setAlignment(Qt::AlignCenter);
  m_next = new QPushButton(tr("Next"), this);
  m_retry = new QPushButton(tr("Retry remote"), this);
  m_retry->hide();
  pageLayout->addWidget(m_previous);
  pageLayout->addWidget(m_page_label, 1);
  pageLayout->addWidget(m_next);
  pageLayout->addWidget(m_retry);
  layout->addLayout(pageLayout);

  auto *bottomLayout = new QHBoxLayout;
  m_browse = new QPushButton(tr("Browse local..."), this);
  m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok |
                                   QDialogButtonBox::Cancel, this);
  bottomLayout->addWidget(m_browse);
  bottomLayout->addStretch(1);
  bottomLayout->addWidget(m_buttons);
  layout->addLayout(bottomLayout);

  connect(m_search, &QLineEdit::textChanged, this, &AOEvidencePicker::filterFiles);
  connect(m_list, &QListWidget::itemSelectionChanged,
          this, &AOEvidencePicker::updateOkButton);
  connect(m_list, &QListWidget::itemDoubleClicked, this,
          [this](QListWidgetItem *item) {
            if (item != nullptr)
            {
              m_list->setCurrentItem(item);
              acceptSelection();
            }
          });
  connect(m_previous, &QPushButton::clicked, this, [this] {
    --m_page;
    rebuildPage();
  });
  connect(m_next, &QPushButton::clicked, this, [this] {
    ++m_page;
    rebuildPage();
  });
  connect(m_retry, &QPushButton::clicked, this, [this] {
    m_directory_failed = false;
    requestRemoteDirectory();
  });
  connect(m_browse, &QPushButton::clicked, this, &AOEvidencePicker::browseLocal);
  connect(m_buttons, &QDialogButtonBox::accepted,
          this, &AOEvidencePicker::acceptSelection);
  connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  connect(ao_app->webcache(), &WebCache::directoryDownloaded,
          this, &AOEvidencePicker::onDirectoryDownloaded);
  connect(ao_app->webcache(), &WebCache::directoryDownloadFailed,
          this, &AOEvidencePicker::onDirectoryFailed);
  connect(ao_app->webcache(), &WebCache::fileDownloaded,
          this, &AOEvidencePicker::onFileDownloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed,
          this, &AOEvidencePicker::onFileFailed);
  connect(ao_app->webcache(), &WebCache::extensionsLoaded,
          this, &AOEvidencePicker::onExtensionsChanged);
  connect(ao_app->webcache(), &WebCache::extensionsFailed,
          this, &AOEvidencePicker::onExtensionsChanged);
  updateOkButton();
}

void AOEvidencePicker::showEvent(QShowEvent *event)
{
  QDialog::showEvent(event);
  m_search->setFocus(Qt::OtherFocusReason);
  pumpThumbnailQueue();
}

void AOEvidencePicker::hideEvent(QHideEvent *event)
{
  m_thumbnail_queue.clear();
  m_queued_thumbnails.clear();
  m_visible_files.clear();
  QDialog::hideEvent(event);
}

int AOEvidencePicker::choose()
{
  m_selected_image.clear();
  prepare();
  return QDialog::exec();
}

void AOEvidencePicker::prepare()
{
  reloadLocalFiles();
  const bool remote_active = ao_app->webcache()->remoteAssetsActive();
  if (!remote_active)
  {
    resetRemoteDirectory();
  }

  rebuildFileList();
  if (remote_active && !m_directory_loaded && !m_directory_requested &&
      !m_directory_failed)
  {
    requestRemoteDirectory();
  }
  updateStatus();
}

void AOEvidencePicker::resetRemoteDirectory()
{
  m_remote_files.clear();
  m_directory_requested = false;
  m_directory_loaded = false;
  m_directory_failed = false;
  m_thumbnail_queue.clear();
  m_queued_thumbnails.clear();
  m_visible_files.clear();
  m_failed_thumbnails.clear();
  m_active_thumbnails.clear();
}

void AOEvidencePicker::reloadLocalFiles()
{
  m_local_files.clear();
  QStringList bases = ao_app->mounts()->resolvedMountPaths();
  bases.prepend(get_base_path());
  std::reverse(bases.begin(), bases.end());

  QSet<QString> seen;
  for (const QString &base : bases)
  {
    const QDir directory(QDir(base).absoluteFilePath(QStringLiteral("evidence")));
    const QStringList entries = directory.entryList(QDir::Files, QDir::Name);
    for (const QString &filename : entries)
    {
      const QString key = filename.toLower();
      if (!EvidenceImageUtils::isImageFile(filename) || seen.contains(key))
      {
        continue;
      }
      seen.insert(key);
      m_local_files.append(filename);
    }
  }
}

void AOEvidencePicker::rebuildFileList()
{
  const QStringList remote_files =
      ao_app->webcache()->remoteAssetsActive() ? m_remote_files : QStringList{};
  m_files = EvidenceImageUtils::mergeFiles(m_local_files, remote_files);
  filterFiles();
}

void AOEvidencePicker::filterFiles()
{
  m_filtered_files = EvidenceImageUtils::filterByName(m_files, m_search->text());
  m_page = 0;
  rebuildPage();
}


void AOEvidencePicker::requestRemoteDirectory()
{
  if (!ao_app->webcache()->remoteAssetsActive() || m_directory_requested)
  {
    return;
  }
  m_directory_requested = true;
  m_directory_failed = false;
  updateStatus();
  // Evidence directories are large; custom shout directories retain the default cap.
  if (!ao_app->webcache()->requestDirectory(QStringLiteral("evidence"), 0))
  {
    m_directory_requested = false;
    m_directory_failed = true;
    updateStatus();
  }
}

void AOEvidencePicker::onDirectoryDownloaded(const QString &relativePath,
                                              const QStringList &files)
{
  if (QDir::cleanPath(relativePath).toLower() != QStringLiteral("evidence"))
  {
    return;
  }

  m_remote_files.clear();
  for (const QString &filename : files)
  {
    if (EvidenceImageUtils::isImageFile(filename))
    {
      m_remote_files.append(filename);
    }
  }
  m_directory_requested = false;
  m_directory_loaded = true;
  m_directory_failed = false;
  if (isVisible())
  {
    rebuildFileList();
  }
  updateStatus();
}

void AOEvidencePicker::onDirectoryFailed(const QString &relativePath)
{
  if (QDir::cleanPath(relativePath).toLower() != QStringLiteral("evidence"))
  {
    return;
  }
  m_directory_requested = false;
  m_directory_loaded = false;
  m_directory_failed = true;
  m_remote_files.clear();
  if (isVisible())
  {
    rebuildFileList();
  }
  updateStatus();
}

void AOEvidencePicker::onExtensionsChanged()
{
  resetRemoteDirectory();
  if (isVisible())
  {
    prepare();
  }
  updateStatus();
}

void AOEvidencePicker::updateStatus()
{
  const bool remote_active = ao_app->webcache()->remoteAssetsActive();
  if (!remote_active)
  {
    m_status->setText(tr("Local evidence only."));
  }
  else if (m_directory_requested)
  {
    m_status->setText(tr("Loading remote evidence..."));
  }
  else if (m_directory_failed)
  {
    m_status->setText(tr("Remote evidence is unavailable; showing local files."));
  }
  else if (!m_directory_loaded)
  {
    m_status->setText(tr("Showing local evidence."));
  }
  else
  {
    m_status->setText(tr("%1 evidence images available.").arg(m_files.size()));
  }
  m_retry->setVisible(remote_active && m_directory_failed);
}


void AOEvidencePicker::rebuildPage()
{
  m_list->clear();
  m_thumbnail_queue.clear();
  m_queued_thumbnails.clear();
  m_visible_files.clear();

  const int total = m_filtered_files.size();
  const int page_count = (std::max)(1, (total + pageSize - 1) / pageSize);
  m_page = std::clamp(m_page, 0, page_count - 1);
  const int start = m_page * pageSize;
  const int end = (std::min)(start + pageSize, total);

  for (int i = start; i < end; ++i)
  {
    const QString &filename = m_filtered_files.at(i);
    auto *item = new QListWidgetItem(filename);
    item->setData(Qt::UserRole, filename);
    item->setToolTip(filename);
    item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_list->addItem(item);

    const QString key = relativePath(filename);
    m_visible_files.insert(key);
    const QString image_path =
        ao_app->get_real_path(ao_app->get_evidence_path(filename));

    if (!image_path.isEmpty())
    {
      setThumbnail(filename, image_path);
    }
    else if (ao_app->webcache()->remoteAssetsActive())
    {
      enqueueThumbnail(filename);
    }
    else
    {
      markUnavailable(filename);
    }
  }

  if (total == 0)
  {
    auto *item = new QListWidgetItem(tr("No evidence images found"));
    item->setFlags(Qt::NoItemFlags);
    m_list->addItem(item);
  }
  updatePageControls();
  updateOkButton();
  pumpThumbnailQueue();
}

void AOEvidencePicker::enqueueThumbnail(const QString &filename)
{
  const QString key = relativePath(filename);
  if (m_failed_thumbnails.contains(key))
  {
    markUnavailable(filename);
    return;
  }
  if (m_active_thumbnails.contains(key) || m_queued_thumbnails.contains(key))
  {
    return;
  }
  m_queued_thumbnails.insert(key);
  m_thumbnail_queue.append(filename);
}

void AOEvidencePicker::pumpThumbnailQueue()
{
  if (!isVisible())
  {
    return;
  }
  while (!m_thumbnail_queue.isEmpty() &&
         m_active_thumbnails.size() < maxActiveThumbnails)
  {
    const QString filename = m_thumbnail_queue.takeFirst();
    const QString key = relativePath(filename);
    m_queued_thumbnails.remove(key);
    if (!m_visible_files.contains(key) || m_failed_thumbnails.contains(key))
    {
      continue;
    }

    QString pending_path;
    const QString image_path =
        ao_app->get_evidence_image_path(filename, &pending_path);
    if (!image_path.isEmpty())
    {
      setThumbnail(filename, image_path);
      continue;
    }
    if (!pending_path.isEmpty())
    {
      m_active_thumbnails.insert(pending_path, filename);
      continue;
    }

    m_failed_thumbnails.insert(key);
    markUnavailable(filename);
  }
}

void AOEvidencePicker::updatePageControls()
{
  const int total = m_filtered_files.size();
  const int page_count = (std::max)(1, (total + pageSize - 1) / pageSize);
  m_previous->setEnabled(m_page > 0);
  m_next->setEnabled(m_page + 1 < page_count);
  m_page_label->setText(tr("Page %1 / %2  •  %3 images")
                            .arg(m_page + 1)
                            .arg(page_count)
                            .arg(total));
}


void AOEvidencePicker::onFileDownloaded(const QString &relativePath)
{
  const auto it = m_active_thumbnails.find(relativePath);
  if (it == m_active_thumbnails.end())
  {
    return;
  }
  const QString filename = it.value();
  m_active_thumbnails.erase(it);

  if (m_visible_files.contains(relativePath))
  {
    const QString image_path = ao_app->get_real_path(VPath(relativePath));
    if (!image_path.isEmpty())
    {
      setThumbnail(filename, image_path);
    }
    else
    {
      markUnavailable(filename);
    }
  }
  pumpThumbnailQueue();
}

void AOEvidencePicker::onFileFailed(const QString &relativePath)
{
  const auto it = m_active_thumbnails.find(relativePath);
  if (it == m_active_thumbnails.end())
  {
    return;
  }
  const QString filename = it.value();
  m_active_thumbnails.erase(it);
  m_failed_thumbnails.insert(relativePath);
  if (m_visible_files.contains(relativePath))
  {
    markUnavailable(filename);
  }
  pumpThumbnailQueue();
}

void AOEvidencePicker::setThumbnail(const QString &filename, const QString &path)
{
  QImageReader reader(path);
  reader.setAutoTransform(true);
  const QSize source_size = reader.size();
  const QSize target_size = m_list->iconSize();
  if (source_size.isValid() &&
      (source_size.width() > target_size.width() ||
       source_size.height() > target_size.height()))
  {
    reader.setScaledSize(source_size.scaled(target_size, Qt::KeepAspectRatio));
  }

  const QImage image = reader.read();
  if (image.isNull())
  {
    m_failed_thumbnails.insert(relativePath(filename));
    markUnavailable(filename);
    return;
  }
  QPixmap pixmap = QPixmap::fromImage(image);
  if (pixmap.width() > target_size.width() ||
      pixmap.height() > target_size.height())
  {
    pixmap = pixmap.scaled(target_size, Qt::KeepAspectRatio,
                           Qt::SmoothTransformation);
  }

  for (int i = 0; i < m_list->count(); ++i)
  {
    QListWidgetItem *item = m_list->item(i);
    if (item->data(Qt::UserRole).toString() == filename)
    {
      item->setIcon(QIcon(pixmap));
      item->setText(filename);
      item->setData(Qt::UserRole + 1, true);
    }
  }
}

void AOEvidencePicker::markUnavailable(const QString &filename)
{
  for (int i = 0; i < m_list->count(); ++i)
  {
    QListWidgetItem *item = m_list->item(i);
    if (item->data(Qt::UserRole).toString() == filename)
    {
      item->setIcon(QIcon());
      item->setText(filename + "\n" + tr("Unavailable"));
      item->setData(Qt::UserRole + 1, false);
    }
  }
}

QString AOEvidencePicker::relativePath(const QString &filename) const
{
  return QDir::cleanPath(ao_app->get_evidence_path(filename).toQString())
      .toLower();
}


void AOEvidencePicker::browseLocal()
{
  QFileDialog dialog(this);
  dialog.setFileMode(QFileDialog::ExistingFile);
  dialog.setNameFilter(tr("Images (*.png *.webp *.gif *.jpg *.jpeg *.apng *.bmp)"));
  dialog.setViewMode(QFileDialog::List);
  dialog.setDirectory(QDir(get_base_path()).absoluteFilePath(QStringLiteral("evidence")));
  if (dialog.exec() != QDialog::Accepted)
  {
    return;
  }

  const QStringList filenames = dialog.selectedFiles();
  if (filenames.size() != 1)
  {
    return;
  }

  const QString selected_path = QDir::cleanPath(filenames.first());
  QStringList bases = ao_app->mounts()->resolvedMountPaths();
  bases.prepend(get_base_path());
  for (const QString &base : bases)
  {
    const QDir evidence_directory(
        QDir(base).absoluteFilePath(QStringLiteral("evidence")));
    const QString relative = evidence_directory.relativeFilePath(selected_path);
    if (relative.isEmpty() || relative == QStringLiteral("..") ||
        relative.startsWith(QStringLiteral("../")) ||
        QDir::isAbsolutePath(relative))
    {
      continue;
    }
    m_selected_image = relative;
    accept();
    return;
  }

  QMessageBox::warning(this, tr("Choose evidence image"),
                       tr("Choose an image inside a base or mounted evidence folder."));
}

void AOEvidencePicker::acceptSelection()
{
  const QListWidgetItem *item = m_list->currentItem();
  if (item == nullptr)
  {
    return;
  }
  const QString filename = item->data(Qt::UserRole).toString();
  if (filename.isEmpty())
  {
    return;
  }
  m_selected_image = filename;
  accept();
}

void AOEvidencePicker::updateOkButton()
{
  QPushButton *ok = m_buttons->button(QDialogButtonBox::Ok);
  if (ok == nullptr)
  {
    return;
  }
  const QListWidgetItem *item = m_list->currentItem();
  ok->setEnabled(item != nullptr &&
                 !item->data(Qt::UserRole).toString().isEmpty());
}
