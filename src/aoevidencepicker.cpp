#include "aoevidencepicker.h"

#include "aoapplication.h"
#include "evidenceimageutils.h"
#include "file_functions.h"
#include "mount_manager.h"
#include "webcache.h"

#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QShowEvent>
#include <QSizePolicy>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <utility>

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
  layout->addWidget(m_search);

  auto *sourceLayout = new QHBoxLayout;
  m_local_filter = new QCheckBox(tr("Local"), this);
  m_local_filter->setChecked(true);
  m_local_filter->setToolTip(tr("Show images from base and mounted folders"));
  m_web_filter = new QCheckBox(tr("Web"), this);
  m_web_filter->setChecked(true);
  m_web_filter->setToolTip(tr("Show images from the ASS asset host"));
  sourceLayout->addWidget(m_local_filter);
  sourceLayout->addWidget(m_web_filter);
  sourceLayout->addStretch(1);
  layout->addLayout(sourceLayout);

  m_list = new QListWidget(this);
  m_list->setViewMode(QListWidget::IconMode);
  m_list->setMovement(QListView::Static);
  m_list->setResizeMode(QListView::Fixed);
  m_list->setSpacing(8);
  m_list->setIconSize(QSize(96, 96));
  m_list->setGridSize(QSize(128, 136));
  m_list->setSelectionMode(QAbstractItemView::SingleSelection);
  m_list->setUniformItemSizes(true);
  m_list->setWordWrap(false);
  m_list->setTextElideMode(Qt::ElideMiddle);
  m_list->setContextMenuPolicy(Qt::CustomContextMenu);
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
  connect(m_local_filter, &QCheckBox::toggled,
          this, &AOEvidencePicker::rebuildFileList);
  connect(m_web_filter, &QCheckBox::toggled,
          this, &AOEvidencePicker::rebuildFileList);
  connect(m_list, &QListWidget::customContextMenuRequested,
          this, &AOEvidencePicker::showEvidenceContextMenu);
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

  connect(ao_app->webcache(), &WebCache::directoryListingDownloaded,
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
  // Apply this after Courtroom's theme setup and on every open so the inherited
  // transparent QLineEdit rule cannot hide the search input.
  m_search->setStyleSheet(QStringLiteral(
      "QLineEdit { background-color: #ffffff; color: #000000; "
      "border: 1px solid #808080; padding: 4px; }"));
  QPalette searchPalette = m_search->palette();
  searchPalette.setColor(QPalette::PlaceholderText, QColor(80, 80, 80));
  m_search->setPalette(searchPalette);
  m_list->setStyleSheet(QStringLiteral(
      "QListWidget { background-color: #202020; color: #ffffff; "
      "border: 1px solid #808080; }"
      "QListWidget::item { color: #ffffff; }"
      "QListWidget::item:selected { background-color: #505050; color: #ffffff; }"));
  const QString labelColor = palette().color(QPalette::WindowText).name();
  m_status->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(labelColor));
  m_page_label->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(labelColor));
  m_local_filter->setStyleSheet(QStringLiteral("QCheckBox { color: %1; }").arg(labelColor));
  m_web_filter->setStyleSheet(QStringLiteral("QCheckBox { color: %1; }").arg(labelColor));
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
  m_list->clear();
  m_filtered_files.clear();
  m_page = 0;
  m_page_label->setText(tr("Loading evidence..."));
  m_status->setText(tr("Loading evidence..."));
  updateOkButton();
  // Let the dialog paint before starting filesystem and image work.
  QTimer::singleShot(0, this, [this]() {
    if (isVisible())
    {
      prepare();
    }
  });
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
  ++m_thumbnail_generation;
  m_retired_decode_jobs += static_cast<int>(m_decode_watchers.size());
  m_decode_watchers.clear();
  m_remote_files.clear();
  m_directory_requested = false;
  m_directory_loaded = false;
  m_directory_failed = false;
  m_directory_queue.clear();
  m_directory_seen.clear();
  m_active_directory.clear();
  m_directory_requests = 0;
  m_thumbnail_queue.clear();
  m_queued_thumbnails.clear();
  m_visible_files.clear();
  m_failed_thumbnails.clear();
  m_active_thumbnails.clear();
}

void AOEvidencePicker::reloadLocalFiles()
{
  // QtConcurrent::run cannot be canceled; share the active scan instead of
  // starting duplicate filesystem walks when the dialog is reopened.
  if (m_local_watcher != nullptr)
  {
    return;
  }
  const quint64 generation = ++m_local_generation;
  QStringList bases = ao_app->mounts()->resolvedMountPaths();
  bases.prepend(get_base_path());
  std::reverse(bases.begin(), bases.end());

  auto *watcher = new QFutureWatcher<QStringList>(this);
  m_local_watcher = watcher;
  connect(watcher, &QFutureWatcher<QStringList>::finished, this,
          [this, watcher, generation]() {
            if (watcher != m_local_watcher || generation != m_local_generation)
            {
              return;
            }
            const QStringList files = watcher->result();
            m_local_watcher = nullptr;
            watcher->deleteLater();
            m_local_files = files;
            m_local_file_keys.clear();
            for (const QString &filename : std::as_const(m_local_files))
            {
              m_local_file_keys.insert(filename.toLower());
            }
            if (isVisible())
            {
              rebuildFileList();
            }
          });

  watcher->setFuture(QtConcurrent::run([bases]() -> QStringList {
    QStringList result;
    QSet<QString> seen;
    for (const QString &base : bases)
    {
      const QDir directory(QDir(base).absoluteFilePath(QStringLiteral("evidence")));
      QStringList baseFiles;
      QDirIterator iterator(directory.absolutePath(),
                            QDir::Files | QDir::Readable,
                            QDirIterator::Subdirectories);
      while (iterator.hasNext())
      {
        const QString absolutePath = iterator.next();
        QString relativePath = directory.relativeFilePath(absolutePath);
        relativePath.replace('\\', '/');
        if (EvidenceImageUtils::isImageFile(relativePath))
        {
          baseFiles.append(relativePath);
        }
      }
      std::sort(baseFiles.begin(), baseFiles.end(),
                [](const QString &left, const QString &right) {
                  const int comparison = left.compare(right, Qt::CaseInsensitive);
                  return comparison == 0 ? left < right : comparison < 0;
                });
      for (const QString &relativePath : std::as_const(baseFiles))
      {
        const QString key = relativePath.toLower();
        if (seen.contains(key))
        {
          continue;
        }
        seen.insert(key);
        result.append(relativePath);
      }
    }
    return result;
  }));
}

void AOEvidencePicker::rebuildFileList()
{
  const QStringList localFiles =
      m_local_filter->isChecked() ? m_local_files : QStringList{};
  const QStringList remoteFiles =
      m_web_filter->isChecked() && ao_app->webcache()->remoteAssetsActive()
          ? m_remote_files
          : QStringList{};
  m_files = EvidenceImageUtils::mergeFiles(localFiles, remoteFiles);
  filterFiles();
}

void AOEvidencePicker::filterFiles()
{
  m_filtered_files = EvidenceImageUtils::filterByName(m_files, m_search->text());
  m_page = 0;
  rebuildPage();
  updateStatus();
}


void AOEvidencePicker::requestRemoteDirectory()
{
  if (!ao_app->webcache()->remoteAssetsActive() || m_directory_requested)
  {
    return;
  }
  m_remote_files.clear();
  m_directory_queue.clear();
  m_directory_seen.clear();
  m_active_directory.clear();
  m_directory_requests = 0;
  m_directory_loaded = false;
  m_directory_failed = false;
  m_directory_requested = true;
  queueDirectory(QStringLiteral("evidence"));
  pumpDirectoryQueue();
  updateStatus();
}

void AOEvidencePicker::queueDirectory(const QString &path)
{
  const QString key = QDir::cleanPath(path).toLower();
  if (key.isEmpty() || m_directory_seen.contains(key))
  {
    return;
  }
  m_directory_seen.insert(key);
  m_directory_queue.append(key);
}

void AOEvidencePicker::pumpDirectoryQueue()
{
  if (!m_directory_requested || !m_active_directory.isEmpty())
  {
    return;
  }
  if (m_directory_queue.isEmpty())
  {
    finishDirectoryIfReady();
    return;
  }
  if (m_directory_requests >= maxDirectoryRequests)
  {
    qWarning() << "Evidence directory request limit reached";
    m_directory_queue.clear();
    finishDirectoryIfReady();
    return;
  }

  const QString path = m_directory_queue.takeFirst();
  m_active_directory = path;
  ++m_directory_requests;
  if (!ao_app->webcache()->requestDirectory(path, 0))
  {
    onDirectoryFailed(path);
  }
}

void AOEvidencePicker::finishDirectoryIfReady()
{
  if (!m_directory_requested || !m_active_directory.isEmpty()
      || !m_directory_queue.isEmpty())
  {
    return;
  }
  m_directory_requested = false;
  m_directory_loaded = !m_directory_failed;
  if (isVisible())
  {
    rebuildFileList();
  }
  updateStatus();
}

void AOEvidencePicker::onDirectoryDownloaded(const QString &relativePath,
                                              const QStringList &files,
                                              const QStringList &folders)
{
  const QString key = QDir::cleanPath(relativePath).toLower();
  if (key != m_active_directory || !EvidenceImageUtils::isEvidenceListing(key))
  {
    return;
  }
  m_active_directory.clear();

  const QString subdirectory = EvidenceImageUtils::evidenceSubdirectory(key);
  for (const QString &filename : files)
  {
    if (EvidenceImageUtils::isImageFile(filename))
    {
      m_remote_files.append(
          EvidenceImageUtils::qualifiedName(subdirectory, filename));
    }
  }
  for (const QString &folder : folders)
  {
    const QString child = EvidenceImageUtils::qualifiedName(key, folder);
    if (child.count('/') <= maxDirectoryDepth)
    {
      queueDirectory(child);
    }
  }
  pumpDirectoryQueue();
}

void AOEvidencePicker::onDirectoryFailed(const QString &relativePath)
{
  const QString key = QDir::cleanPath(relativePath).toLower();
  if (key != m_active_directory)
  {
    return;
  }
  m_active_directory.clear();
  if (key.compare(QStringLiteral("evidence"), Qt::CaseInsensitive) == 0)
  {
    m_directory_failed = true;
    m_remote_files.clear();
    m_directory_queue.clear();
  }
  else
  {
    qWarning() << "Evidence subdirectory failed:" << key;
  }
  pumpDirectoryQueue();
}

void AOEvidencePicker::onExtensionsChanged()
{
  m_thumbnail_cache.clear();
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
  m_web_filter->setEnabled(remote_active);
  if (!m_local_filter->isChecked() && !m_web_filter->isChecked())
  {
    m_status->setText(tr("Select Local or Web to show evidence images."));
  }
  else if (!remote_active)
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
    m_status->setText(tr("%1 of %2 evidence images shown.")
                   .arg(m_filtered_files.size())
                   .arg(m_files.size()));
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
    item->setSizeHint(QSize(128, 136));
    item->setData(Qt::UserRole, filename);
    item->setToolTip(filename +
                     (m_local_filter->isChecked() && m_local_file_keys.contains(filename.toLower())
                          ? tr("\nLocal file")
                          : tr("\nWeb file")));
    item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_list->addItem(item);

    const QString key = relativePath(filename);
    m_visible_files.insert(key);
    const auto cached = m_thumbnail_cache.constFind(key);
    if (cached != m_thumbnail_cache.constEnd())
    {
      applyThumbnail(filename, cached.value());
      continue;
    }

    const QString image_path =
        ao_app->get_real_path(ao_app->get_evidence_path(filename));
    if (!image_path.isEmpty() || ao_app->webcache()->remoteAssetsActive())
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
  m_list->scrollToTop();
  m_list->viewport()->update();
  updatePageControls();
  updateOkButton();
  pumpThumbnailQueue();
}

void AOEvidencePicker::enqueueThumbnail(const QString &filename)
{
  const QString key = relativePath(filename);
  const auto cached = m_thumbnail_cache.constFind(key);
  if (cached != m_thumbnail_cache.constEnd())
  {
    applyThumbnail(filename, cached.value());
    return;
  }
  if (m_failed_thumbnails.contains(key))
  {
    markUnavailable(filename);
    return;
  }
  if (m_active_thumbnails.contains(key) || m_decode_watchers.contains(key)
      || m_queued_thumbnails.contains(key))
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
         activeThumbnailJobs() < maxActiveThumbnails)
  {
    const QString filename = m_thumbnail_queue.takeFirst();
    const QString key = relativePath(filename);
    m_queued_thumbnails.remove(key);
    if (!m_visible_files.contains(key) || m_failed_thumbnails.contains(key))
    {
      continue;
    }
    const auto cached = m_thumbnail_cache.constFind(key);
    if (cached != m_thumbnail_cache.constEnd())
    {
      applyThumbnail(filename, cached.value());
      continue;
    }

    QString pending_path;
    const QString image_path =
        ao_app->get_evidence_image_path(filename, &pending_path);
    if (!image_path.isEmpty())
    {
      startThumbnailDecode(filename, image_path);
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

  const QString image_path = ao_app->get_real_path(VPath(relativePath));
  if (!image_path.isEmpty())
  {
    // Cache the icon even when its original page is no longer visible.
    startThumbnailDecode(filename, image_path);
  }
  else if (m_visible_files.contains(relativePath))
  {
    markUnavailable(filename);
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
  m_thumbnail_cache.remove(relativePath);
  if (m_visible_files.contains(relativePath))
  {
    markUnavailable(filename);
  }
  pumpThumbnailQueue();
}

int AOEvidencePicker::activeThumbnailJobs() const
{
  return static_cast<int>(m_active_thumbnails.size() + m_decode_watchers.size())
      + m_retired_decode_jobs;
}

void AOEvidencePicker::startThumbnailDecode(const QString &filename,
                                             const QString &path)
{
  const QString key = relativePath(filename);
  const auto cached = m_thumbnail_cache.constFind(key);
  if (cached != m_thumbnail_cache.constEnd())
  {
    applyThumbnail(filename, cached.value());
    return;
  }
  if (path.isEmpty() || m_failed_thumbnails.contains(key))
  {
    if (path.isEmpty())
    {
      m_failed_thumbnails.insert(key);
    }
    markUnavailable(filename);
    return;
  }
  if (m_decode_watchers.contains(key))
  {
    return;
  }
  if (activeThumbnailJobs() >= maxActiveThumbnails)
  {
    enqueueThumbnail(filename);
    return;
  }

  const QSize targetSize = m_list->iconSize();
  const quint64 generation = m_thumbnail_generation;
  auto *watcher = new QFutureWatcher<QImage>(this);
  m_decode_watchers.insert(key, watcher);
  connect(watcher, &QFutureWatcher<QImage>::finished, this,
          [this, watcher, filename, key, generation]() {
            const auto it = m_decode_watchers.find(key);
            if (it != m_decode_watchers.end() && it.value() == watcher)
            {
              m_decode_watchers.erase(it);
            }
            if (generation != m_thumbnail_generation)
            {
              m_retired_decode_jobs = (std::max)(0, m_retired_decode_jobs - 1);
              watcher->deleteLater();
              pumpThumbnailQueue();
              return;
            }
            const QImage image = watcher->result();
            watcher->deleteLater();
            completeThumbnail(filename, image);
          });

  watcher->setFuture(QtConcurrent::run([path, targetSize]() -> QImage {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize sourceSize = reader.size();
    if (targetSize.isValid() && sourceSize.isValid()
        && (sourceSize.width() > targetSize.width()
            || sourceSize.height() > targetSize.height()))
    {
      reader.setScaledSize(sourceSize.scaled(targetSize, Qt::KeepAspectRatio));
    }
    return reader.read();
  }));
}

void AOEvidencePicker::completeThumbnail(const QString &filename,
                                          const QImage &image)
{
  const QString key = relativePath(filename);
  if (image.isNull())
  {
    m_failed_thumbnails.insert(key);
    m_thumbnail_cache.remove(key);
    markUnavailable(filename);
    pumpThumbnailQueue();
    return;
  }

  QPixmap source = QPixmap::fromImage(image);
  const QSize targetSize = m_list->iconSize();
  if (source.isNull() || targetSize.isEmpty())
  {
    m_failed_thumbnails.insert(key);
    m_thumbnail_cache.remove(key);
    markUnavailable(filename);
    pumpThumbnailQueue();
    return;
  }
  QPixmap scaled = source;
  if (source.width() > targetSize.width()
      || source.height() > targetSize.height())
  {
    scaled = source.scaled(targetSize, Qt::KeepAspectRatio,
                           Qt::SmoothTransformation);
  }

  // Every icon has identical dimensions, so asynchronous arrivals cannot
  // change the grid geometry or leave stale cells behind.
  QPixmap canvas(targetSize);
  canvas.fill(Qt::transparent);
  QPainter painter(&canvas);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.drawPixmap((targetSize.width() - scaled.width()) / 2,
                     (targetSize.height() - scaled.height()) / 2, scaled);
  painter.end();

  const QIcon icon(canvas);
  m_thumbnail_cache.insert(key, icon);
  if (m_thumbnail_cache.size() > maxThumbnailCache)
  {
    m_thumbnail_cache.erase(m_thumbnail_cache.begin());
  }
  applyThumbnail(filename, icon);
  pumpThumbnailQueue();
}

void AOEvidencePicker::applyThumbnail(const QString &filename, const QIcon &icon)
{
  m_failed_thumbnails.remove(relativePath(filename));
  bool changed = false;
  for (int i = 0; i < m_list->count(); ++i)
  {
    QListWidgetItem *item = m_list->item(i);
    if (item->data(Qt::UserRole).toString() == filename)
    {
      item->setIcon(icon);
      item->setText(filename);
      item->setData(Qt::UserRole + 1, true);
      changed = true;
    }
  }
  if (changed)
  {
    m_list->viewport()->update();
  }
}

void AOEvidencePicker::markUnavailable(const QString &filename)
{
  bool changed = false;
  for (int i = 0; i < m_list->count(); ++i)
  {
    QListWidgetItem *item = m_list->item(i);
    if (item->data(Qt::UserRole).toString() == filename)
    {
      item->setIcon(QIcon());
      item->setText(filename + "\n" + tr("Unavailable"));
      item->setData(Qt::UserRole + 1, false);
      changed = true;
    }
  }
  if (changed)
  {
    m_list->viewport()->update();
  }
}

QString AOEvidencePicker::relativePath(const QString &filename) const
{
  return QDir::cleanPath(ao_app->get_evidence_path(filename).toQString())
      .toLower();
}


void AOEvidencePicker::showEvidenceContextMenu(const QPoint &pos)
{
  QListWidgetItem *item = m_list->itemAt(pos);
  if (item == nullptr || !m_local_filter->isChecked())
  {
    return;
  }
  const QString filename = item->data(Qt::UserRole).toString();
  const QString absolutePath = ao_app->get_local_evidence_path(filename);
  if (absolutePath.isEmpty())
  {
    return;
  }

  QMenu menu(this);
  QAction *openAction = menu.addAction(tr("Open file location"));
  connect(openAction, &QAction::triggered, this,
          [absolutePath]() { openFileLocation(absolutePath); });
  menu.exec(m_list->viewport()->mapToGlobal(pos));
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
    QString relative = evidence_directory.relativeFilePath(selected_path);
    relative.replace('\\', '/');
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
