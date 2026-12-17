// End-to-end session simulation without Qt: the real client wire layer
// (kfo::AoBridge with the KFO registry) on one side, a mimic of KFO-Server's
// aoprotocol on the other. Frames cross between them through byte buffers
// and are framed like the TCP transports: Fanta ends at '#%', JSON at a
// newline, and each side's write hook terminates its own JSON frames
// (server _write_wire, client NetworkManager).
//
// The mimic server reproduces the handshake that matters for KFO features:
// decryptor#NOENCRYPT#% -> HI -> ID + PN -> (client) ID reply + client_version
// -> FL + JSON flip announced by a decryptor with value "JSON". It also
// enforces aoprotocol.net_cmd_hi's duplicate-HI kick, so a client that
// re-handshakes on the JSON notice fails here instead of on a live server.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <any>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "aolib/aolib.hpp"
#include "network/aolib_core.h"

using namespace kfo;

namespace {

// The feature list tsuserver.py advertises in FL.
const std::vector<std::string> kServerFeatures = {
    "yellowtext", "customobjections", "prezoom", "flipping", "fastloading",
    "noencryption", "deskmod", "evidence", "modcall_reason", "cccc_ic_support",
    "casing_alerts", "arup", "looping_sfx", "additive", "effects",
    "expanded_desk_mods", "y_offset", "triplex", "typing_timer", "video_support",
};

// Every KFO-only header registered by register_kfo_packets().
const std::vector<std::string> kCustomHeaders = {
    "TT", "MM", "GM", "TOD", "LP", "JSN", "LIST_REASON", "client_version",
    "area_ambient", "TST", "TSR", "TR", "TP", "TSS", "TSF", "TIN", "TF",
    "ackMS", "joined_area", "PW", "CU", "SD",
};

struct Sim {
    // Wire bytes not yet consumed by the other side.
    std::string c2s;
    std::string s2c;

    // Every frame each side wrote, in order.
    std::vector<std::string> client_wire;
    std::vector<std::string> server_wire;

    // Client-side observations.
    int hi_count = 0;
    std::vector<std::string> fl_features;
    bool si_seen = false;
    aolib::SI si;
    bool ms_in_seen = false;
    aolib::MSToClient ms_in;
    bool pu_in_seen = false;
    aolib::PU pu_in;
    bool sc_in_seen = false;
    aolib::SC sc_in;
    std::string kb_reason;
    std::map<std::string, nlohmann::json> client_custom;

    // Server-side observations.
    bool server_kicked = false;
    bool hdid_seen = false;
    std::string hdid;
    std::string client_software;
    bool askchaa_seen = false;
    std::vector<aolib::MSToServer> server_ms;
    std::map<std::string, nlohmann::json> server_custom;

    aolib::ClientSession server;
    kfo::AoBridge bridge;

    Sim() : server(make_server_cfg()), bridge(make_bridge_writer()) {
        install_client_handlers();
        install_server_handlers();
    }

    aolib::SessionConfig make_server_cfg() {
        aolib::SessionConfig cfg;
        cfg.send = [this](const std::string& wire) {
            std::string w = wire;
            // ClientManager._write_wire: JSON frames are newline-terminated.
            if (server.json_mode() && !w.empty() && w.back() != '\n')
                w += '\n';
            server_wire.push_back(w);
            s2c += w;
        };
        return cfg;
    }

    std::function<void(std::string)> make_bridge_writer() {
        return [this](std::string wire) {
            // NetworkManager's write hook.
            if (!wire.empty() && wire.front() == '{' && wire.back() != '\n')
                wire += '\n';
            client_wire.push_back(wire);
            c2s += wire;
        };
    }

    // ------------------------------------------------------------------ client

    void install_client_handlers() {
        auto& s = bridge.session();
        s.OnDecryptor([this](const aolib::decryptor& d) {
            // packet_distribution.cpp: only the opening decryptor handshakes;
            // the JSON-mode notice must not answer with another HI.
            if (!is_handshake_decryptor(d))
                return;
            ++hi_count;
            aolib::HI hi;
            hi.hdid = "hdid-value";
            bridge.send(hi);
        });
        s.OnID([this](const aolib::IDToClient&) {
            aolib::IDToServer reply;
            reply.software = "AO2";
            reply.version = "2.11.0";
            bridge.send(reply);
            bridge.send_custom("client_version", {{"parts", {"2", "11", "0"}}});
        });
        s.OnFL([this](const aolib::FL& fl) { fl_features = fl.features; });
        s.OnSI([this](const aolib::SI& pkt) {
            si = pkt;
            si_seen = true;
        });
        s.OnKB([this](const aolib::KB& kb) { kb_reason = kb.reason; });
        bridge.set_on_kfo_ms([this](const aolib::MSToClient& m) {
            ms_in = m;
            ms_in_seen = true;
        });
        bridge.set_on_kfo_pu([this](const aolib::PU& p) {
            pu_in = p;
            pu_in_seen = true;
        });
        bridge.set_on_kfo_sc([this](const aolib::SC& sc) {
            sc_in = sc;
            sc_in_seen = true;
        });
        for (const auto& h : kCustomHeaders) {
            s.on_custom(h, [this, h](std::any p) {
                client_custom[h] = std::any_cast<nlohmann::json>(p);
            });
        }
    }

    // ------------------------------------------------------------------ server

    void install_server_handlers() {
        server.OnHI([this](const aolib::HI& hi) {
            if (hdid_seen) {
                // aoprotocol.net_cmd_hi: a second HI on one connection is a kick.
                server_kicked = true;
                kb_reason = "Your HDID was sent a second time by your client.";
                return;
            }
            hdid_seen = true;
            hdid = hi.hdid;
            aolib::IDToClient id;
            id.player_id = 1;
            id.software = "KFO";
            id.version = "2.11.0";
            server.SendID(id);
            aolib::PN pn;
            pn.player_count = 1;
            pn.max_players = 16;
            server.SendPN(pn);
        });
        server.OnID([this](const aolib::IDToServer& id) {
            client_software = id.software;
            aolib::FL fl;
            fl.features = kServerFeatures;
            server.SendFL(fl);
        });
        server.OnAskchaa([this](const aolib::askchaa&) {
            askchaa_seen = true;
            aolib::SI s;
            s.char_count = 2;
            s.evi_count = 0;
            s.mus_count = 0;
            server.SendSI(s);
        });
        server.OnMS([this](const aolib::MSToServer& ms) { server_ms.push_back(ms); });
        for (const auto& h : kCustomHeaders) {
            server.on_custom(h, [this, h](std::any p) {
                server_custom[h] = std::any_cast<nlohmann::json>(p);
            });
        }
        // aoprotocol.net_cmd_client_version: flip the wire and announce the
        // switch with a decryptor whose value is "JSON".
        server.on_custom("client_version", [this](std::any p) {
            server_custom["client_version"] = std::any_cast<nlohmann::json>(p);
            server.set_json_mode(true);
            aolib::decryptor notice;
            notice.value = "JSON";
            server.SendDecryptor(notice);
        });
    }

    // -------------------------------------------------------------------- wire

    // connection_made: the server opens with decryptor#NOENCRYPT#%.
    void connect() {
        aolib::decryptor d;
        d.value = "NOENCRYPT";
        server.SendDecryptor(d);
    }

    // Move every complete frame across, until both directions are quiet.
    void pump() {
        for (;;) {
            bool moved = false;
            for (auto& f : AoBridge::extract_frames(c2s)) {
                server.receive(f);
                moved = true;
            }
            for (auto& f : AoBridge::extract_frames(s2c)) {
                bridge.feed(f);
                moved = true;
            }
            if (!moved)
                break;
        }
    }

    // One complete frame the server transport would deliver as-is (used for
    // KFO-widened JSON the typed structs cannot express, e.g. PU types 4-7).
    void send_raw_to_client(const std::string& frame) {
        std::string w = frame;
        if (server.json_mode() && !w.empty() && w.back() != '\n')
            w += '\n';
        server_wire.push_back(w);
        s2c += w;
    }

    // A frame arriving from a misbehaving client.
    void inject_client_frame(const std::string& frame) {
        client_wire.push_back(frame);
        c2s += frame;
    }
};

}  // namespace

TEST_CASE("mimic KFO client joins a mimic KFO server over the JSON wire") {
    Sim sim;
    sim.connect();
    sim.pump();

    // Exactly one handshake: HI went out once and was answered with ID + PN.
    CHECK(sim.hi_count == 1);
    REQUIRE(sim.hdid_seen);
    CHECK(sim.hdid == "hdid-value");
    CHECK(sim.client_software == "AO2");

    // The server advertised the KFO feature set, and client_version flipped
    // both sides to JSON.
    REQUIRE(sim.fl_features == kServerFeatures);
    CHECK(sim.bridge.json_mode());
    CHECK(sim.server.json_mode());
    CHECK(!sim.server_kicked);
    CHECK(sim.kb_reason.empty());
    CHECK(sim.hi_count == 1);  // the JSON notice did not re-handshake

    // The flip is announced exactly like net_cmd_client_version does: a
    // JSON-encoded decryptor carrying value "JSON".
    REQUIRE(!sim.server_wire.empty());
    CHECK(sim.server_wire.back() ==
          "{\"$header\":\"decryptor\",\"value\":\"JSON\"}\n");

    // Post-join lobby traffic is JSON: askchaa -> SI round trip.
    aolib::askchaa ac;
    sim.bridge.send(ac);
    sim.pump();
    CHECK(sim.askchaa_seen);
    REQUIRE(sim.si_seen);
    CHECK(sim.si.char_count == 2);
    REQUIRE(!sim.client_wire.empty());
    CHECK(sim.client_wire.back() == "{\"$header\":\"askchaa\"}\n");
}

TEST_CASE("a repeated HI is kicked by the mimic server like aoprotocol") {
    // Negative control: proves the kick path exists, so the single-HI
    // assertion in the join test is meaningful.
    Sim sim;
    sim.connect();
    sim.pump();
    REQUIRE(sim.hdid_seen);
    CHECK(!sim.server_kicked);

    sim.inject_client_frame("HI#hdid-value#%");
    sim.pump();
    CHECK(sim.server_kicked);
    CHECK(sim.kb_reason == "Your HDID was sent a second time by your client.");
}

TEST_CASE("every KFO custom packet crosses the JSON wire both ways") {
    Sim sim;
    sim.connect();
    sim.pump();
    REQUIRE(sim.bridge.json_mode());
    REQUIRE(sim.server.json_mode());

    const std::vector<std::pair<std::string, nlohmann::json>> cases = {
        {"TT", nlohmann::json{{"state", 1}, {"char_name", "Phoenix"}, {"emote", "normal"}}},
        {"MM", nlohmann::json{{"mode", 2}}},
        {"GM", nlohmann::json{{"subtheme", "Classic"}}},
        {"TOD", nlohmann::json{{"time", "12:00"}}},
        {"LP", nlohmann::json{{"entries", {"Phoenix", "Edgeworth"}}}},
        {"JSN", nlohmann::json{{"data", "{\"foo\":1}"}}},
        {"LIST_REASON", nlohmann::json{{"reason", 1}, {"description", "Spam"}}},
        {"client_version", nlohmann::json{{"parts", {"2", "11", "0"}}}},
        {"area_ambient", nlohmann::json{{"path", "sounds/rain.opus"}}},
        {"TST", nlohmann::json{{"timer_id", 1}, {"time", 30.0}}},
        {"TSR", nlohmann::json{{"timer_id", 1}, {"format", "COUNTDOWN"}}},
        {"TR", nlohmann::json{{"timer_id", 1}}},
        {"TP", nlohmann::json{{"timer_id", 1}}},
        {"TSS", nlohmann::json{{"timer_id", 1}, {"step_length", 5.0}}},
        {"TSF", nlohmann::json{{"timer_id", 1}, {"interval", 2.0}}},
        {"TIN", nlohmann::json{{"timer_id", 1}, {"interval", 1.5}}},
        {"TF", nlohmann::json{{"timer_id", 1}, {"format", "STOPWATCH"}, {"time", 42.0}}},
        {"ackMS", nlohmann::json::object()},
        {"joined_area", nlohmann::json::object()},
        {"PW", nlohmann::json{{"password", "hunter2"}}},
        {"CU", nlohmann::json{{"authority", 1}, {"action", 1},
                              {"char_name", "Phoenix"}, {"link", "http://x"}}},
        {"SD", nlohmann::json{{"positions", {"wit", "def"}}}},
    };

    // Decoded custom packets carry their wire header; the payload is the rest.
    const auto body = [](nlohmann::json j) {
        if (j.is_object())
            j.erase("$header");
        return j;
    };

    for (const auto& [header, payload] : cases) {
        // Server -> client.
        sim.server.send_custom(header, payload);
        sim.pump();
        REQUIRE(sim.client_custom.count(header) == 1);
        CHECK(body(sim.client_custom[header]) == payload);

        // Client -> server.
        sim.bridge.send_custom(header, payload);
        sim.pump();
        REQUIRE(sim.server_custom.count(header) == 1);
        CHECK(body(sim.server_custom[header]) == payload);

        // A repeated client_version notice never re-handshakes.
        CHECK(sim.hi_count == 1);
        CHECK(!sim.server_kicked);
    }
}

TEST_CASE("KFO-widened spec packets keep their extras across the JSON wire") {
    Sim sim;
    sim.connect();
    sim.pump();
    REQUIRE(sim.bridge.json_mode());

    // Server -> client: MS with the triplex/video extras.
    aolib::MSToClient ms;
    ms.character = "Edgeworth";
    ms.emote = "point";
    ms.message = "Objection!";
    ms.side = aolib::Side::pro;
    ms.char_id = 2;
    ms.extras = {{"third_charid", 2}, {"third_folder", "Edgeworth"},
                 {"third_emote", "point"}, {"third_offset", "10&-10"},
                 {"third_flip", "1"}, {"video", "vid.mp4"}};
    sim.server.SendMS(ms);
    sim.pump();
    REQUIRE(sim.ms_in_seen);
    CHECK(sim.ms_in.character == "Edgeworth");
    CHECK(sim.ms_in.message == "Objection!");
    CHECK(sim.ms_in.extras["third_charid"] == 2);
    CHECK(sim.ms_in.extras["third_emote"] == "point");
    CHECK(sim.ms_in.extras["video"] == "vid.mp4");

    // Server -> client: PU with a KFO update type beyond the spec's 0-3.
    sim.send_raw_to_client(
        "{\"$header\":\"PU\",\"id\":7,\"type\":\"4\",\"data\":\"The Judge\"}");
    sim.pump();
    REQUIRE(sim.pu_in_seen);
    CHECK(sim.pu_in.id == 7);
    CHECK(sim.pu_in.data == "The Judge");
    CHECK(sim.pu_in.extras["type"] == "4");

    // Server -> client: SC with a name-only row.
    sim.send_raw_to_client(
        "{\"$header\":\"SC\",\"char_data\":["
        "{\"name\":\"Phoenix\",\"desc\":\"d\",\"evidence\":\"e\"},"
        "{\"name\":\"Edgeworth\"}]}");
    sim.pump();
    REQUIRE(sim.sc_in_seen);
    REQUIRE(sim.sc_in.char_data.size() == 2);
    CHECK(sim.sc_in.char_data[0].name == "Phoenix");
    CHECK(sim.sc_in.extras["names_only"] == nlohmann::json::array({"Edgeworth"}));

    // Client -> server: MS with extras reaches the server typed decode, and
    // the raw wire is JSON carrying the extras.
    aolib::MSToServer to_server;
    to_server.character = "Phoenix";
    to_server.emote = "normal";
    to_server.message = "Take that!";
    to_server.side = aolib::Side::def;
    to_server.char_id = 0;
    to_server.extras = {{"third_charid", 3}, {"third_emote", "point"},
                        {"video", "vid.mp4"}};
    sim.bridge.send(to_server);
    sim.pump();
    REQUIRE(sim.server_ms.size() == 1);
    CHECK(sim.server_ms[0].message == "Take that!");
    CHECK(sim.server_ms[0].extras["third_charid"] == 3);
    CHECK(sim.server_ms[0].extras["video"] == "vid.mp4");

    REQUIRE(!sim.client_wire.empty());
    const auto wire = nlohmann::json::parse(sim.client_wire.back());
    CHECK(wire["$header"] == "MS");
    CHECK(wire["third_charid"] == 3);
}
