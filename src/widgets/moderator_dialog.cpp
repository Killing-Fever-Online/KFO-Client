#include "moderator_dialog.h"

#include "aoapplication.h"
#include "options.h"

#include <QDebug>
#include <QFile>
#include <QIcon>
#include <QMessageBox>
#include <QUiLoader>
#include <QVBoxLayout>
#include <chrono>

#define FROM_UI(type, name) ui_##name = findChild<type *>(#name)

const QString ModeratorDialog::UI_FILE_PATH = "moderator_action_dialog.ui";

ModeratorDialog::ModeratorDialog(int clientId, bool ban, AOApplication *ao_app,
                                 QWidget *parent)
    : QWidget{parent}
    , ao_app(ao_app)
    , m_client_id(clientId)
    , m_ban(ban)
{
  QFile file(Options::getInstance().getUIAsset(UI_FILE_PATH));
  if (!file.open(QFile::ReadOnly))
  {
    qFatal("Unable to open file %s", qPrintable(file.fileName()));
    return;
  }

  setWindowIcon(QIcon(":/resource/logo_ao2.png"));
  QUiLoader loader;
  ui_widget = loader.load(&file, this);
  auto layout = new QVBoxLayout(this);
  layout->addWidget(ui_widget);

  FROM_UI(QComboBox, action);
  FROM_UI(QSpinBox, duration_mm);
  FROM_UI(QSpinBox, duration_hh);
  FROM_UI(QSpinBox, duration_dd);
  FROM_UI(QLabel, duration_label);
  FROM_UI(QCheckBox, permanent);
  FROM_UI(QTextEdit, details);
  FROM_UI(QDialogButtonBox, button_box);

  if (m_ban)
  {
    ui_action->addItem(tr("Ban"));
  }
  else
  {
    ui_action->addItem(tr("Kick"));
  }

  ui_duration_mm->setVisible(m_ban);
  ui_duration_hh->setVisible(m_ban);
  ui_duration_dd->setVisible(m_ban);
  ui_duration_label->setVisible(m_ban);
  ui_permanent->setVisible(m_ban);

  connect(ui_button_box, &QDialogButtonBox::accepted, this,
          &ModeratorDialog::onAcceptedClicked);
  connect(ui_button_box, &QDialogButtonBox::rejected, this,
          &ModeratorDialog::close);
}

ModeratorDialog::~ModeratorDialog() {}

void ModeratorDialog::onAcceptedClicked()
{
  QString reason = ui_details->toPlainText();
  if (reason.isEmpty())
  {
    if (QMessageBox::question(
            this, tr("Confirmation"),
            tr("Are you sure you want to confirm without a reason?"),
            QMessageBox::Yes | QMessageBox::No) == QMessageBox::No)
    {
      return;
    }
  }

  bool permanent = ui_permanent->isChecked();
  if (permanent)
  {
    if (QMessageBox::question(this, tr("Confirmation"),
                              tr("Are you sure you want to ban permanently?"),
                              QMessageBox::Yes | QMessageBox::No) ==
        QMessageBox::No)
    {
      return;
    }
  }

  QStringList arglist;
  arglist.append(QString::number(m_client_id));
  if (m_ban)
  {
    if (permanent)
    {
      arglist.append("-1");
    }
    else
    {
      qint64 duration = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::days(ui_duration_dd->value()))
                            .count();
      duration += std::chrono::duration_cast<std::chrono::seconds>(
                      std::chrono::hours(ui_duration_hh->value()))
                      .count();
      duration += std::chrono::duration_cast<std::chrono::seconds>(
                      std::chrono::minutes(ui_duration_mm->value()))
                      .count();
      arglist.append(QString::number(duration));
    }
  }
  else
  {
    arglist.append("0");
  }
  arglist.append(reason);

  aolib::MA ma;
  ma.player_id = arglist.at(0).toInt();
  ma.duration_minutes = arglist.at(1).toInt();
  ma.reason = arglist.at(2).toStdString();
  ao_app->send_packet(ma);

  close();
}
