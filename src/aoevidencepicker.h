#ifndef AOEVIDENCEPICKER_H
#define AOEVIDENCEPICKER_H

#include <QDialog>
#include <QFutureWatcher>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QPoint>
#include <QSet>
#include <QStringList>

class AOApplication;
class QCheckBox;
class QDialogButtonBox;
class QHideEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QShowEvent;

class AOEvidencePicker : public QDialog
{
  Q_OBJECT

public:
  explicit AOEvidencePicker(AOApplication *p_ao_app,
                            QWidget *parent = nullptr);

  int choose();
  QString selectedImage() const { return m_selected_image; }

protected:
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;

private slots:
  void onDirectoryDownloaded(const QString &relativePath,
                             const QStringList &files,
                             const QStringList &folders);
  void pumpDirectoryQueue();
  void finishDirectoryIfReady();
  void showEvidenceContextMenu(const QPoint &pos);
  void onDirectoryFailed(const QString &relativePath);
  void onFileDownloaded(const QString &relativePath);
  void onFileFailed(const QString &relativePath);
  void onExtensionsChanged();
  void filterFiles();
  void rebuildPage();
  void pumpThumbnailQueue();
  void browseLocal();
  void acceptSelection();
  void updateOkButton();

private:
  void prepare();
  void resetRemoteDirectory();
  void reloadLocalFiles();
  void rebuildFileList();
  void requestRemoteDirectory();
  void queueDirectory(const QString &path);
  void enqueueThumbnail(const QString &filename);
  void startThumbnailDecode(const QString &filename, const QString &path);
  void completeThumbnail(const QString &filename, const QImage &image);
  void applyThumbnail(const QString &filename, const QIcon &icon);
  void markUnavailable(const QString &filename);
  void updatePageControls();
  void updateStatus();
  int activeThumbnailJobs() const;
  QString relativePath(const QString &filename) const;

  static constexpr int pageSize = 48;
  static constexpr int maxActiveThumbnails = 4;
  static constexpr int maxDirectoryRequests = 64;
  static constexpr int maxDirectoryDepth = 4;
  static constexpr int maxThumbnailCache = 512;

  AOApplication *ao_app;
  QLineEdit *m_search;
  QCheckBox *m_local_filter;
  QCheckBox *m_web_filter;
  QListWidget *m_list;
  QLabel *m_status;
  QLabel *m_page_label;
  QPushButton *m_previous;
  QPushButton *m_next;
  QPushButton *m_browse;
  QPushButton *m_retry;
  QDialogButtonBox *m_buttons;

  QStringList m_local_files;
  QSet<QString> m_local_file_keys;
  QStringList m_remote_files;
  QStringList m_files;
  QStringList m_filtered_files;
  QStringList m_thumbnail_queue;
  QSet<QString> m_queued_thumbnails;
  QSet<QString> m_visible_files;
  QSet<QString> m_failed_thumbnails;
  QHash<QString, QString> m_active_thumbnails;
  QHash<QString, QIcon> m_thumbnail_cache;
  QHash<QString, QFutureWatcher<QImage> *> m_decode_watchers;
  int m_retired_decode_jobs = 0;
  QFutureWatcher<QStringList> *m_local_watcher = nullptr;
  quint64 m_local_generation = 0;
  quint64 m_thumbnail_generation = 0;
  QStringList m_directory_queue;
  QSet<QString> m_directory_seen;
  QString m_active_directory;
  int m_directory_requests = 0;
  QString m_selected_image;
  int m_page = 0;
  bool m_directory_requested = false;
  bool m_directory_loaded = false;
  bool m_directory_failed = false;
};

#endif // AOEVIDENCEPICKER_H
