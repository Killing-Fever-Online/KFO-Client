#include "aoapplication.h"

#include "courtroom.h"
#include "debug_functions.h"
#include "hardware_functions.h"
#include "lobby.h"
#include "networkmanager.h"
#include "network/aolib_core.h"
#include "options.h"
#include "widgets/aooptionsdialog.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <any>
#include <string>

static QString qs(const std::string &s)
{
  return QString::fromUtf8(s.data(), int(s.size()));
}

void AOApplication::append_to_demofile(QString packet_string)
{
  if (Options::getInstance().logToDemoFileEnabled() && !log_filename.isEmpty()) {
    QString path =
        log_filename.left(log_filename.size()).replace(".log", ".demo");
    if (!demo_timer.isValid())
      demo_timer.start();
    else
      append_to_file("wait#" + QString::number(demo_timer.restart()) + "#%",
                     path, true);
    append_to_file(packet_string, path, true);
  }
}

namespace {

// Convert a typed MS into the legacy 36-slot layout the courtroom chat
// pipeline consumes (datatypes.h CHAT_MESSAGE order). The wire is spec or
// widened JSON; this is purely an internal UI representation.
QStringList legacy_ms_contents(const aolib::MSToClient &m)
{
  QStringList c;
  c.reserve(36);
  auto extra = [&](const char *key, const QString &fallback) {
    if (m.extras.is_object() && m.extras.contains(key)) {
      const auto &v = m.extras[key];
      return v.is_string() ? qs(v.get<std::string>())
                           : QString::fromStdString(v.dump());
    }
    return fallback;
  };
  c << QString::number(aolib::desk_modifier_to_wire(m.desk_modifier));
  c << qs(m.preanim);
  c << qs(m.character);
  c << qs(m.emote);
  c << qs(m.message);
  c << extra("side", qs(aolib::side_to_string(m.side)));
  c << qs(m.sfx_name);
  c << QString::number(aolib::emote_modifier_to_wire(m.emote_modifier));
  c << QString::number(m.char_id);
  c << QString::number(m.sfx_delay);
  c << extra("shout_modifier",
             QString::number(aolib::shout_modifier_to_wire(m.shout_modifier)));
  c << QString::number(m.evidence_id);
  c << QString::number(aolib::flip_to_wire(m.flip));
  c << (m.realization ? "1" : "0");
  c << extra("text_color",
             QString::number(aolib::text_color_to_wire(m.text_color)));
  c << qs(m.showname);
  c << QString::number(m.paired_charid);
  c << qs(m.paired_name);
  c << qs(m.paired_emote);
  c << QString("%1&%2").arg(m.offset.x).arg(m.offset.y);
  c << QString("%1&%2").arg(m.paired_offset.x).arg(m.paired_offset.y);
  c << QString::number(aolib::flip_to_wire(m.paired_flip));
  c << (m.noninterrupting_preanim ? "1" : "0");
  c << (m.sfx_looping ? "1" : "0");
  c << (m.screenshake ? "1" : "0");
  c << qs(m.frames_shake);
  c << qs(m.frames_realization);
  c << qs(m.frames_sfx);
  c << (m.additive ? "1" : "0");
  c << QString("%1|%2|%3").arg(qs(m.effect.name), qs(m.effect.folder), qs(m.effect.sound));
  c << extra("third_charid", "-1");
  c << extra("third_folder", "");
  c << extra("third_emote", "");
  c << extra("third_offset", "");
  c << extra("third_flip", "0");
  c << extra("video", "");
  return c;
}

// Headers that never went into demo recordings (matches the pre-aolib
// dispatch log_to_demo flags).
bool demo_log_skipped(const std::string &frame)
{
  static const QSet<QString> skipped = {
      "decryptor", "PN", "SI", "CharsCheck", "SM", "FM", "FA", "DONE",
      "ARUP", "IL", "MU", "UM", "BB", "KK", "KB", "BD", "CHECK", "AUTH",
      "FL",
  };
  std::string header;
  try {
    header = aolib::read_header(frame);
  } catch (...) {
    return false;
  }
  return skipped.contains(qs(header));
}

}  // namespace

void AOApplication::register_packet_handlers()
{
  kfo::AoBridge &bridge = net_manager->bridge();
  auto &s = bridge.session();

  // Every inbound frame is offered to the demo logger first, exactly like the
  // old dispatch (some headers never reach recordings).
  net_manager->set_raw_frame_hook([this](const std::string &frame) {
#ifdef DEBUG_NETWORK
    qDebug().noquote() << "R:" << qs(frame);
#endif
    if (!demo_log_skipped(frame))
      append_to_demofile(qs(frame));
  });

  // Widened JSON forms: spec fields decode typed, KFO-only values land in
  // extras (custom positions, unbound colours, PU types 4-7, name-only SC).
  bridge.set_on_kfo_ms([this](const aolib::MSToClient &m) {
    if (courtroom_constructed && courtroom_loaded)
      w_courtroom->chatmessage_enqueue(legacy_ms_contents(m));
  });
  bridge.set_on_kfo_pu([this](const aolib::PU &p) { handle_pu_packet(p); });
  bridge.set_on_kfo_sc([this](const aolib::SC &sc) { handle_sc_packet(sc); });

  // ---- handshake ----
  s.OnDecryptor([this](const aolib::decryptor &d) {
    // The JSON-mode notice reuses the decryptor header; aolib has already
    // switched the session's wire mode from it. Answering with another HI
    // gets the connection kicked for a repeated HDID, and resetting the
    // feature flags would drop what FL advertised earlier in the session.
    if (!kfo::is_handshake_decryptor(d))
      return;
    // default(legacy) values until FL announces the feature set
    yellow_text_supported = false;
    prezoom_supported = false;
    flipping_supported = false;
    custom_objection_supported = false;
    desk_mod_supported = false;
    evidence_supported = false;
    cccc_ic_supported = false;
    video_supported = false;
    arup_supported = false;
    casing_alerts_supported = false;
    modcall_reason_supported = false;
    looping_sfx_supported = false;
    additive_text_supported = false;
    effects_supported = false;
    y_offset_supported = false;

    aolib::HI hi;
    hi.hdid = get_hdid().toStdString();
    send_packet(hi);
  });

  s.OnID([this, &bridge](const aolib::IDToClient &id) {
    client_id = id.player_id;
    server_software = qs(id.software);

    net_manager->server_connected(true);

    aolib::IDToServer reply;
    reply.software = "AO2";
    reply.version =
        QString("%1.%2.%3")
            .arg(QString::number(get_release()), QString::number(get_major_version()),
                 QString::number(get_minor_version()))
            .toStdString();
    send_packet(reply);

    // Advertise aolib support: the server flips us to the JSON wire (which
    // carries the KFO features); legacy servers ignore this custom packet.
    bridge.send_custom("client_version",
                       {{"parts", {std::to_string(get_release()),
                                   std::to_string(get_major_version()),
                                   std::to_string(get_minor_version())}}});
  });

  s.OnCT([this](const aolib::CTToClient &ct) {
    if (!courtroom_constructed)
      return;
    w_courtroom->append_server_chatmessage(qs(ct.name), qs(ct.message),
                                           ct.is_from_server ? "1" : "0");
  });
  // Old KFO servers send KFO-shaped CT on Fanta (multiline messages, extra
  // slots); the lenient decoder feeds the same handler.
  bridge.set_on_kfo_ct([this](const aolib::CTToClient &ct) {
    if (!courtroom_constructed)
      return;
    w_courtroom->append_server_chatmessage(qs(ct.name), qs(ct.message),
                                           ct.is_from_server ? "1" : "0");
  });

  s.OnFL([this](const aolib::FL &fl) {
    yellow_text_supported = false;
    prezoom_supported = false;
    flipping_supported = false;
    custom_objection_supported = false;
    desk_mod_supported = false;
    evidence_supported = false;
    cccc_ic_supported = false;
    video_supported = false;
    arup_supported = false;
    casing_alerts_supported = false;
    modcall_reason_supported = false;
    looping_sfx_supported = false;
    additive_text_supported = false;
    effects_supported = false;
    expanded_desk_mods_supported = false;
    auth_packet_supported = false;
    triplex_supported = false;
    typing_timer_supported = false;

    QString features;
    for (const auto &f : fl.features)
      features += qs(f) + " ";
    const auto has = [&](const char *name) {
      return features.contains(name, Qt::CaseInsensitive);
    };
    if (has("yellowtext"))
      yellow_text_supported = true;
    if (has("prezoom"))
      prezoom_supported = true;
    if (has("flipping"))
      flipping_supported = true;
    if (has("customobjections"))
      custom_objection_supported = true;
    if (has("deskmod"))
      desk_mod_supported = true;
    if (has("evidence"))
      evidence_supported = true;
    if (has("cccc_ic_support"))
      cccc_ic_supported = true;
    if (has("arup"))
      arup_supported = true;
    if (has("casing_alerts"))
      casing_alerts_supported = true;
    if (has("modcall_reason"))
      modcall_reason_supported = true;
    if (has("looping_sfx"))
      looping_sfx_supported = true;
    if (has("additive"))
      additive_text_supported = true;
    if (has("effects"))
      effects_supported = true;
    if (has("y_offset"))
      y_offset_supported = true;
    if (has("expanded_desk_mods"))
      expanded_desk_mods_supported = true;
    if (has("auth_packet"))
      auth_packet_supported = true;
    if (has("triplex"))
      triplex_supported = true;
    if (has("typing_timer"))
      typing_timer_supported = true;
    if (has("video_support"))
      video_supported = true;
    Q_EMIT net_manager->server_ready();
  });  // ---- lobby / courtroom setup ----
  s.OnPN([this](const aolib::PN &pn) {
    if (!lobby_constructed)
      return;
    w_lobby->set_player_count(pn.player_count, pn.max_players);
    w_lobby->set_server_description(qs(pn.server_description));
  });

  s.OnSI([this](const aolib::SI &si) {
    if (!lobby_constructed)
      return;

    char_list_size = si.char_count;
    evidence_list_size = si.evi_count;
    music_list_size = si.mus_count;

    if (char_list_size < 0 || evidence_list_size < 0 || music_list_size < 0)
      return;

    loaded_chars = 0;
    loaded_evidence = 0;
    loaded_music = 0;
    generated_chars = 0;

    destruct_courtroom();
    construct_courtroom();

    courtroom_loaded = false;

    int selected_server = w_lobby->get_selected_server();
    QString server_address = "", server_name = "";
    switch (w_lobby->pageSelected()) {
    case 0:
      if (selected_server >= 0 && selected_server < server_list.size()) {
        auto info = server_list.at(selected_server);
        server_name = info.name;
        server_address =
            QString("%1:%2").arg(info.ip, QString::number(info.port));
        window_title = server_name;
      }
      break;
    case 1: {
      QVector<server_type> favorite_list = Options::getInstance().favorites();
      if (selected_server >= 0 && selected_server < favorite_list.size()) {
        auto info = favorite_list.at(selected_server);
        server_name = info.name;
        server_address =
            QString("%1:%2").arg(info.ip, QString::number(info.port));
        window_title = server_name;
      }
    } break;
    case 2:
      window_title = "Local Demo Recording";
      break;
    default:
      break;
    }

    if (courtroom_constructed)
      w_courtroom->set_window_title(window_title);

    send_packet(aolib::RC{});

    // Remove any characters not accepted in folder names for the server_name
    // here
    if (Options::getInstance().logToDemoFileEnabled() &&
        server_name != "Demo playback") {
      this->log_filename = QDateTime::currentDateTime().toUTC().toString(
          "'logs/" + server_name.remove(QRegularExpression("[\\\\/:*?\"<>|\']")) +
          "/'yyyy-MM-dd hh-mm-ss t'.log'");
      this->write_to_file("Joined server " + server_name +
                              " hosted on address " + server_address + " on " +
                              QDateTime::currentDateTime().toUTC().toString(),
                          log_filename, true);
    } else
      this->log_filename = "";

    QCryptographicHash hash(QCryptographicHash::Algorithm::Sha256);
    hash.addData(server_address.toUtf8());
    if (Options::getInstance().discordEnabled())
      discord->state_server(server_name.toStdString(),
                            hash.result().toBase64().toStdString());
  });

  s.OnCharsCheck([this](const aolib::CharsCheck &cc) {
    if (!courtroom_constructed)
      return;
    for (std::size_t n_char = 0; n_char < cc.taken.size(); ++n_char) {
      w_courtroom->set_taken(int(n_char),
                             cc.taken[n_char] == aolib::CharAvailability::taken);
    }
  });

  // SC arrives typed on Fanta and via the widened-JSON hook.
  s.OnSC([this](const aolib::SC &sc) { handle_sc_packet(sc); });

  s.OnSM([this](const aolib::SM &sm) {
    if (!courtroom_constructed || courtroom_loaded)
      return;

    bool musics_time = false;
    int areas = 0;

    for (const auto &item : sm.music_list) {
      ++loaded_music;
      const QString name = qs(item.name);
      if (musics_time) {
        w_courtroom->append_music(name);
      } else {
        if (name.endsWith(".wav") || name.endsWith(".mp3") ||
            name.endsWith(".mp4") || name.endsWith(".ogg") ||
            name.endsWith(".opus")) {
          musics_time = true;
          w_courtroom->fix_last_area();
          w_courtroom->append_music(name);
          areas--;
        } else {
          w_courtroom->append_area(name);
          areas++;
        }
      }
    }

    for (int area_n = 0; area_n < areas; area_n++) {
      w_courtroom->arup_append(0, "Unknown", "Unknown", "Unknown");
    }

    send_packet(aolib::RD{});
  });

  s.OnFM([this](const aolib::FM &fm) {
    if (!courtroom_constructed)
      return;

    w_courtroom->clear_music();

    for (const auto &item : fm.music_list) {
      w_courtroom->append_music(qs(item.name));
    }

    w_courtroom->list_music();
  });

  s.OnDONE([this](const aolib::DONE &) {
    if (!courtroom_constructed)
      return;

    w_courtroom->character_loading_finished();
    w_courtroom->done_received();

    courtroom_loaded = true;

    destruct_lobby();
  });

  s.OnBN([this](const aolib::BN &bn) {
    if (!courtroom_constructed || bn.background.empty())
      return;

    // KFO overlay/mode ride JSON extras (Fanta stays spec).
    bool has_mode = false;
    int mode = 0;
    if (bn.extras.is_object()) {
      if (bn.extras.contains("overlay"))
        w_courtroom->server_overlay = qs(bn.extras["overlay"].get<std::string>());
      if (bn.extras.contains("mode")) {
        has_mode = true;
        mode = bn.extras["mode"].get<int>();
      }
    }

    // mode: 0 = after the next IC message, 1 = immediately (clear),
    //       2 = immediately (no clear), 3 = overlay now, bg after IC.
    const bool shouldShowImmediately = !has_mode || mode == 1;

    if (shouldShowImmediately && !bn.position.empty()) {
      w_courtroom->set_side(qs(bn.position));
    }

    w_courtroom->set_background(qs(bn.background), shouldShowImmediately);
  });

  s.OnSP([this](const aolib::SP &sp) {
    if (!courtroom_constructed)
      return;
    w_courtroom->set_side(qs(aolib::side_to_string(sp.side)));
  });

  s.OnPV([this](const aolib::PV &pv) {
    if (!courtroom_constructed)
      return;
    // player_id and "CID" are unused (matching tsuserver3 behaviour).
    w_courtroom->enter_courtroom();
    w_courtroom->set_courtroom_size();
    w_courtroom->update_character(pv.char_id);
    w_courtroom->search_download_file("1");
  });

  s.OnMS([this](const aolib::MSToClient &m) {
    if (courtroom_constructed && courtroom_loaded)
      w_courtroom->chatmessage_enqueue(legacy_ms_contents(m));
  });  s.OnMC([this](const aolib::MCToClient &mc) {
    if (courtroom_constructed && courtroom_loaded) {
      QStringList contents;
      contents << qs(mc.name);
      contents << QString::number(mc.char_id);
      contents << qs(mc.showname);
      contents << (mc.looping ? "1" : "0");
      // KFO /sfx rides channel 3 through JSON extras; spec channels map
      // to the music player channel list.
      int channel = aolib::music_channel_to_wire(mc.channel);
      if (mc.extras.is_object() && mc.extras.contains("channel_raw"))
        channel = mc.extras["channel_raw"].get<int>();
      contents << QString::number(channel);
      const int flags = (mc.effects.fade_in ? 1 : 0) |
                        (mc.effects.fade_out ? 2 : 0) |
                        (mc.effects.sync_position ? 4 : 0);
      contents << QString::number(flags);
      w_courtroom->handle_song(&contents);
    }
  });
  // Old KFO servers send the raw /sfx channel on Fanta; the lenient decoder
  // feeds the same handler with channel_raw in extras.
  bridge.set_on_kfo_mc([this](const aolib::MCToClient &mc) {
    if (courtroom_constructed && courtroom_loaded) {
      QStringList contents;
      contents << qs(mc.name);
      contents << QString::number(mc.char_id);
      contents << qs(mc.showname);
      contents << (mc.looping ? "1" : "0");
      int channel = aolib::music_channel_to_wire(mc.channel);
      if (mc.extras.is_object() && mc.extras.contains("channel_raw"))
        channel = mc.extras["channel_raw"].get<int>();
      contents << QString::number(channel);
      const int flags = (mc.effects.fade_in ? 1 : 0) |
                        (mc.effects.fade_out ? 2 : 0) |
                        (mc.effects.sync_position ? 4 : 0);
      contents << QString::number(flags);
      w_courtroom->handle_song(&contents);
    }
  });

  s.OnRT([this](const aolib::RTToClient &rt) {
    if (!courtroom_constructed)
      return;
    // Legacy client UI pair: (animation name, variant index).
    QString name;
    int index = 0;
    switch (rt.animation) {
    case aolib::RTAnimation::witness_testimony:
      name = "testimony1";
      break;
    case aolib::RTAnimation::end_animation:
      name = "testimony1";
      index = 1;
      break;
    case aolib::RTAnimation::cross_examination:
      name = "testimony2";
      break;
    case aolib::RTAnimation::not_guilty:
      name = "judgeruling";
      break;
    case aolib::RTAnimation::guilty:
      name = "judgeruling";
      index = 1;
      break;
    default:
      name = qs(rt.name);
      break;
    }
    w_courtroom->handle_wtce(name, index);
  });

  s.OnHP([this](const aolib::HPToClient &hp) {
    if (courtroom_constructed)
      w_courtroom->set_hp_bar(aolib::penalty_bar_to_wire(hp.bar), hp.value);
  });

  s.OnLE([this](const aolib::LE &le) {
    if (courtroom_constructed) {
      QVector<evi_type> f_evi_list;
      for (const auto &item : le.evidence) {
        evi_type f_evi;
        f_evi.name = qs(item.name);
        f_evi.description = qs(item.description);
        f_evi.image = qs(item.image);
        f_evi_list.append(f_evi);
      }
      w_courtroom->set_evidence_list(f_evi_list);
    }
  });

  s.OnARUP([this](const aolib::ARUP &arup) {
    if (courtroom_constructed && !arup.update_data.empty()) {
      const int arup_type = aolib::area_update_type_to_wire(arup.update_type);
      for (int n_element = 1; n_element < int(arup.update_data.size()); n_element++) {
        w_courtroom->arup_modify(arup_type, n_element - 1,
                                 qs(arup.update_data[n_element]));
      }
      w_courtroom->list_areas();
    }
  });

  s.OnBB([this](const aolib::BB &bb) {
    if (courtroom_constructed && !bb.message.empty())
      call_notice(qs(bb.message), 0);
  });

  s.OnKK([this](const aolib::KK &kk) {
    if (courtroom_constructed && !kk.reason.empty()) {
      call_notice(tr("You have been kicked from the server.\nReason: %1")
                      .arg(qs(kk.reason)));
      construct_lobby();
      destruct_courtroom();
    }
  });

  s.OnKB([this](const aolib::KB &kb) {
    if (courtroom_constructed && !kb.reason.empty()) {
      call_notice(tr("You have been banned from the server.\nReason: %1")
                      .arg(qs(kb.reason)));
      construct_lobby();
      destruct_courtroom();
    }
  });

  s.OnBD([this](const aolib::BD &bd) {
    if (!bd.reason.empty())
      call_notice(tr("You are banned on this server.\nReason: %1")
                      .arg(qs(bd.reason)));
  });

  s.OnZZ([this](const aolib::ZZToClient &zz) {
    if (courtroom_constructed && !zz.reason.empty())
      w_courtroom->mod_called(qs(zz.reason));
  });

  s.OnTI([this](const aolib::TI &ti) {
    if (!courtroom_constructed)
      return;
    const int id = ti.timer_id;
    const int type = int(aolib::timer_command_to_wire(ti.command));

    if (type == 0 || type == 1) {
      qint64 timer_value = ti.time;
      if (timer_value > 0) {
        if (type == 0) {
          timer_value -= latency / 2;
          w_courtroom->start_clock(id, timer_value);
        } else {
          w_courtroom->pause_clock(id);
          w_courtroom->set_clock(id, timer_value);
        }
      } else {
        w_courtroom->stop_clock(id);
      }
    } else if (type == 2)
      w_courtroom->set_clock_visibility(id, true);
    else if (type == 3)
      w_courtroom->set_clock_visibility(id, false);
  });

  s.OnCHECK([this](const aolib::CHECK &) {
    // Liveness and latency are measured in NetworkManager so they also work
    // before a courtroom exists and while the connection is still recovering.
    qint64 ping_time = net_manager->last_ping_latency();
    qDebug() << "ping:" << ping_time;
    if (ping_time != -1)
      latency = ping_time;
  });

  s.OnST([this](const aolib::ST &st) {
    if (!courtroom_constructed || st.subtheme.empty())
      return;
    subtheme = qs(st.subtheme);

    // Check if we have subthemes set to "server"
    if (Options::getInstance().settingsSubTheme().toLower() != "server")
      return;

    if (st.reload && Options::getInstance().serverSubTheme() != subtheme) {
      Options::getInstance().setServerSubTheme(subtheme);
      w_courtroom->on_reload_theme_clicked();
    }
  });

  s.OnAUTH([this](const aolib::AUTH &auth) {
    if (!courtroom_constructed || !auth_packet_supported)
      return;
    w_courtroom->on_authentication_state_received(
        int(aolib::auth_state_to_wire(auth.auth_state)));
  });

  s.OnJD([this](const aolib::JD &jd) {
    if (!courtroom_constructed)
      return;
    Courtroom::JudgeState state;
    switch (jd.state) {
    case aolib::JudgeState::shown:
      state = Courtroom::SHOW_CONTROLS;
      break;
    case aolib::JudgeState::hidden:
      state = Courtroom::HIDE_CONTROLS;
      break;
    default:
      state = Courtroom::POS_DEPENDENT;
      break;
    }
    w_courtroom->set_judge_state(state);
    if (w_courtroom->get_judge_state() != Courtroom::POS_DEPENDENT) {
      w_courtroom->show_judge_controls(w_courtroom->get_judge_state() ==
                                       Courtroom::SHOW_CONTROLS);
    } else {
      w_courtroom->set_judge_buttons();
    }
  });

  s.OnASS([this](const aolib::ASS &ass) {
    QUrl t_asset_url = QUrl::fromPercentEncoding(qs(ass.asset_url).toUtf8());
    if (t_asset_url.isValid())
      asset_url = t_asset_url.toString();
  });

  s.OnPR([this](const aolib::PR &pr) {
    if (!courtroom_constructed)
      return;
    PlayerRegister update{pr.id, pr.type == aolib::PlayerListUpdate::add
                                     ? PlayerRegister::ADD_PLAYER
                                     : PlayerRegister::REMOVE_PLAYER};
    w_courtroom->playerList()->registerPlayer(update);
  });  // ---- KFO custom packets (registered in aolib_core, JSON-synced with the
  // server) ----
  s.on_custom("TT", [this](std::any p) {
    if (!courtroom_constructed)
      return;
    const auto j = std::any_cast<nlohmann::json>(p);
    const int tt_state = j.value("state", 0);
    const QString tt_char = qs(j.value("char_name", ""));
    const QString tt_button = qs(j.value("emote", ""));

    if (!file_exists(w_courtroom->get_char_path(tt_char, "char_icon")) &&
        !tt_button.isEmpty()) {
      w_courtroom->current_icon_path =
          w_courtroom->get_button_path(tt_char, tt_button);
    } else {
      w_courtroom->current_icon_path =
          w_courtroom->get_char_path(tt_char, "char_icon");
    }
    w_courtroom->typing_signal(tt_state);
  });

  s.on_custom("CU", [this](std::any p) {
    if (!courtroom_constructed)
      return;
    const auto j = std::any_cast<nlohmann::json>(p);
    const int cu_authority = j.value("authority", -1);
    const int cu_action = j.value("action", -1);
    const QString cu_name = qs(j.value("char_name", ""));
    const QString cu_link =
        QUrl::fromPercentEncoding(qs(j.value("link", "")).toUtf8());

    TableData dl_table;

    if (cu_authority == 1) {
      dl_table = Options::getInstance().downloadManager();
    } else if (cu_authority == 0) {
      dl_table = Options::getInstance().serverDownloadManager();
    } else {
      qDebug() << "Invalid CU packet format!";
      return;
    }

    QStringList newRow;
    newRow.append(cu_link);

    if (cu_action == 1) {
      if (!cu_name.isEmpty() && !cu_link.isEmpty()) {
        bool entryExists = false;
        for (int i = 0; i < dl_table.rows.size(); i++) {
          const QStringList &row = dl_table.rows.at(i);
          if (row.size() > 0 && row.at(0) == cu_link &&
              dl_table.headers.at(i) == cu_name) {
            entryExists = true;
            break;
          }
        }
        if (!entryExists) {
          dl_table.headers.append(cu_name);
          dl_table.rows.append(newRow);
        }
      } else {
        qDebug() << "Invalid Add entry data!";
      }
    } else if (cu_action == 0) {
      if (!cu_name.isEmpty() && !cu_link.isEmpty()) {
        for (int i = 0; i < dl_table.rows.size(); i++) {
          const QStringList &row = dl_table.rows.at(i);
          if (row.size() > 0 && row.at(0) == cu_link &&
              dl_table.headers.at(i) == cu_name) {
            dl_table.rows.removeAt(i);
            dl_table.headers.removeAt(i);
            break;
          }
        }
      } else {
        qDebug() << "Invalid Delete entry data!";
      }
    } else if (cu_action == 2) {
      dl_table.headers.clear();
      dl_table.rows.clear();
    } else {
      qDebug() << "Invalid cu_action value!";
    }

    if (cu_authority == 1) {
      Options::getInstance().setDownloadManager(dl_table);
    } else {
      Options::getInstance().setServerDownloadManager(dl_table);
    }
    qDebug() << cu_name << " | " << cu_link;
  });

  s.on_custom("SD", [this](std::any p) {
    if (!courtroom_constructed)
      return;
    const auto j = std::any_cast<nlohmann::json>(p);
    QStringList positions;
    for (const auto &pos : j.value("positions", nlohmann::json::array()))
      positions << qs(pos.get<std::string>());
    w_courtroom->set_pos_dropdown(positions);
  });

  s.OnFA([this](const aolib::FA &fa) {
    if (!courtroom_constructed)
      return;
    w_courtroom->clear_areas();
    w_courtroom->arup_clear();
    for (const auto &area : fa.areas) {
      w_courtroom->append_area(qs(area));
      w_courtroom->arup_append(0, "Unknown", "Unknown", "Unknown");
    }
    w_courtroom->list_areas();
  });

  s.on_custom("TF", [this](std::any p) {
    if (!courtroom_constructed)
      return;
    const auto j = std::any_cast<nlohmann::json>(p);
    const int id = j.value("timer_id", 0);
    const QString time_format = qs(j.value("format", ""));
    qint64 timer_value = 0;
    if (j.contains("time"))
      timer_value = qint64(j["time"].get<double>());
    w_courtroom->format_clock(id, time_format, timer_value);
  });

  s.on_custom("TIN", [this](std::any p) {
    if (!courtroom_constructed)
      return;
    const auto j = std::any_cast<nlohmann::json>(p);
    const int id = j.value("timer_id", 0);
    qint64 timer_interval = 0;
    if (j.contains("interval"))
      timer_interval = qint64(j["interval"].get<double>());
    w_courtroom->interval_clock(id, timer_interval);
  });

  // Registered KFO headers the client has no UI for (yet): accepted so they
  // decode cleanly instead of hitting the unknown-header hook.
  for (const char *noop : {"MM", "GM", "TOD", "LP", "JSN", "LIST_REASON",
                           "client_version", "area_ambient", "joined_area",
                           "ackMS", "TST", "TSR", "TR", "TP", "TSS", "TSF"}) {
    s.on_custom(noop, [](std::any) {});
  }
}

void AOApplication::handle_sc_packet(const aolib::SC &sc)
{
  if (!courtroom_constructed)
    return;
  w_courtroom->clear_chars();
  w_courtroom->clear_mute();
  for (const auto &row : sc.char_data) {
    char_type f_char;
    f_char.name = qs(row.name);
    f_char.category = qs(row.desc);
    f_char.taken = false;
    w_courtroom->append_char(f_char);
  }

  if (!courtroom_loaded)
    send_packet(aolib::RM{});
  else
    w_courtroom->character_loading_finished();
}

void AOApplication::handle_pu_packet(const aolib::PU &pu)
{
  if (!courtroom_constructed)
    return;

  // Spec types map onto the player list DATA_TYPE order; KFO update types
  // "4"-"7" (desc, format, commands, category name) arrive in extras.
  int type = aolib::player_data_type_to_wire(pu.type);
  if (pu.extras.is_object() && pu.extras.contains("type")) {
    const auto &raw = pu.extras["type"];
    if (raw.is_string()) {
      bool ok = false;
      const int n = qs(raw.get<std::string>()).toInt(&ok);
      if (ok)
        type = n;
    }
  }

  PlayerUpdate update{pu.id, PlayerUpdate::DATA_TYPE(type), qs(pu.data)};
  w_courtroom->playerList()->updatePlayer(update);
}