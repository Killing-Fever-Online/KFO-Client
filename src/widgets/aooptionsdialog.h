#ifndef AOOPTIONSDIALOG_H
#define AOOPTIONSDIALOG_H

#include "options.h"

#include <QtCore/QVariant>
#include <QtWidgets/QApplication>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLineEdit;
class QPlainTextEdit;
class QScrollArea;
class QSpinBox;
class QDoubleSpinBox;
class QTabWidget;
class QLabel;
class QTableWidget;
class QAbstractButton;
class QRadioButton;


#include <QtWidgets/QDialog>
#include <QDirIterator>
#include <QListWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QTableWidget>
#include <QRadioButton>

class AOApplication;

struct OptionEntry {
  std::function<void()> load;
  std::function<void()> save;
};

class AOOptionsDialog : public QDialog {
  Q_OBJECT
public:
  explicit AOOptionsDialog(QDialog *parent = nullptr,
                           AOApplication *p_ao_app = nullptr,
                           int initial_tab = 0);
  void addCharacterRow(QString characterName, QString downloadLink);
  void removeCharacterRow(QString characterName);
  void setAutoUpdatesChecked(bool checked);
  void setUpdateCheckInProgress(bool checking);

private:
  AOApplication *ao_app;
  QTabWidget *ui_settings_tabs;

  // Dialog interaction buttons. Save/Discard/Restore Defaults
  QDialogButtonBox *ui_settings_buttons;

  // The gameplay tab
  QWidget *ui_settings_widget;
  QComboBox *ui_theme_combobox;
  QComboBox *ui_subtheme_combobox;
  QDoubleSpinBox *ui_theme_scaling_factor_sb;
  QPushButton *ui_theme_reload_button;
  QPushButton *ui_theme_folder_button;
  QCheckBox *ui_evidence_double_click_cb;
  QCheckBox *ui_animated_theme_cb;
  QSpinBox *ui_stay_time_spinbox;
  QCheckBox *ui_instant_objection_cb;
  QSpinBox *ui_text_crawl_spinbox;
  QSpinBox *ui_chat_ratelimit_spinbox;
  QSpinBox *ui_sprite_cache_limit_spinbox;
  QFrame *ui_log_names_divider;
  QLineEdit *ui_username_textbox;
  QCheckBox *ui_showname_cb;
  QLineEdit *ui_default_showname_textbox;
  QFrame *ui_net_divider;
  QLineEdit *ui_playerlist_format_edit;
  QCheckBox *ui_discord_cb;
  QLabel *ui_language_label;
  QComboBox *ui_language_combobox;
  QLabel *ui_scaling_label;
  QComboBox *ui_scaling_combobox;
  QCheckBox *ui_shake_cb;
  QCheckBox *ui_effects_cb;
  QCheckBox *ui_framenetwork_cb;
  QCheckBox *ui_colorlog_cb;
  QCheckBox *ui_stickysounds_cb;
  QCheckBox *ui_stickyeffects_cb;
  QCheckBox *ui_stickypres_cb;
  QCheckBox *ui_customchat_cb;
  QCheckBox *ui_sticker_cb;
  QCheckBox *ui_continuous_cb;
  QCheckBox *ui_category_stop_cb;
  QCheckBox *ui_sfx_on_idle_cb;

  QCheckBox *ui_hide_typing_cb;
  QCheckBox *ui_stop_typing_cb;
  QCheckBox *ui_menu_bar_visible_btn_cb;
  QCheckBox *ui_crossfade_cb;
  QCheckBox *ui_auto_updates_cb;
  QPushButton *ui_check_updates_button;

  // Webcache settings
  QCheckBox *ui_webcache_enabled_cb;
  QSpinBox *ui_webcache_expiry_spinbox;
  QPushButton *ui_webcache_clear;

  // The keywords tab
  QPlainTextEdit *ui_callwords_textbox;
  QCheckBox *ui_callwords_char_textbox;
  QRadioButton *ui_callwords_whole_word;
  QRadioButton *ui_callwords_case_sensitive;

  QPlainTextEdit *ui_blacklist_textbox;
  QRadioButton *ui_blacklist_whole_word;
  QRadioButton *ui_blacklist_case_sensitive;
  QLineEdit *ui_replace_with_textbox;

  // The audio tab
  QWidget *ui_audio_tab;
  QWidget *ui_audio_widget;
  QComboBox *ui_audio_device_combobox;
  QSpinBox *ui_suppress_audio_spinbox;
  QSpinBox *ui_callwords_audio_spinbox;
  QSpinBox *ui_modcalls_audio_spinbox;
  QFrame *ui_volume_blip_divider;
  QSpinBox *ui_bliprate_spinbox;
  QCheckBox *ui_blank_blips_cb;
  QCheckBox *ui_loopsfx_cb;
  QCheckBox *ui_objectmusic_cb;
  QCheckBox *ui_disablestreams_cb;

  // The asset tab
  QListWidget *ui_mount_list;
  QPushButton *ui_mount_add;
  QPushButton *ui_mount_remove;
  QPushButton *ui_mount_up;
  QPushButton *ui_mount_down;
  QPushButton *ui_mount_clear_cache;
  QPushButton *ui_mount_open_folder;

  // The server lists tab
  QListWidget *ui_serverlists_list;
  QPushButton *ui_serverlists_add;
  QPushButton *ui_serverlists_edit;
  QPushButton *ui_serverlists_remove;
  QPushButton *ui_serverlists_up;
  QPushButton *ui_serverlists_down;

  // The logging tab
  QCheckBox *ui_downwards_cb;
  QSpinBox *ui_length_spinbox;
  QCheckBox *ui_log_newline_cb;
  QSpinBox *ui_log_margin_spinbox;
  QLabel *ui_log_timestamp_format_lbl;
  QCheckBox *ui_log_timestamp_cb;
  QComboBox *ui_log_timestamp_format_combobox;
  QCheckBox *ui_desync_logs_cb;
  QCheckBox *ui_log_ic_actions_cb;
  QCheckBox *ui_log_text_cb;
  QCheckBox *ui_log_demo_cb;

  // Char Download Manager tab... or just DL Manager tab
  QTableWidget *ui_download_table;
  QTableWidget *ui_server_download_table;

  /**
   * Allows the AO2 master server hoster to go broke.
   */
  QWidget *ui_privacy_tab;
  QCheckBox *ui_privacy_optout_cb;
  QFrame *ui_privacy_separator;
  QTextBrowser *ui_privacy_policy;

  bool asset_cache_dirty = false;
  bool m_applyingMountChange = false;

  bool needsDefaultAudioDevice();
  void populateAudioDevices();
  void updateValues();

  void populateMountList();
  void saveMountList();
  void onMountsChanged();
  void addMountItem(const QString &entry, bool enabled = true);
  void setMountItemEnabled(QListWidgetItem *item, bool enabled);
  void updateMountActionButton();
  QString mountDisplayText(const QString &entry) const;
  QString mountEntryPath(const QString &entry) const;
  bool mountEntryIsListed(const QString &entry) const;

  void populateServerLists();
  void saveServerLists();
  void addServerList();
  void editServerList();
  void removeServerList();
  void moveServerList(int offset);
  void updateServerListButtons();
  QListWidgetItem *currentServerListItem() const;

  QVector<OptionEntry> optionEntries;

  template <typename T, typename V>
  void setWidgetData(T *widget, const V &value);

  template <typename T, typename V> V widgetData(T *widget) const;

  template <typename T, typename V>
  void registerOption(const QString &widgetName, V (Options::*getter)() const,
                      void (Options::*setter)(V));

signals:
  void reloadThemeRequest();
  void checkForUpdatesRequested();

private slots:
  void savePressed();
  void discardPressed();
  void buttonClicked(QAbstractButton *button);
  void onTimestampFormatEdited();
  void timestampCbChanged(int state);
  void onReloadThemeClicked();
  void themeChanged(int i);
  void setupUI();

};

#endif // AOOPTIONSDIALOG_H
