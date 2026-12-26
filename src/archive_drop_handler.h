#ifndef ARCHIVE_DROP_HANDLER_H
#define ARCHIVE_DROP_HANDLER_H

#include <QObject>
#include <QPointer>
#include <QStringList>

class PackageInstaller;
class QEvent;
class QMimeData;
class QWidget;

/**
 * Application-wide drag/drop filter that installs dropped package archives.
 */
class ArchiveDropHandler : public QObject {
  Q_OBJECT

public:
  explicit ArchiveDropHandler(PackageInstaller *installer,
                              QObject *parent = nullptr);
  ~ArchiveDropHandler() override;

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;

private:
  static bool isSupportedArchive(const QString &path);
  static QStringList archivesFromMimeData(const QMimeData *mimeData);

  QWidget *windowFor(QObject *watched) const;
  void showOverlay(QWidget *window);
  void scheduleHideOverlay();
  void hideOverlay();

  PackageInstaller *m_installer = nullptr;
  QPointer<QWidget> m_overlay;
  QPointer<QWidget> m_overlayWindow;
  int m_hideGeneration = 0;
};

#endif // ARCHIVE_DROP_HANDLER_H
