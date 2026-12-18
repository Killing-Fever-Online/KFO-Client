#include "aoevidencetextedit.h"

#include "aoutils.h"

#include <QApplication>
#include <QColor>
#include <QCursor>
#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QMouseEvent>
#include <QPalette>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QRegularExpressionMatchIterator>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolTip>
#include <QUrl>

namespace {
const QRegularExpression evidence_tag_regex(QStringLiteral("<[^<>]+>"));

class EvidenceSyntaxHighlighter final : public QSyntaxHighlighter {
public:
  EvidenceSyntaxHighlighter(QTextDocument *p_document,
                            const QColor &p_link_color,
                            const QColor &p_tag_color)
      : QSyntaxHighlighter(p_document), m_link_color(p_link_color),
        m_tag_color(p_tag_color)
  {
  }

protected:
  void highlightBlock(const QString &p_text) override
  {
    QRegularExpressionMatchIterator l_link_iterator =
        AOUtils::urlRegex().globalMatch(p_text);
    while (l_link_iterator.hasNext()) {
      const QRegularExpressionMatch l_match = l_link_iterator.next();

      QTextCharFormat l_format;
      l_format.setForeground(m_link_color);
      l_format.setFontUnderline(true);
      l_format.setAnchor(true);
      l_format.setAnchorHref(l_match.captured(0));

      setFormat(l_match.capturedStart(), l_match.capturedLength(), l_format);
    }

    QRegularExpressionMatchIterator l_tag_iterator =
        evidence_tag_regex.globalMatch(p_text);
    while (l_tag_iterator.hasNext()) {
      const QRegularExpressionMatch l_match = l_tag_iterator.next();

      QTextCharFormat l_format;
      l_format.setForeground(m_tag_color);
      l_format.setFontWeight(QFont::Bold);

      setFormat(l_match.capturedStart(), l_match.capturedLength(), l_format);
    }
  }

private:
  QColor m_link_color;
  QColor m_tag_color;
};
} // namespace

AOEvidenceTextEdit::AOEvidenceTextEdit(QWidget *p_parent)
    : QPlainTextEdit(p_parent)
{
  viewport()->setMouseTracking(true);
  viewport()->installEventFilter(this);

  QColor l_link_color = palette().color(QPalette::Link);
  if (!l_link_color.isValid())
    l_link_color = QColor(0, 0, 238);

  QColor l_tag_color = palette().color(QPalette::PlaceholderText);
  if (!l_tag_color.isValid())
    l_tag_color = QColor(192, 192, 192);

  auto *l_highlighter =
      new EvidenceSyntaxHighlighter(document(), l_link_color, l_tag_color);
  l_highlighter->rehighlight();
}

QString AOEvidenceTextEdit::link_at(const QPoint &p_pos) const
{
  const QTextCursor l_cursor = cursorForPosition(p_pos);
  const QString l_text = l_cursor.block().text();
  const int l_position = l_cursor.positionInBlock();

  QRegularExpressionMatchIterator l_iterator =
      AOUtils::urlRegex().globalMatch(l_text);
  while (l_iterator.hasNext()) {
    const QRegularExpressionMatch l_match = l_iterator.next();
    const int l_start = l_match.capturedStart();
    const int l_end = l_start + l_match.capturedLength();

    // cursorForPosition can return either edge of the character under the
    // mouse, so check both sides of the cursor.
    if ((l_position >= l_start && l_position <= l_end) ||
        (l_position - 1 >= l_start && l_position - 1 <= l_end)) {
      return l_match.captured(0);
    }
  }

  return QString();
}

void AOEvidenceTextEdit::set_hovered_link(const QString &p_href)
{
  if (p_href.isEmpty()) {
    setToolTipDuration(-1);
    if (m_hovering_link) {
      viewport()->unsetCursor();
      setToolTip(m_default_tooltip);
      QToolTip::hideText();
      m_hovered_link.clear();
      m_hovering_link = false;
    }
    return;
  }

  if (!m_hovering_link) {
    m_default_tooltip = toolTip();
    m_hovering_link = true;
  }

  setToolTipDuration(0);
  viewport()->setCursor(Qt::PointingHandCursor);

  const QString l_tooltip = isReadOnly() ? tr("Click to follow link.")
                                        : tr("Ctrl+Click to follow link.");
  setToolTip(l_tooltip);

  // QWidget tooltips use Qt's global tooltip delay. Showing it explicitly
  // from the hover event makes it appear immediately instead.
  if (m_hovered_link != p_href || !QToolTip::isVisible()) {
    m_hovered_link = p_href;
    QToolTip::showText(QCursor::pos(), l_tooltip, viewport());
  }
}

void AOEvidenceTextEdit::open_link(const QString &p_href) const
{
  const QUrl l_url(p_href);
  if (!l_url.isValid())
    return;

  if (l_url.scheme() != QStringLiteral("http") &&
      l_url.scheme() != QStringLiteral("https")) {
    return;
  }

  QDesktopServices::openUrl(l_url);
}

bool AOEvidenceTextEdit::eventFilter(QObject *p_watched, QEvent *p_event)
{
  if (p_watched != viewport())
    return QPlainTextEdit::eventFilter(p_watched, p_event);

  switch (p_event->type()) {
  case QEvent::MouseMove: {
    auto *l_event = static_cast<QMouseEvent *>(p_event);
    if (l_event->buttons() == Qt::NoButton)
      set_hovered_link(link_at(l_event->position().toPoint()));
    break;
  }
  case QEvent::Leave:
    set_hovered_link(QString());
    break;
  case QEvent::MouseButtonPress: {
    auto *l_event = static_cast<QMouseEvent *>(p_event);
    if (l_event->button() == Qt::LeftButton) {
      m_press_position = l_event->position().toPoint();
      m_pressed_link = link_at(m_press_position);
    }
    break;
  }
  case QEvent::MouseButtonRelease: {
    auto *l_event = static_cast<QMouseEvent *>(p_event);
    if (l_event->button() != Qt::LeftButton)
      break;

    const QPoint l_release_position = l_event->position().toPoint();
    const QString l_released_link = link_at(l_release_position);
    const bool l_same_link =
        !l_released_link.isEmpty() && l_released_link == m_pressed_link;
    const bool l_moved =
        (l_release_position - m_press_position).manhattanLength() >
        QApplication::startDragDistance();
    const bool l_open_link =
        l_same_link && !l_moved &&
        (isReadOnly() || (l_event->modifiers() & Qt::ControlModifier));

    m_pressed_link.clear();

    if (l_open_link) {
      open_link(l_released_link);
      return true;
    }
    break;
  }
  default:
    break;
  }

  return QPlainTextEdit::eventFilter(p_watched, p_event);
}
