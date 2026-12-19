#include "widgets/demo_control_window.h"

#include "aoapplication.h"
#include "courtroom.h"
#include "file_functions.h"
#include "lobby.h"
#include "options.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QKeySequence>
#include <QMouseEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QUiLoader>
#include <QVBoxLayout>
#include <climits>

#define FROM_UI(type, name) ui_##name = findChild<type *>(#name)

DemoControlWindow::DemoControlWindow(QWidget *parent) : QDialog(parent)
{
  setWindowTitle(tr("Demo Controls"));
  setWindowIcon(QIcon(":/resource/logo_ao2.png"));
  setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint);
  setAttribute(Qt::WA_DeleteOnClose, false);

  QUiLoader loader;
  QFile file(Options::getInstance().getUIAsset("demo_control_window.ui"));
  if (!file.open(QIODevice::ReadOnly)) {
    qWarning() << "Unable to open demo controls UI:" << file.fileName();
    return;
  }
  m_ui = loader.load(&file, this);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_ui);

  FROM_UI(QLabel, file_label);
  FROM_UI(QLabel, state_label);
  FROM_UI(QSlider, timeline_slider);
  FROM_UI(QLabel, elapsed_label);
  FROM_UI(QLabel, wait_label);
  FROM_UI(QLabel, total_label);
  FROM_UI(QLabel, status_label);
  FROM_UI(QPushButton, load_button);
  FROM_UI(QPushButton, reload_button);
  FROM_UI(QPushButton, play_pause_button);
  FROM_UI(QPushButton, stop_button);
  FROM_UI(QPushButton, step_back_button);
  FROM_UI(QPushButton, step_forward_button);
  FROM_UI(QPushButton, skip_wait_button);
  FROM_UI(QDoubleSpinBox, speed_spin);
  FROM_UI(QSpinBox, max_wait_spin);
  FROM_UI(QCheckBox, wait_after_message_check);
  FROM_UI(QSpinBox, min_wait_spin);
  FROM_UI(QCheckBox, skip_chat_queue_check);
  FROM_UI(QCheckBox, loop_check);

  setupIcons();
  ui_timeline_slider->setTracking(false);
  ui_timeline_slider->installEventFilter(this);
  ui_speed_spin->setToolTip(
      tr("Playback speed multiplier. Waits are scaled by this value."));
  ui_max_wait_spin->setToolTip(
      tr("Skip dead air longer than this value in milliseconds. "
         "-1 disables the limit."));
  ui_min_wait_spin->setToolTip(
      tr("Make sure this message remains on screen for this value in milliseconds. "
         "-1 disables the limit."));
  ui_wait_after_message_check->setToolTip(
      tr("Start counting the Waits after the IC message finishes displaying "
         "instead of when it is posted."));
  ui_wait_label->setToolTip(
      tr("Time remaining until the next demo event."));
  ui_skip_wait_button->setToolTip(tr("Skip the current wait immediately."));
  ui_skip_chat_queue_check->setToolTip(
      tr("Skip queued IC chat messages when scrubbing or skipping ahead, "
         "like area transfers do."));
  ui_step_back_button->setToolTip(tr("Step backward one timeline frame."));
  ui_step_forward_button->setToolTip(tr("Advance to the next timeline frame."));
  ui_reload_button->setToolTip(tr("Reload the current demo file."));

  connect(ui_load_button, &QPushButton::clicked, this,
          &DemoControlWindow::onLoadClicked);
  connect(ui_reload_button, &QPushButton::clicked, this, [this]() {
    if (m_player)
      m_player->reload();
  });
  connect(ui_play_pause_button, &QPushButton::clicked, this,
          &DemoControlWindow::onPlayPauseClicked);
  connect(ui_stop_button, &QPushButton::clicked, this,
          &DemoControlWindow::onStopClicked);
  connect(ui_step_back_button, &QPushButton::clicked, this,
          &DemoControlWindow::onStepBackClicked);
  connect(ui_step_forward_button, &QPushButton::clicked, this,
          &DemoControlWindow::onStepForwardClicked);
  connect(ui_skip_wait_button, &QPushButton::clicked, this,
          &DemoControlWindow::onSkipWaitClicked);

  connect(ui_timeline_slider, &QSlider::valueChanged, this,
          &DemoControlWindow::onSliderValueChanged);

  connect(ui_speed_spin, &QDoubleSpinBox::valueChanged, this,
          [this](double value) {
            if (m_player)
              m_player->setSpeed(value);
          });
  connect(ui_max_wait_spin, &QSpinBox::valueChanged, this, [this](int value) {
    if (m_player)
      m_player->setMaxWaitMs(value < 0 ? -1 : value);
  });
  connect(ui_wait_after_message_check, &QCheckBox::toggled, this,
          [this](bool checked) {
            if (m_player)
              m_player->setWaitAfterMessage(checked);
          });
  connect(ui_min_wait_spin, &QSpinBox::valueChanged, this, [this](int value) {
    if (m_player)
      m_player->setMinWaitMs(value < 0 ? -1 : value);
  });
  connect(ui_skip_chat_queue_check, &QCheckBox::toggled, this,
          [this](bool checked) {
            if (m_player)
              m_player->setSkipChatQueueEnabled(checked);
          });
  connect(ui_loop_check, &QCheckBox::toggled, this, [this](bool checked) {
    if (m_player)
      m_player->setLoopEnabled(checked);
  });

  auto *toggleShortcut =
      new QShortcut(QKeySequence(Qt::Key_Space), this);
  connect(toggleShortcut, &QShortcut::activated, this,
          &DemoControlWindow::onPlayPauseClicked);
  auto *stepBackShortcut =
      new QShortcut(QKeySequence(Qt::Key_Left), this);
  connect(stepBackShortcut, &QShortcut::activated, this,
          &DemoControlWindow::onStepBackClicked);
  auto *stepForwardShortcut =
      new QShortcut(QKeySequence(Qt::Key_Right), this);
  connect(stepForwardShortcut, &QShortcut::activated, this,
          &DemoControlWindow::onStepForwardClicked);
  auto *loadShortcut =
      new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_O), this);
  connect(loadShortcut, &QShortcut::activated, this,
          &DemoControlWindow::onLoadClicked);
  auto *reloadShortcut =
      new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_R), this);
  connect(reloadShortcut, &QShortcut::activated, this, [this]() {
    if (m_player)
      m_player->reload();
  });
  auto *fasterShortcut =
      new QShortcut(QKeySequence(Qt::Key_Plus), this);
  connect(fasterShortcut, &QShortcut::activated, this, [this]() {
    if (m_player)
      m_player->setSpeed(m_player->speed() * 1.25);
  });
  auto *slowerShortcut =
      new QShortcut(QKeySequence(Qt::Key_Minus), this);
  connect(slowerShortcut, &QShortcut::activated, this, [this]() {
    if (m_player)
      m_player->setSpeed(m_player->speed() / 1.25);
  });
  m_refreshTimer.setInterval(100);
  connect(&m_refreshTimer, &QTimer::timeout, this,
          &DemoControlWindow::refreshPosition);
  m_refreshTimer.start();

  disableControls();
}

DemoControlWindow::~DemoControlWindow() = default;

void DemoControlWindow::closeEvent(QCloseEvent *event)
{
  const bool showReopenHint = !QApplication::closingDown();
  QDialog::closeEvent(event);

  if (!showReopenHint)
    return;

  QTimer::singleShot(0, this, [this]() {
    if (QApplication::closingDown() || isVisible())
      return;
    const auto *app = qobject_cast<AOApplication *>(QCoreApplication::instance());
    QWidget *mainWindow = nullptr;
    if (app) {
      if (app->courtroom_constructed)
        mainWindow = app->w_courtroom;
      else if (app->lobby_constructed)
        mainWindow = app->w_lobby;
    }
    if (!mainWindow || !mainWindow->isVisible())
      return;
    QMessageBox::information(
        this, tr("Demo Controls"),
        tr("Demo Controls can be reopened from Main -> Demo Controls...\n"
           "or by typing /demo in OOC chat."));
  });
}

void DemoControlWindow::setPlayer(DemoPlayer *player)
{
  if (m_player == player)
    return;
  if (m_player)
    disconnect(m_player, nullptr, this, nullptr);
  m_player = player;
  if (!m_player) {
    disableControls();
    return;
  }

  connect(m_player, &DemoPlayer::fileLoaded, this,
          &DemoControlWindow::onFileLoaded);
  connect(m_player, &DemoPlayer::stateChanged, this,
          &DemoControlWindow::onStateChanged);
  connect(m_player, &DemoPlayer::positionChanged, this,
          [this](qint64, qint64) { refreshPosition(); });
  connect(m_player, &DemoPlayer::eventChanged, this, [this](int index,
                                                           int count) {
    updateStatus(index, count);
  });
  connect(m_player, &DemoPlayer::speedChanged, this, [this](double speed) {
    const QSignalBlocker blocker(ui_speed_spin);
    ui_speed_spin->setValue(speed);
  });
  connect(m_player, &DemoPlayer::maxWaitChanged, this, [this](int value) {
    const QSignalBlocker blocker(ui_max_wait_spin);
    ui_max_wait_spin->setValue(value);
  });
  connect(m_player, &DemoPlayer::WaitAfterMessageChanged, this,
          [this](bool enabled) {
            const QSignalBlocker blocker(ui_wait_after_message_check);
            ui_wait_after_message_check->setChecked(enabled);
          });
  connect(m_player, &DemoPlayer::minWaitChanged, this, [this](int value) {
    const QSignalBlocker blocker(ui_min_wait_spin);
    ui_min_wait_spin->setValue(value);
  });
  connect(m_player, &DemoPlayer::skipChatQueueChanged, this,
          [this](bool enabled) {
            const QSignalBlocker blocker(ui_skip_chat_queue_check);
            ui_skip_chat_queue_check->setChecked(enabled);
          });
  connect(m_player, &DemoPlayer::loopChanged, this, [this](bool enabled) {
    const QSignalBlocker blocker(ui_loop_check);
    ui_loop_check->setChecked(enabled);
  });
  connect(m_player, &DemoPlayer::error, this,
          &DemoControlWindow::onPlayerError);

  syncControls();
  if (m_player->hasFile()) {
    updateFileLabel();
    updateStateWidgets();
    refreshPosition();
  } else {
    disableControls();
  }
}

bool DemoControlWindow::eventFilter(QObject *watched, QEvent *event)
{
  if (watched != ui_timeline_slider || !m_player ||
      !m_player->hasFile() || !ui_timeline_slider->isEnabled()) {
    return QDialog::eventFilter(watched, event);
  }

  const QEvent::Type type = event->type();
  if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove &&
      type != QEvent::MouseButtonRelease) {
    return QDialog::eventFilter(watched, event);
  }

  auto *mouseEvent = static_cast<QMouseEvent *>(event);
  if (mouseEvent->button() != Qt::LeftButton &&
      type != QEvent::MouseMove) {
    return QDialog::eventFilter(watched, event);
  }
  if (type == QEvent::MouseButtonPress) {
    ui_timeline_slider->setFocus(Qt::MouseFocusReason);
    m_seeking = true;
  } else if (type == QEvent::MouseMove) {
    if (!m_seeking)
      return QDialog::eventFilter(watched, event);
  }

  const int value = timelineValueAt(mouseEvent->position().toPoint().x());
  ui_timeline_slider->setSliderPosition(value);
  ui_elapsed_label->setText(formatTime(value));

  if (type == QEvent::MouseButtonRelease) {
    m_seeking = false;
    {
      const QSignalBlocker blocker(ui_timeline_slider);
      ui_timeline_slider->setValue(value);
    }
    m_player->seekToMs(value);
  }
  return true;
}

int DemoControlWindow::timelineValueAt(int x) const
{
  QStyleOptionSlider option;
  option.initFrom(ui_timeline_slider);
  option.orientation = ui_timeline_slider->orientation();
  option.minimum = ui_timeline_slider->minimum();
  option.maximum = ui_timeline_slider->maximum();
  option.sliderPosition = ui_timeline_slider->sliderPosition();
  option.sliderValue = ui_timeline_slider->value();
  option.upsideDown = ui_timeline_slider->invertedAppearance();

  const QRect groove = style()->subControlRect(
      QStyle::CC_Slider, &option, QStyle::SC_SliderGroove,
      ui_timeline_slider);
  const QRect handle = style()->subControlRect(
      QStyle::CC_Slider, &option, QStyle::SC_SliderHandle,
      ui_timeline_slider);
  const int span = qMax(1, groove.width() - handle.width());
  const int position = x - groove.x() - handle.width() / 2;
  return QStyle::sliderValueFromPosition(option.minimum, option.maximum,
                                         position, span,
                                         option.upsideDown);
}

void DemoControlWindow::setupIcons()
{
  const QStyle *s = style();
  ui_load_button->setIcon(s->standardIcon(QStyle::SP_DialogOpenButton));
  ui_reload_button->setIcon(s->standardIcon(QStyle::SP_BrowserReload));
  ui_stop_button->setIcon(s->standardIcon(QStyle::SP_MediaStop));
  ui_step_back_button->setIcon(s->standardIcon(QStyle::SP_MediaSeekBackward));
  ui_step_forward_button->setIcon(s->standardIcon(QStyle::SP_MediaSeekForward));
  ui_skip_wait_button->setIcon(s->standardIcon(QStyle::SP_MediaSkipForward));
  ui_play_pause_button->setIcon(s->standardIcon(QStyle::SP_MediaPlay));
}

void DemoControlWindow::syncControls()
{
  if (!m_player) {
    disableControls();
    return;
  }
  const QSignalBlocker speedBlocker(ui_speed_spin);
  const QSignalBlocker maxWaitBlocker(ui_max_wait_spin);
  const QSignalBlocker WaitAfterMessageBlocker(
      ui_wait_after_message_check);
  const QSignalBlocker skipChatQueueBlocker(ui_skip_chat_queue_check);
  const QSignalBlocker loopBlocker(ui_loop_check);
  ui_speed_spin->setValue(m_player->speed());
  ui_max_wait_spin->setValue(m_player->maxWaitMs());
  ui_wait_after_message_check->setChecked(
      m_player->WaitAfterMessage());
  ui_min_wait_spin->setValue(m_player->minWaitMs());
  ui_skip_chat_queue_check->setChecked(m_player->skipChatQueueEnabled());
  ui_loop_check->setChecked(m_player->loopEnabled());
  updateStateWidgets();
}

void DemoControlWindow::updateStateWidgets()
{
  if (!m_player) {
    disableControls();
    return;
  }
  const bool loaded = m_player->hasFile();
  const auto state = m_player->state();
  const bool playing = state == DemoPlayer::State::Playing;

  ui_file_label->setEnabled(loaded);
  ui_reload_button->setEnabled(loaded);
  ui_play_pause_button->setEnabled(loaded);
  ui_stop_button->setEnabled(loaded);
  ui_step_back_button->setEnabled(loaded && m_player->positionMs() > 0);
  ui_step_forward_button->setEnabled(
      loaded && state != DemoPlayer::State::Finished);
  ui_skip_wait_button->setEnabled(loaded);
  ui_timeline_slider->setEnabled(loaded);
  ui_speed_spin->setEnabled(loaded);
  ui_max_wait_spin->setEnabled(loaded);
  ui_wait_after_message_check->setEnabled(loaded);
  ui_min_wait_spin->setEnabled(loaded);
  ui_skip_chat_queue_check->setEnabled(loaded);
  ui_loop_check->setEnabled(loaded);

  ui_play_pause_button->setIcon(
      style()->standardIcon(playing ? QStyle::SP_MediaPause
                                    : QStyle::SP_MediaPlay));
  ui_play_pause_button->setText(playing ? tr("Pause") : tr("Play"));
  ui_state_label->setText(stateText(state));
}

void DemoControlWindow::disableControls()
{
  ui_file_label->setText(tr("No demo loaded"));
  ui_state_label->setText(tr("Idle"));
  ui_elapsed_label->setText(formatTime(0));
  ui_wait_label->clear();
  ui_total_label->setText(formatTime(0));
  ui_status_label->setText(tr("Load a demo file to begin."));
  ui_reload_button->setEnabled(false);
  ui_play_pause_button->setEnabled(false);
  ui_stop_button->setEnabled(false);
  ui_step_back_button->setEnabled(false);
  ui_step_forward_button->setEnabled(false);
  ui_skip_wait_button->setEnabled(false);
  ui_timeline_slider->setEnabled(false);
  ui_speed_spin->setEnabled(false);
  ui_max_wait_spin->setEnabled(false);
  ui_wait_after_message_check->setEnabled(false);
  ui_min_wait_spin->setEnabled(false);
  ui_skip_chat_queue_check->setEnabled(false);
  ui_loop_check->setEnabled(false);
  {
    const QSignalBlocker blocker(ui_timeline_slider);
    ui_timeline_slider->setRange(0, 0);
    ui_timeline_slider->setValue(0);
  }
}

QString DemoControlWindow::stateText(DemoPlayer::State state)
{
  switch (state) {
  case DemoPlayer::State::Idle:
    return tr("Idle");
  case DemoPlayer::State::Playing:
    return tr("Playing");
  case DemoPlayer::State::Paused:
    return tr("Paused");
  case DemoPlayer::State::Finished:
    return tr("Finished");
  }
  return QString();
}

QString DemoControlWindow::formatTime(qint64 ms)
{
  ms = qMax<qint64>(0, ms);
  const qint64 totalSeconds = ms / 1000;
  const qint64 hours = totalSeconds / 3600;
  const qint64 minutes = (totalSeconds % 3600) / 60;
  const qint64 seconds = totalSeconds % 60;
  if (hours > 0) {
    return QStringLiteral("%1:%2:%3")
        .arg(hours)
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
  }
  return QStringLiteral("%1:%2")
      .arg(minutes)
      .arg(seconds, 2, 10, QLatin1Char('0'));
}

void DemoControlWindow::updateFileLabel()
{
  if (!m_player || !m_player->hasFile()) {
    ui_file_label->setText(tr("No demo loaded"));
    ui_file_label->setToolTip(QString());
    return;
  }
  const QFileInfo info(m_player->fileName());
  ui_file_label->setText(info.fileName());
  ui_file_label->setToolTip(info.absoluteFilePath());
}

void DemoControlWindow::updateStatus(int eventIndex, int eventCount)
{
  if (!m_player)
    return;
  ui_status_label->setText(
      tr("%1 / %2 events").arg(eventIndex).arg(eventCount));
  updateStateWidgets();
}

void DemoControlWindow::refreshPosition()
{
  if (!m_player || !m_player->hasFile())
    return;

  const qint64 position = m_player->positionMs();
  const qint64 total = m_player->totalMs();
  if (!m_seeking) {
    const QSignalBlocker blocker(ui_timeline_slider);
    ui_timeline_slider->setRange(0, static_cast<int>(qMin<qint64>(total, INT_MAX)));
    ui_timeline_slider->setValue(static_cast<int>(qMin<qint64>(position, INT_MAX)));
    ui_elapsed_label->setText(formatTime(position));
  }
  ui_total_label->setText(formatTime(total));
  const qint64 waitRemaining = m_player->waitRemainingMs();
  if (waitRemaining > 0) {
    ui_wait_label->setText(tr("Wait: %1s")
                               .arg(QString::number(waitRemaining / 1000.0,
                                                    'f', 1)));
  } else {
    ui_wait_label->clear();
  }
  ui_status_label->setText(tr("%1 / %2 events")
                               .arg(m_player->currentEventIndex())
                               .arg(m_player->eventCount()));
  ui_step_back_button->setEnabled(m_player->positionMs() > 0);
  ui_step_forward_button->setEnabled(
      m_player->state() != DemoPlayer::State::Finished);
}

void DemoControlWindow::onLoadClicked()
{
  if (!m_player)
    return;
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Load Demo"), "logs/", tr("Demo Files (*.demo)"));
  if (path.isEmpty())
    return;
  m_player->loadFile(path);
}

void DemoControlWindow::onPlayPauseClicked()
{
  if (m_player)
    m_player->togglePlayback();
}

void DemoControlWindow::onStopClicked()
{
  if (m_player)
    m_player->stop();
}

void DemoControlWindow::onStepBackClicked()
{
  if (m_player)
    m_player->stepBackward();
}

void DemoControlWindow::onStepForwardClicked()
{
  if (m_player)
    m_player->stepForward();
}

void DemoControlWindow::onSkipWaitClicked()
{
  if (m_player)
    m_player->skipWait();
}

void DemoControlWindow::onSliderValueChanged(int value)
{
  if (!m_player || !m_player->hasFile())
    return;
  if (qAbs<qint64>(value - m_player->positionMs()) < 1)
    return;
  m_player->seekToMs(value);
}

void DemoControlWindow::onFileLoaded(const QString &, int eventCount,
                                    qint64 totalMs)
{
  updateFileLabel();
  {
    const QSignalBlocker blocker(ui_timeline_slider);
    ui_timeline_slider->setRange(0, static_cast<int>(qMin<qint64>(totalMs, INT_MAX)));
    ui_timeline_slider->setValue(0);
  }
  ui_elapsed_label->setText(formatTime(0));
  ui_total_label->setText(formatTime(totalMs));
  updateStatus(0, eventCount);
  updateStateWidgets();
}

void DemoControlWindow::onStateChanged(DemoPlayer::State)
{
  updateStateWidgets();
  refreshPosition();
}

void DemoControlWindow::onPlayerError(const QString &message)
{
  ui_status_label->setText(message);
}
