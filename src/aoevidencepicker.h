#ifndef AOEVIDENCEPICKER_H
#define AOEVIDENCEPICKER_H

#include <QDialog>
#include <QHash>
#include <QSet>
#include <QStringList>

class AOApplication;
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
                             const QStringList &files);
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
  void enqueueThumbnail(const QString &filename);
  void setThumbnail(const QString &filename, const QString &path);
  void markUnavailable(const QString &filename);
  void updatePageControls();
  void updateStatus();
  QString relativePath(const QString &filename) const;

  static constexpr int pageSize = 48;
  static constexpr int maxActiveThumbnails = 4;

  AOApplication *ao_app;
  QLineEdit *m_search;
  QListWidget *m_list;
  QLabel *m_status;
  QLabel *m_page_label;
  QPushButton *m_previous;
  QPushButton *m_next;
  QPushButton *m_browse;
  QPushButton *m_retry;
  QDialogButtonBox *m_buttons;

  QStringList m_local_files;
  QStringList m_remote_files;
  QStringList m_files;
  QStringList m_filtered_files;
  QStringList m_thumbnail_queue;
  QSet<QString> m_queued_thumbnails;
  QSet<QString> m_visible_files;
  QSet<QString> m_failed_thumbnails;
  QHash<QString, QString> m_active_thumbnails;
  QString m_selected_image;
  int m_page = 0;
  bool m_directory_requested = false;
  bool m_directory_loaded = false;
  bool m_directory_failed = false;
};

#endif // AOEVIDENCEPICKER_H
