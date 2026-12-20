#ifndef AOEVIDENCETEXTEDIT_H
#define AOEVIDENCETEXTEDIT_H

#include <QPlainTextEdit>
#include <QPoint>
#include <QString>

class QEvent;

class AOEvidenceTextEdit : public QPlainTextEdit {
public:
  explicit AOEvidenceTextEdit(QWidget *p_parent = nullptr);

protected:
  bool eventFilter(QObject *p_watched, QEvent *p_event) override;

private:
  QString link_at(const QPoint &p_pos) const;
  void set_hovered_link(const QString &p_href);
  void open_link(const QString &p_href) const;

  QString m_default_tooltip;
  QString m_hovered_link;
  QString m_pressed_link;
  QPoint m_press_position;
  bool m_hovering_link = false;
};

#endif // AOEVIDENCETEXTEDIT_H
