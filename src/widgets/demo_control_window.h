#ifndef DEMOCONTROLWINDOW_H
#define DEMOCONTROLWINDOW_H

#include "demoplayer.h"

#include <QDialog>
#include <QTimer>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QMenu;
class QPushButton;
class QShortcut;
class QSlider;
class QSpinBox;
class QSplitter;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QEvent;

class DemoControlWindow : public QDialog {
  Q_OBJECT

public:
  explicit DemoControlWindow(QWidget *parent = nullptr);
  ~DemoControlWindow() override;

  void setPlayer(DemoPlayer *player);
  DemoPlayer *player() const { return m_player; }

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void closeEvent(QCloseEvent *event) override;

private slots:
  void onLoadClicked();
  void onPlayPauseClicked();
  void onStopClicked();
  void onStepBackClicked();
  void onStepForwardClicked();
  void onSkipWaitClicked();
  void onSliderValueChanged(int value);
  void onFileLoaded(const QString &fileName, int eventCount, qint64 totalMs);
  void onStateChanged(DemoPlayer::State state);
  void onPlayerError(const QString &message);
  void refreshPosition();

private:
  static QString formatTime(qint64 ms);
  static QString formatBookmarkTime(qint64 ms);
  static QString stateText(DemoPlayer::State state);
  void setupIcons();
  void setupBookmarkWidgets();
  int timelineValueAt(int x) const;
  void syncControls();
  void updateStateWidgets();
  void updateFileLabel();
  void updateStatus(int eventIndex, int eventCount);
  void disableControls();
  void rebuildBookmarkList();
  void updateCurrentBookmark(bool allowScroll);
  void setBookmarkItemCurrent(QTreeWidgetItem *item, bool current);
  bool isBookmarkKindShown(DemoBookmark::Kind kind) const;
  QString bookmarkKindLabel(DemoBookmark::Kind kind) const;
  void onBookmarkActivated(QTreeWidgetItem *item, int column);

  DemoPlayer *m_player = nullptr;
  QWidget *m_ui = nullptr;
  QTimer m_refreshTimer;
  bool m_seeking = false;
  bool m_showMusic = true;
  bool m_showShouts = true;
  bool m_showJudgeButtons = true;
  QTreeWidgetItem *m_currentBookmarkItem = nullptr;
  QCheckBox *m_music_filter_check = nullptr;
  QCheckBox *m_shout_filter_check = nullptr;
  QCheckBox *m_judge_filter_check = nullptr;

  QWidget *ui_controls_panel;
  QSplitter *ui_main_splitter;
  QLabel *ui_file_label;
  QLabel *ui_state_label;
  QSlider *ui_timeline_slider;
  QLabel *ui_elapsed_label;
  QLabel *ui_wait_label;
  QLabel *ui_total_label;
  QLabel *ui_status_label;
  QLabel *ui_bookmark_count_label;
  QLabel *ui_bookmark_empty_label;
  QToolButton *ui_bookmark_filter_button;
  QTreeWidget *ui_bookmark_list;

  QPushButton *ui_load_button;
  QPushButton *ui_reload_button;
  QPushButton *ui_play_pause_button;
  QPushButton *ui_stop_button;
  QPushButton *ui_step_back_button;
  QPushButton *ui_step_forward_button;
  QPushButton *ui_skip_wait_button;

  QDoubleSpinBox *ui_speed_spin;
  QSpinBox *ui_max_wait_spin;
  QCheckBox *ui_wait_after_message_check;
  QSpinBox *ui_min_wait_spin;
  QCheckBox *ui_skip_chat_queue_check;
  QCheckBox *ui_loop_check;
};

#endif // DEMOCONTROLWINDOW_H
