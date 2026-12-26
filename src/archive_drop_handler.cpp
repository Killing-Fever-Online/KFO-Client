#include "archive_drop_handler.h"

#include "package_installer.h"

#include <QApplication>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QTimer>
#include <QUrl>
#include <QWidget>
#include <QWindow>

namespace {
constexpr int kOverlayHideDelayMs = 100;

class ArchiveDropOverlay : public QWidget {
public:
  ArchiveDropOverlay(QWidget *parent, const QString &text) : QWidget(parent)
  {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::NoFocus);

    m_label = new QLabel(text, this);
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setWordWrap(true);
    m_label->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_label->setStyleSheet(QStringLiteral(
        "color: white; background: transparent; border: none;"));
    QFont labelFont = m_label->font();
    labelFont.setBold(true);
    if (labelFont.pointSizeF() > 0.0) {
      labelFont.setPointSizeF(labelFont.pointSizeF() * 1.4);
    }
    m_label->setFont(labelFont);
    updateLabelGeometry();
  }

protected:
  void resizeEvent(QResizeEvent *event) override
  {
    QWidget::resizeEvent(event);
    updateLabelGeometry();
  }

  void paintEvent(QPaintEvent *event) override
  {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0, 0, 0, 150));
    painter.setRenderHint(QPainter::Antialiasing);

    const int paddingX = 32;
    const int paddingY = 24;
    const QRect panel =
        m_label->geometry().adjusted(-paddingX, -paddingY, paddingX, paddingY);
    painter.setBrush(QColor(20, 20, 20, 255));
    painter.setPen(QPen(QColor(255, 255, 255, 255), 2, Qt::DashLine));
    painter.drawRoundedRect(panel, 12, 12);
  }

private:
  void updateLabelGeometry()
  {
    const int maxWidth = 240;
    m_label->setFixedWidth(maxWidth);
    int textHeight = m_label->heightForWidth(maxWidth);
    if (textHeight <= 0) {
      textHeight = m_label->sizeHint().height();
    }
    const QSize labelSize(maxWidth, textHeight);
    m_label->setGeometry(QRect(
        QPoint((width() - labelSize.width()) / 2,
               (height() - labelSize.height()) / 2),
        labelSize));
  }

  QLabel *m_label = nullptr;
};
} // namespace

ArchiveDropHandler::ArchiveDropHandler(PackageInstaller *installer,
                                       QObject *parent)
    : QObject(parent), m_installer(installer)
{
  qApp->installEventFilter(this);
}

ArchiveDropHandler::~ArchiveDropHandler()
{
  if (qApp != nullptr) {
    qApp->removeEventFilter(this);
  }
}

bool ArchiveDropHandler::isSupportedArchive(const QString &path)
{
  const QString suffix = QFileInfo(path).suffix().toLower();
  return suffix == QStringLiteral("zip") || suffix == QStringLiteral("7z") ||
         suffix == QStringLiteral("rar");
}

QStringList ArchiveDropHandler::archivesFromMimeData(
    const QMimeData *mimeData)
{
  QStringList paths;
  if (mimeData == nullptr || !mimeData->hasUrls()) {
    return paths;
  }

  const QList<QUrl> urls = mimeData->urls();
  for (const QUrl &url : urls) {
    if (!url.isLocalFile()) {
      continue;
    }
    const QString path = url.toLocalFile();
    if (isSupportedArchive(path)) {
      paths.append(path);
    }
  }
  return paths;
}

QWidget *ArchiveDropHandler::windowFor(QObject *watched) const
{
  if (auto *widget = qobject_cast<QWidget *>(watched)) {
    if (QWidget *window = widget->window()) {
      return window;
    }
  }
  if (auto *window = qobject_cast<QWindow *>(watched)) {
    if (QWidget *widget = QWidget::find(window->winId())) {
      return widget;
    }
  }
  if (QWidget *window = QApplication::topLevelAt(QCursor::pos())) {
    return window;
  }
  return QApplication::activeWindow();
}

void ArchiveDropHandler::showOverlay(QWidget *window)
{
  ++m_hideGeneration;
  if (window == nullptr || !window->isVisible()) {
    if (m_overlay != nullptr) {
      m_overlay->hide();
    }
    m_overlayWindow.clear();
    return;
  }

  if (m_overlay == nullptr) {
    m_overlay = new ArchiveDropOverlay(
        window,
        tr("Install archive as a Content Package"));
  }
  else if (m_overlay->parentWidget() != window) {
    m_overlay->setParent(window);
  }

  m_overlayWindow = window;
  if (m_overlay->geometry() != window->rect()) {
    m_overlay->setGeometry(window->rect());
  }
  m_overlay->show();
  m_overlay->raise();
  m_overlay->update();
}

void ArchiveDropHandler::scheduleHideOverlay()
{
  const int generation = ++m_hideGeneration;
  QTimer::singleShot(kOverlayHideDelayMs, this, [this, generation] {
    if (generation != m_hideGeneration) {
      return;
    }
    if (m_overlay != nullptr) {
      m_overlay->hide();
    }
    m_overlayWindow.clear();
  });
}

void ArchiveDropHandler::hideOverlay()
{
  ++m_hideGeneration;
  if (m_overlay != nullptr) {
    m_overlay->hide();
  }
  m_overlayWindow.clear();
}

bool ArchiveDropHandler::eventFilter(QObject *watched, QEvent *event)
{
  if (m_installer == nullptr || m_installer->isBusy()) {
    if (m_overlay != nullptr && m_overlay->isVisible()) {
      hideOverlay();
    }
    return QObject::eventFilter(watched, event);
  }

  switch (event->type()) {
  case QEvent::DragEnter:
  case QEvent::DragMove: {
    auto *dragEvent = static_cast<QDragMoveEvent *>(event);
    if (archivesFromMimeData(dragEvent->mimeData()).isEmpty()) {
      hideOverlay();
      break;
    }
    showOverlay(windowFor(watched));
    dragEvent->setDropAction(Qt::CopyAction);
    dragEvent->accept();
    return true;
  }
  case QEvent::DragLeave:
    scheduleHideOverlay();
    break;
  case QEvent::Drop: {
    auto *dropEvent = static_cast<QDropEvent *>(event);
    const QStringList archives =
        archivesFromMimeData(dropEvent->mimeData());
    if (archives.isEmpty()) {
      hideOverlay();
      break;
    }

    hideOverlay();
    dropEvent->setDropAction(Qt::CopyAction);
    dropEvent->accept();

    QWidget *parent = QApplication::activeWindow();
    if (parent == nullptr) {
      parent = qobject_cast<QWidget *>(watched);
    }
    m_installer->installArchives(archives, parent);
    return true;
  }
  case QEvent::Resize:
    if (m_overlay != nullptr && m_overlayWindow != nullptr &&
        watched == m_overlayWindow.data()) {
      m_overlay->setGeometry(m_overlayWindow->rect());
    }
    break;
  case QEvent::Hide:
  case QEvent::Close:
    if (m_overlayWindow != nullptr && watched == m_overlayWindow.data()) {
      hideOverlay();
    }
    break;
  default:
    break;
  }

  return QObject::eventFilter(watched, event);
}
