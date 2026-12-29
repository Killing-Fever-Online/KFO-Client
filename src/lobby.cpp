#include "lobby.h"

#include "aoapplication.h"
#include "appinfo.h"
#include "aotextarea.h"
#include "buildinfo.h"
#include "demoserver.h"
#include "networkmanager.h"
#include "widgets/add_server_dialog.h"
#include "widgets/aooptionsdialog.h"
#include "widgets/direct_connect_dialog.h"
#include "widgets/edit_server_dialog.h"

#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QTreeWidget>
#include <QDesktopServices>
#include <QMessageBox>
#include <QTimer>
#include <QUrl>

#include <QUiLoader>
#include <qheaderview.h>

namespace {
// Keeps favorite servers at the top of the public list regardless of the
// column or direction the user sorts by.
class ServerListItem : public QTreeWidgetItem {
public:
  using QTreeWidgetItem::QTreeWidgetItem;

  bool operator<(const QTreeWidgetItem &other) const override
  {
    const bool pinned = data(0, Qt::UserRole).toBool();
    const bool other_pinned = other.data(0, Qt::UserRole).toBool();
    if (pinned != other_pinned) {
      const bool ascending =
          treeWidget() == nullptr ||
          treeWidget()->header()->sortIndicatorOrder() ==
              Qt::AscendingOrder;
      return ascending ? pinned : !pinned;
    }
    return QTreeWidgetItem::operator<(other);
  }
};

QSet<QString> favorite_server_keys()
{
  QSet<QString> keys;
  for (const server_type &server : Options::getInstance().favorites()) {
    keys.insert(server_endpoint_key(server));
  }
  return keys;
}

int favorite_index_for_server(const server_type &server)
{
  const QVector<server_type> favorites = Options::getInstance().favorites();
  const QString key = server_endpoint_key(server);
  for (int i = 0; i < favorites.size(); ++i) {
    if (server_endpoint_key(favorites.at(i)) == key) {
      return i;
    }
  }
  return -1;
}

BuildIdentity running_build_identity()
{
  BuildIdentity build;
  build.tag = QString::fromLatin1(BuildInfo::kTag);
  build.describe = QString::fromLatin1(BuildInfo::kDescribe);
  if (BuildInfo::kCommitEpoch > 0) {
    build.commitTime =
        QDateTime::fromSecsSinceEpoch(BuildInfo::kCommitEpoch).toUTC();
  }
  return build;
}
} // namespace

#define FROM_UI(type, name)                                                    \
  ;                                                                            \
  ui_##name = findChild<type *>(#name);

#define COMBO_RELOAD()                                                         \
  list_servers();                                                              \
  list_favorites();                                                            \
  list_demos();                                                                \
  get_motd();                                                                  \
  reset_selection();

Lobby::Lobby(AOApplication *p_ao_app, NetworkManager *p_net_manager)
    : QMainWindow()
{
  ao_app = p_ao_app;
  net_manager = p_net_manager;

  loadUI();
  COMBO_RELOAD()

  m_update_checker =
      new UpdateChecker(updateReleasesUrl(), running_build_identity(), this);
  connect(m_update_checker, &UpdateChecker::finished, this,
          &Lobby::on_update_check_finished);
  QTimer::singleShot(0, this, &Lobby::start_automatic_update_check);
}

void Lobby::on_tab_changed(int index)
{
  switch (index) {
  case SERVER:
    current_page = SERVER;
    ui_add_to_favorite_button->setVisible(true);
    ui_remove_from_favorites_button->setVisible(false);
    ui_add_server_button->setVisible(false);
    ui_edit_favorite_button->setVisible(false);
    ui_direct_connect_button->setVisible(true);
    ui_load_demo_button->setVisible(false);
    update_server_pins();
    reset_selection();
    break;
  case FAVORITES:
    current_page = FAVORITES;
    ui_add_to_favorite_button->setVisible(false);
    ui_remove_from_favorites_button->setVisible(true);
    ui_add_server_button->setVisible(true);
    ui_edit_favorite_button->setVisible(true);
    ui_direct_connect_button->setVisible(false);
    ui_load_demo_button->setVisible(false);
    reset_selection();
    break;
  case DEMOS:
    current_page = DEMOS;
    ui_add_to_favorite_button->setVisible(false);
    ui_add_server_button->setVisible(false);
    ui_remove_from_favorites_button->setVisible(false);
    ui_edit_favorite_button->setVisible(false);
    ui_direct_connect_button->setVisible(false);
    ui_load_demo_button->setVisible(true);
    reset_selection();
    break;
  default:
    break;
  }
}

int Lobby::get_selected_server()
{
  switch (ui_connections_tabview->currentIndex()) {
  case SERVER:
    if (auto item = ui_serverlist_tree->currentItem()) {
      return item->text(0).toInt();
    }
    break;
  case FAVORITES:
    if (auto item = ui_favorites_tree->currentItem()) {
      return item->text(0).toInt();
    }
    break;
  default:
    break;
  }
  return -1;
}

int Lobby::pageSelected() { return current_page; }

void Lobby::reset_selection()
{
  last_index = -1;
  ui_server_player_count_lbl->setText(tr("Offline"));
  ui_server_description_text->clear();

  ui_edit_favorite_button->setEnabled(false);
  ui_remove_from_favorites_button->setEnabled(false);
  ui_connect_button->setEnabled(false);
  set_favorite_button_state(false);
}

void Lobby::loadUI()
{
  this->setWindowTitle(tr("Server Browser"));
  this->setWindowIcon(QIcon(":/logo.png"));
  this->setWindowFlags((this->windowFlags() | Qt::CustomizeWindowHint));

  QUiLoader l_loader(this);
  QFile l_uiFile(Options::getInstance().getUIAsset(DEFAULT_UI));
  if (!l_uiFile.open(QFile::ReadOnly)) {
    qCritical() << "Unable to open file " << l_uiFile.fileName();
    return;
  }

  l_loader.load(&l_uiFile, this);

  FROM_UI(QLabel, game_version_lbl);
  ui_game_version_lbl->setText(
      tr("Version: %1").arg(ao_app->get_version_string()));

  FROM_UI(QPushButton, settings_button);
  connect(ui_settings_button, &QPushButton::clicked, this,
          &Lobby::onSettingsRequested);

  FROM_UI(QPushButton, about_button);
  connect(ui_about_button, &QPushButton::clicked, this,
          &Lobby::on_about_clicked);

  // Serverlist elements
  FROM_UI(QTabWidget, connections_tabview);
  ui_connections_tabview->tabBar()->setExpanding(true);
  connect(ui_connections_tabview, &QTabWidget::currentChanged, this,
          &Lobby::on_tab_changed);

  FROM_UI(QTreeWidget, serverlist_tree);
  FROM_UI(QLineEdit, serverlist_search);
  connect(ui_serverlist_tree, &QTreeWidget::itemClicked, this,
          &Lobby::on_server_list_clicked);
  connect(ui_serverlist_tree, &QTreeWidget::itemDoubleClicked, this,
          &Lobby::on_list_doubleclicked);
  connect(ui_serverlist_search, &QLineEdit::textChanged, this,
          &Lobby::on_server_search_edited);

  FROM_UI(QTreeWidget, favorites_tree);
  connect(ui_favorites_tree, &QTreeWidget::itemClicked, this,
          &Lobby::on_favorite_tree_clicked);
  connect(ui_favorites_tree, &QTreeWidget::itemDoubleClicked, this,
          &Lobby::on_list_doubleclicked);

  FROM_UI(QTreeWidget, demo_tree);
  connect(ui_demo_tree, &QTreeWidget::itemClicked, this,
          &Lobby::on_demo_selected);
  connect(ui_demo_tree, &QTreeWidget::itemDoubleClicked, this,
          &Lobby::on_list_doubleclicked);

  FROM_UI(QPushButton, refresh_button);
  connect(ui_refresh_button, &QPushButton::released, this,
          &Lobby::on_refresh_released);

  FROM_UI(QPushButton, direct_connect_button);
  connect(ui_direct_connect_button, &QPushButton::released, this,
          &Lobby::on_direct_connect_released);

  FROM_UI(QPushButton, add_to_favorite_button)
  connect(ui_add_to_favorite_button, &QPushButton::released, this,
          &Lobby::on_add_to_fav_released);

  FROM_UI(QPushButton, add_server_button)
  ui_add_server_button->setVisible(false);
  connect(ui_add_server_button, &QPushButton::released, this,
          &Lobby::on_add_server_to_fave_released);

  FROM_UI(QPushButton, edit_favorite_button)
  ui_edit_favorite_button->setVisible(false);
  connect(ui_edit_favorite_button, &QPushButton::released, this,
          &Lobby::on_edit_favorite_released)

      FROM_UI(QPushButton, remove_from_favorites_button)
          ui_remove_from_favorites_button->setVisible(false);
  connect(ui_remove_from_favorites_button, &QPushButton::released, this,
          &Lobby::on_remove_from_fav_released);

  FROM_UI(QPushButton, load_demo_button)
  ui_load_demo_button->setVisible(false);
  connect(ui_load_demo_button, &QPushButton::released, this,
          &Lobby::on_load_demo_released);
  
  FROM_UI(QLabel, server_player_count_lbl)
  FROM_UI(QTextBrowser, server_description_text)
  FROM_UI(QPushButton, connect_button);
  connect(ui_connect_button, &QPushButton::released, this,
          &Lobby::on_connect_released);
  connect(net_manager, &NetworkManager::server_connected, this, [&](bool state) {
    if (state) {
      if (join_after_connect) {
        ui_server_player_count_lbl->setText(tr("Connecting..."));
        ui_connect_button->setEnabled(false);
      }
      else {
        ui_server_player_count_lbl->setText(tr("Connected!"));
        ui_connect_button->setEnabled(true);
      }
    }
    else {
      join_after_connect = false;
      demo_launch_pending = false;
      ui_demo_tree->setEnabled(true);
      ui_load_demo_button->setEnabled(true);
      ui_server_player_count_lbl->setText(tr("Couldn't connect."));
      ui_connect_button->setEnabled(true);
    }
  });
  connect(net_manager, &NetworkManager::server_ready, this, [&] {
    if (!join_after_connect)
      return;

    join_after_connect = false;
    ui_server_player_count_lbl->setText(tr("Joining Server..."));
    ui_connect_button->setEnabled(false);
    net_manager->join_to_server();
  });

  FROM_UI(QTextBrowser, motd_text);
  FROM_UI(QTextBrowser, game_changelog_text)
  if (ui_game_changelog_text != nullptr) {
    QString l_changelog_text = "No changelog found.";
    QFile l_changelog(get_base_path() + "changelog.md");
    if (!l_changelog.open(QFile::ReadOnly)) {
      qDebug() << "Unable to locate changelog file. Does it even exist?";
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
      ui_game_changelog_text->setMarkdown(l_changelog_text);
#else
      ui_game_changelog_text->setPlainText(
          l_changelog_text); // imperfect solution, but implementing Markdown
                             // ourselves for this edge case is out of scope
#endif
      return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    ui_game_changelog_text->setMarkdown(l_changelog.readAll());
#else
    ui_game_changelog_text->setPlainText((l_changelog.readAll()));
#endif
    l_changelog.close();

    QTabWidget *l_tabbar = findChild<QTabWidget *>("motd_changelog_tab");
    if (l_tabbar != nullptr) {
      l_tabbar->tabBar()->setExpanding(true);
    }
  }
}

void Lobby::on_load_demo_released()
{
  if (demo_launch_pending)
    return;
  if (!ao_app->demo_server->open_file())
    return;
  start_demo_connection();
}

void Lobby::on_refresh_released()
{
  QPointer<Lobby> lobby(this);
  net_manager->get_server_list([lobby]() {
    if (lobby)
      lobby->list_servers();
  });
  get_motd();
  list_favorites();
}

void Lobby::on_direct_connect_released()
{
  DirectConnectDialog connect_dialog(net_manager);
  connect_dialog.exec();
}

void Lobby::on_add_to_fav_released()
{
  const int selection = get_selected_server();
  if (selection < 0 || selection >= ao_app->get_server_list().size()) {
    return;
  }

  const server_type server = ao_app->get_server_list().at(selection);
  const int favorite_index = favorite_index_for_server(server);
  if (favorite_index >= 0) {
    Options::getInstance().removeFavorite(favorite_index);
    set_favorite_button_state(false);
  }
  else {
    Options::getInstance().addFavorite(server);
    set_favorite_button_state(true);
  }

  list_favorites();
  update_server_pins();
}

void Lobby::on_add_server_to_fave_released()
{
  AddServerDialog l_dialog;
  l_dialog.exec();
  list_favorites();
  reset_selection();
}

void Lobby::on_edit_favorite_released()
{
  EditServerDialog l_dialog(get_selected_server());
  l_dialog.exec();
  list_favorites();
  reset_selection();
}

void Lobby::on_remove_from_fav_released()
{
  int selection = get_selected_server();
  if (selection >= 0) {
    Options::getInstance().removeFavorite(selection);
    list_favorites();
  }
}

void Lobby::on_about_clicked()
{
  const QString repoUrl = QLatin1String(AppInfo::kRepositoryUrl);
  const QString commitHash = QString::fromLatin1(BuildInfo::kCommit);
  const QString commitDisplay =
      commitHash == QLatin1String("unknown")
          ? tr("Unknown")
          : QStringLiteral("<a href='%1/commit/%2'>%3</a>")
                .arg(repoUrl, commitHash, commitHash);
  const QString buildLine =
      tr("Commit: %1<br>Build: %2")
          .arg(commitDisplay, QString::fromLatin1(BuildInfo::kDescribe));
  const bool hasApng = QImageReader::supportedImageFormats().contains("apng");
  QString msg =
      tr(
         "<h2>Killing Fever Online: %1</h2>"
         "<p><b>Source code:</b> "
         "<a href='%5'>"
         "%5</a>"
         "<p><b>Major Development:</b><br>"
         "Crystalwarrior, SyntaxNyah, EstatoDeviato"
         "<p><b>Special thanks:</b><br>"
         "Salanto, OmniTroid, longbyte1 and the Killing Fever Online community"
         "<p><h3>Attorney Online Golden</h3>"
         "<p><b>Main Development:</b><br>"
         "Satoru;1816 (Lead Developer), SymphonyVR (Rust Server & Design), Sigma | XVIII"
         "<p><b>Special thanks:</b><br>"
         "Alcor, Dadabecla, Omegazx12, Crissiam, Kal, Eaglestone, Nemo"
         "<p><h3>AO's Original Team</h3>"
         "<p><b>Source code:</b> "
         "<a href='https://github.com/AttorneyOnline/AO2-Client'>"
         "https://github.com/AttorneyOnline/AO2-Client</a>"
         "<p><b>Major development:</b><br>"
         "OmniTroid, stonedDiscord, longbyte1, gameboyprinter, Cerapter, "
         "Crystalwarrior, Iamgoofball, in1tiate"
         "<p><b>Client development:</b><br>"
         "Cents02, windrammer, skyedeving, TrickyLeifa, Salanto, lambdcalculus"
         "<p><b>QA testing:</b><br>"
         "CaseyCazy, CedricDewitt, Chewable Tablets, CrazyJC, Fantos, "
         "Fury McFlurry, Geck, Gin-Gi, Jamania, Minx, Pandae, "
         "Robotic Overlord, Shadowlions (aka Shali), Sierra, SomeGuy, "
         "Veritas, Wiso"
         "<p><b>Translations:</b><br>"
         "k-emiko (Русский), Pyraq (Polski), scatterflower (日本語), vintprox "
         "(Русский), "
         "windrammer (Español, Português)"
         "<p><b>Special thanks:</b><br>"
         "Wiso, dyviacat (2.10 release); "
         "CrazyJC (2.8 release director) and MaximumVolty (2.8 release "
         "promotion); "
         "Remy, Hibiki, court-records.net (sprites); Qubrick (webAO); "
         "Rue (website); Draxirch (UI design); "
         "Lewdton and Argoneus (tsuserver); "
         "Fiercy, Noevain, Cronnicossy, and FanatSors (AO1); "
         "server hosts, game masters, case makers, content creators, "
         "and the whole AO2 community!"
         "<p>The Attorney Online networked visual novel project "
         "is copyright (c) 2016-2026 Attorney Online developers. Open-source "
         "licenses apply. All other assets are the property of their "
         "respective owners."
         "<p>Running on Qt version %2 with the BASS audio engine.<br>"
         "APNG plugin loaded: %3<br>"
         "%6"
         "<p>Built on %4")
          .arg(ao_app->get_version_string())
          .arg(QLatin1String(QT_VERSION_STR))
          .arg(hasApng ? tr("Yes") : tr("No"))
          .arg(QLatin1String(__DATE__))
          .arg(repoUrl, buildLine);
  QMessageBox::about(this, tr("About"), msg);
}

// clicked on an item in the serverlist
void Lobby::on_server_list_clicked(QTreeWidgetItem *p_item, int column)
{
  column = 0;
  server_type f_server;
  int n_server = p_item->text(column).toInt();

  if (n_server == last_index) {
    return;
  }
  last_index = n_server;

  if (n_server < 0) return;

  QVector<server_type> f_server_list = ao_app->get_server_list();

  if (n_server >= f_server_list.size()) return;

  f_server = f_server_list.at(n_server);

  set_favorite_button_state(favorite_index_for_server(f_server) >= 0);

  QString description = f_server.desc;
  if (!f_server.sources.isEmpty()) {
    description = "(" + tr("Listed in: %1").arg(f_server.sources.join(", ")) + ")\n" + description;
  }
  set_server_description(description);

  ui_server_description_text->moveCursor(QTextCursor::Start);
  ui_server_description_text->ensureCursorVisible();
  set_player_count(f_server.players, -1);

  ui_connect_button->setEnabled(true);
}

bool Lobby::connect_to_selected_server()
{
  int selection = get_selected_server();
  if (selection < 0)
    return false;

  server_type f_server;
  if (current_page == SERVER) {
    QVector<server_type> f_server_list = ao_app->get_server_list();
    if (selection >= f_server_list.size())
      return false;
    f_server = f_server_list.at(selection);
  }
  else if (current_page == FAVORITES) {
    QVector<server_type> f_server_list = Options::getInstance().favorites();
    if (selection >= f_server_list.size())
      return false;
    f_server = f_server_list.at(selection);
  }
  else {
    return false;
  }

  join_after_connect = true;
  ui_server_player_count_lbl->setText(tr("Connecting..."));
  ui_connect_button->setEnabled(false);
  net_manager->connect_to_server(f_server);
  return true;
}

void Lobby::on_connect_released()
{
  if (current_page == DEMOS) {
    activate_selected_demo();
    return;
  }

  connect_to_selected_server();
}

void Lobby::on_list_doubleclicked(QTreeWidgetItem *p_item, int column)
{
  Q_UNUSED(column)

  if (current_page == DEMOS) {
    activate_demo_path(demo_path_for_item(p_item));
    return;
  }

  connect_to_selected_server();
}

void Lobby::on_favorite_tree_clicked(QTreeWidgetItem *p_item, int column)
{
  column = 0;
  server_type f_server;
  int n_server = p_item->text(column).toInt();

  if (n_server == last_index) {
    return;
  }
  last_index = n_server;

  if (n_server < 0) return;

  ui_add_server_button->setEnabled(true);
  ui_edit_favorite_button->setEnabled(true);
  ui_remove_from_favorites_button->setEnabled(true);

  QVector<server_type> f_server_list = Options::getInstance().favorites();

  if (n_server >= f_server_list.size()) return;

  f_server = f_server_list.at(n_server);

  set_server_description(f_server.desc);
  ui_server_description_text->moveCursor(QTextCursor::Start);
  ui_server_description_text->ensureCursorVisible();
  set_player_count(f_server.players, -1);

  ui_connect_button->setEnabled(true);
}

void Lobby::on_server_search_edited(QString p_text)
{
  // Iterate through all QTreeWidgetItem items
  QTreeWidgetItemIterator it(ui_serverlist_tree);
  while (*it) {
    (*it)->setHidden(p_text != "");
    ++it;
  }

  if (p_text != "") {
    // Search in metadata
    QList<QTreeWidgetItem *> clist = ui_serverlist_tree->findItems(
        ui_serverlist_search->text(), Qt::MatchContains | Qt::MatchRecursive,
        1);
    foreach (QTreeWidgetItem *item, clist) {
      if (item->parent() != nullptr) // So the category shows up too
        item->parent()->setHidden(false);
      item->setHidden(false);
    }
  }
}

QString Lobby::demo_path_for_item(QTreeWidgetItem *item) const
{
  if (!item)
    return QString();
  return QStringLiteral("%1/logs/%2/%3")
      .arg(get_app_dir_path(),
           item->data(0, Qt::DisplayRole).toString(),
           item->data(1, Qt::DisplayRole).toString());
}

void Lobby::on_demo_selected(QTreeWidgetItem *item, int column)
{
  Q_UNUSED(column)

  if (!item || demo_launch_pending)
    return;

  const QString path = demo_path_for_item(item);
  ui_server_player_count_lbl->setText(tr("Demo selected"));
  ui_server_description_text->setText(path);
  ui_server_description_text->moveCursor(QTextCursor::Start);
  ui_connect_button->setEnabled(true);
}

bool Lobby::start_demo_connection()
{
  if (demo_launch_pending)
    return false;
  if (!ao_app->demo_server->start_server()) {
    ui_server_player_count_lbl->setText(tr("Could not start demo server."));
    return false;
  }

  join_after_connect = true;
  demo_launch_pending = true;
  ui_demo_tree->setEnabled(false);
  ui_load_demo_button->setEnabled(false);
  ui_server_player_count_lbl->setText(tr("Connecting..."));
  ui_connect_button->setEnabled(false);

  server_type demo_server;
  demo_server.ip = "127.0.0.1";
  demo_server.port = ao_app->demo_server->port;
  net_manager->connect_to_server(demo_server);
  return true;
}

bool Lobby::activate_demo_path(const QString &filepath)
{
  if (demo_launch_pending || filepath.isEmpty())
    return false;
  ao_app->demo_server->set_demo_file(filepath);
  return start_demo_connection();
}

bool Lobby::activate_selected_demo()
{
  if (demo_launch_pending)
    return false;
  return activate_demo_path(demo_path_for_item(ui_demo_tree->currentItem()));
}

void Lobby::onReloadThemeRequested()
{
  // This is destructive to the active widget data.
  // Whatever, this is lobby. Nothing here is worth saving.
  delete centralWidget();
  loadUI();
  COMBO_RELOAD()
}

void Lobby::onSettingsRequested()
{
  AOOptionsDialog options(nullptr, ao_app, 0);
  connect(&options, &AOOptionsDialog::reloadThemeRequest, this,
          &Lobby::onReloadThemeRequested);
  connect(&options, &AOOptionsDialog::checkForUpdatesRequested, this,
          &Lobby::check_for_updates_manually);
  m_options_dialog = &options;
  options.exec();
  m_options_dialog = nullptr;
  QPointer<Lobby> lobby(this);
  net_manager->get_server_list([lobby]() {
    if (lobby)
      lobby->list_servers();
  });
}

void Lobby::list_servers()
{
  ui_serverlist_tree->setSortingEnabled(false);
  ui_serverlist_tree->clear();
  last_index = -1;
  set_favorite_button_state(false);

  ui_serverlist_search->setText("");

  int i = 0;
  for (const server_type &i_server : std::as_const(ao_app->get_server_list())) {
    QTreeWidgetItem *treeItem = new ServerListItem(ui_serverlist_tree);
    treeItem->setData(0, Qt::DisplayRole, i);
    treeItem->setText(1, i_server.name);
    treeItem->setData(2, Qt::DisplayRole, i_server.players);
    i++;
  }
  update_server_pins();
  ui_serverlist_tree->setSortingEnabled(true);
  // sort by player count
  ui_serverlist_tree->sortItems(2, Qt::SortOrder::DescendingOrder);
  // hide the arbitrary number column
  ui_serverlist_tree->hideColumn(0);
  // Name stretches to fill
  ui_serverlist_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  ui_serverlist_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
  ui_serverlist_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
}

void Lobby::update_server_pins()
{
  const QSet<QString> favorite_keys = favorite_server_keys();
  const QIcon pin_icon(":/resource/favserver.png");
  const QVector<server_type> &server_list = ao_app->get_server_list();

  for (int row = 0; row < ui_serverlist_tree->topLevelItemCount(); ++row) {
    QTreeWidgetItem *item = ui_serverlist_tree->topLevelItem(row);
    const int server_index = item->data(0, Qt::DisplayRole).toInt();
    const bool pinned =
        server_index >= 0 && server_index < server_list.size() &&
        favorite_keys.contains(server_endpoint_key(server_list.at(server_index)));

    item->setData(0, Qt::UserRole, pinned);
    item->setIcon(1, pinned ? pin_icon : QIcon());
    item->setToolTip(1, pinned ? tr("Favorite server") : QString());
  }

  if (ui_serverlist_tree->isSortingEnabled()) {
    ui_serverlist_tree->sortItems(
        ui_serverlist_tree->header()->sortIndicatorSection(),
        ui_serverlist_tree->header()->sortIndicatorOrder());
  }
}

void Lobby::set_favorite_button_state(bool favorited)
{
  ui_add_to_favorite_button->setText(
      favorited ? tr("Remove From Favorites") : tr("Add To Favorites"));
  ui_add_to_favorite_button->setIcon(
      QIcon(favorited ? ":/resource/ui/lobby_assets/icon_minus.png"
                      : ":/resource/ui/lobby_assets/icon_plus.png"));
  ui_add_to_favorite_button->setToolTip(
      favorited ? tr("Remove this server from favorites")
                : tr("Add this server to favorites"));
}

void Lobby::list_favorites()
{
  ui_favorites_tree->setSortingEnabled(false);
  ui_favorites_tree->clear();

  int i = 0;
  for (const server_type &i_server : Options::getInstance().favorites()) {
    QTreeWidgetItem *treeItem = new QTreeWidgetItem(ui_favorites_tree);
    treeItem->setData(0, Qt::DisplayRole, i);
    treeItem->setText(1, i_server.name);
    i++;
  }
  ui_favorites_tree->setSortingEnabled(true);
  ui_favorites_tree->sortItems(0, Qt::SortOrder::AscendingOrder);
  ui_favorites_tree->resizeColumnToContents(0);
}

void Lobby::list_demos()
{
  ui_demo_tree->setSortingEnabled(false);
  ui_demo_tree->clear();

  QMultiMap<QString, QString> m_demo_entries = ao_app->load_demo_logs_list();
  for (auto &l_key : m_demo_entries.uniqueKeys()) {
    for (const QString &l_entry : m_demo_entries.values(l_key)) {
      QTreeWidgetItem *treeItem = new QTreeWidgetItem(ui_demo_tree);
      treeItem->setData(0, Qt::DisplayRole, l_key);
      treeItem->setData(1, Qt::DisplayRole, l_entry);
    }
  }
  ui_demo_tree->setSortingEnabled(true);
  ui_demo_tree->sortItems(0, Qt::SortOrder::AscendingOrder);
  ui_demo_tree->resizeColumnToContents(0);
}

void Lobby::get_motd()
{
  // Create a weak QPointer of lobby because otherwise if we join a server too fast
  // before the motd loads we'll just segfault trying to show it.
  QPointer<Lobby> lobby(this);

  net_manager->request_document(MSDocumentType::Motd, [lobby](QString document) {
    // If the lobby was destructed while the request was pending,
    // lobby will automatically evaluate to nullptr.
    if (!lobby) {
      return;
    }
    if (document.isEmpty()) {
      document = lobby->tr("Couldn't get the message of the day.");
    }
    lobby->ui_motd_text->setHtml(document);
  });
}

void Lobby::start_automatic_update_check()
{
  // Leaving a server rebuilds the lobby; check once per run so a release
  // doesn't re-prompt on every return and the public API isn't hammered.
  static bool already_checked = false;
  if (already_checked || !Options::getInstance().autoUpdates()) {
    return;
  }
  already_checked = true;
  m_manual_update_check = false;
  m_update_checker->check();
}

void Lobby::check_for_updates_manually()
{
  if (m_options_dialog) {
    m_options_dialog->setUpdateCheckInProgress(true);
  }
  m_manual_update_check = true;
  m_update_checker->check();
}

void Lobby::on_update_check_finished(UpdateChecker::Result result,
                                     const AppRelease &release)
{
  const bool manual = m_manual_update_check;
  m_manual_update_check = false;

  QPointer<AOOptionsDialog> dialog = m_options_dialog;
  if (dialog) {
    dialog->setUpdateCheckInProgress(false);
  }

  // An automatic check may have started before the user disabled the setting.
  if (!manual && !Options::getInstance().autoUpdates()) {
    return;
  }

  QWidget *parent = dialog ? static_cast<QWidget *>(dialog.data()) : this;

  if (result == UpdateChecker::Result::UpdateAvailable) {
    show_update_available(release, parent, dialog.data());
    return;
  }

  if (!manual) {
    return;
  }

  if (result == UpdateChecker::Result::UpToDate) {
    QMessageBox::information(parent, tr("No Updates"),
                             tr("Killing Fever Online is up to date."));
  } else {
    QMessageBox::warning(
        parent, tr("Update Check Failed"),
        tr("Could not check for updates. Please try again later."));
  }
}

void Lobby::show_update_available(const AppRelease &release, QWidget *parent,
                                  AOOptionsDialog *options_dialog)
{
  const QString currentBuild =
      QStringLiteral("%1 (%2)")
          .arg(ao_app->get_version_string(),
               QString::fromLatin1(BuildInfo::kDescribe));
  const QString releaseName =
      release.title.isEmpty()
          ? release.tagName
          : tr("%1 (%2)").arg(release.title, release.tagName);

  QMessageBox box(parent);
  box.setIcon(QMessageBox::Information);
  box.setWindowTitle(tr("Update Available"));
  box.setTextFormat(Qt::PlainText);
  box.setText(tr("A new version of Killing Fever Online is available.\n\n"
                 "Current build: %1\nLatest release: %2")
                  .arg(currentBuild, releaseName));
  box.setInformativeText(tr("Open the release page to download the latest build."));

  QPushButton *download =
      box.addButton(tr("Download"), QMessageBox::AcceptRole);
  QPushButton *disable = box.addButton(tr("Disable automatic updates"),
                                       QMessageBox::ActionRole);
  QPushButton *later = box.addButton(tr("Not Now"), QMessageBox::RejectRole);
  box.setDefaultButton(download);
  box.setEscapeButton(later);
  box.exec();

  if (box.clickedButton() == download) {
    const QString encodedTag =
        QString::fromLatin1(QUrl::toPercentEncoding(release.tagName));
    const QUrl releaseUrl(
        QStringLiteral("%1/releases/tag/%2")
            .arg(QLatin1String(AppInfo::kRepositoryUrl), encodedTag));
    QDesktopServices::openUrl(releaseUrl);
  } else if (box.clickedButton() == disable) {
    Options::getInstance().setAutoUpdates(false);
    if (options_dialog) {
      options_dialog->setAutoUpdatesChecked(false);
    }
    QMessageBox::information(
        parent, tr("Automatic Updates Disabled"),
        tr("Automatic update checks are now disabled.\n\n"
           "You can turn them back on in Settings -> Gameplay -> Automatic Updates.\n"
           "You can also check for updates at any time with the 'Check Now' option in the settings."));
  }
}

void Lobby::set_player_count(int players_online, int max_players)
{
  if (max_players < 0) {
    if (players_online < 0) {
      ui_server_player_count_lbl->setText(tr("Server"));
    }
    else {
      ui_server_player_count_lbl->setText(
          tr("Online: %1").arg(QString::number(players_online)));
    }
    return;
  }

  QString f_string =
      tr("Online: %1/%2")
          .arg(QString::number(players_online), QString::number(max_players));
  ui_server_player_count_lbl->setText(f_string);
}

void Lobby::set_server_description(const QString &server_description)
{
  ui_server_description_text->clear();
  ui_server_description_text->insertHtml(AOTextArea::linkify(server_description));
}

Lobby::~Lobby() {}
