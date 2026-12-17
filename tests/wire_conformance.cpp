#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "aolib/aolib.hpp"
#include "network/aolib_core.h"

using namespace kfo;

namespace {

// The aolib conformance vectors live in the vendored submodule. The suite may
// run from the repo root, the build dir or the cpp dir, so try each layout.
std::string read_vectors() {
    const char* candidates[] = {
        "vectors.json",
        "lib/aolib/conformance/vectors.json",
        "../lib/aolib/conformance/vectors.json",
        "../../lib/aolib/conformance/vectors.json",
        "../../../lib/aolib/conformance/vectors.json",
    };
    for (const char* c : candidates) {
        std::ifstream f(c);
        if (f.good()) return std::string(std::istreambuf_iterator<char>(f), {});
    }
    return "";
}


}  // namespace

TEST_CASE("aolib conformance: every spec vector round-trips byte-identically") {
    const std::string raw = read_vectors();
    REQUIRE(raw.size() > 0);
    const auto vectors = nlohmann::ordered_json::parse(raw);
    int checked = 0;
    for (const auto& v : vectors) {
        const std::string fanta = v["fanta"];
        const std::string json = v["json"].dump();
        if (v["receiver"] == "client") {
            const auto from_fanta = aolib::decode_to_client(fanta, aolib::WireMode::fanta);
            const auto from_json = aolib::decode_to_client(json, aolib::WireMode::json);
            CHECK(aolib::encode_decoded(from_fanta, aolib::WireMode::fanta) == fanta);
            CHECK(aolib::encode_decoded(from_json, aolib::WireMode::json) == json);
        } else {
            const auto from_fanta = aolib::decode_to_server(fanta, aolib::WireMode::fanta);
            const auto from_json = aolib::decode_to_server(json, aolib::WireMode::json);
            CHECK(aolib::encode_decoded(from_fanta, aolib::WireMode::fanta) == fanta);
            CHECK(aolib::encode_decoded(from_json, aolib::WireMode::json) == json);
        }
        ++checked;
    }
    CHECK(checked > 40);
}

TEST_CASE("lenient vectors decode like their JSON form") {
    // Real servers send malformed FantaCode; it must decode like the JSON form.
    const std::string raw = read_vectors();
    if (raw.empty()) return;
    std::string lenient;
    for (const char* c : {"lenient.json", "lib/aolib/conformance/lenient.json",
                         "../lib/aolib/conformance/lenient.json",
                         "../../lib/aolib/conformance/lenient.json"}) {
        std::ifstream f(c);
        if (f.good()) { lenient = std::string(std::istreambuf_iterator<char>(f), {}); break; }
    }
    if (lenient.empty()) return;
    const auto vectors = nlohmann::ordered_json::parse(lenient);
    for (const auto& v : vectors) {
        const std::string fanta = v["fanta"];
        const std::string json = v["json"].dump();
        const auto from_fanta = aolib::decode_to_client(fanta, aolib::WireMode::fanta);
        const auto from_json = aolib::decode_to_client(json, aolib::WireMode::json);
        CHECK(aolib::encode_decoded(from_fanta, aolib::WireMode::json) ==
              aolib::encode_decoded(from_json, aolib::WireMode::json));
    }
}
TEST_CASE("character select works out of the box: registry is registered at startup")
{
    // Reproduces the crash where selecting a character sent PW before the
    // KFO registry existed: an AoBridge alone must make every KFO custom
    // sendable. No explicit register_kfo_packets() call is allowed here.
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });

    bridge.send_custom("PW", {{"password", "my-password"}});
    REQUIRE(sent.back() == "PW#my-password#%");

    aolib::CC cc;
    cc.player_id = 7;
    cc.char_id = 2;
    cc.char_password = "hdid";
    bridge.send(cc);
    REQUIRE(sent.back() == "CC#7#2#hdid#%");

    bridge.send_custom("TT", {{"state", 1}, {"char_name", "Phoenix"}, {"emote", "1"}});
    REQUIRE(sent.back() == "TT#1#Phoenix#1#%");

    bridge.send_custom("CU", {{"authority", 1}, {"action", 1},
                              {"char_name", "Phoenix"}, {"link", "http://x"}});
    REQUIRE(sent.back() == "CU#1#1#Phoenix#http://x#%");

    bridge.send_custom("client_version", {{"parts", {"2", "11", "0"}}});
    REQUIRE(sent.back() == "client_version#2#11#0#%");
}

TEST_CASE("custom packets: KFO registry mirrors the server wire shapes") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });

    // TT: schema-derived Fanta form.
    bridge.session().send_custom("TT", {{"state", 1}, {"char_name", "Phoenix"}, {"emote", "normal"}});
    REQUIRE(sent.back() == "TT#1#Phoenix#normal#%");
    bridge.feed(sent.back());

    // CU: hand-written FantaForm (optional tail).
    bridge.session().send_custom("CU", {{"authority", 0}, {"action", 0},
                                        {"char_name", "Phoenix"}, {"link", "http://x"}});
    REQUIRE(sent.back() == "CU#0#0#Phoenix#http://x#%");
    bridge.session().send_custom("CU", {{"authority", 1}, {"action", 2}});
    REQUIRE(sent.back() == "CU#1#2#%");

    // SD: `*`-joined positional slot.
    bridge.session().send_custom("SD", {{"positions", {"wit", "def"}}});
    REQUIRE(sent.back() == "SD#wit*def#%");

    // Empty-schema packets exist on both wires.
    bridge.session().send_custom("ackMS", {});
    REQUIRE(sent.back() == "ackMS#%");

    // JSON-only packets: fields ride the JSON envelope, Fanta throws.
    aolib::register_packet("CHEER");
    CHECK_THROWS_AS(bridge.session().send_custom("CHEER", {{"count", 3}}), aolib::Error);
}

TEST_CASE("custom packets decode from both wire forms") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });

    nlohmann::json got;
    bridge.session().on_custom("TT", [&](std::any p) { got = std::any_cast<nlohmann::json>(p); });
    bridge.feed("TT#1#Phoenix#normal#%");
    REQUIRE(got["state"] == 1);
    REQUIRE(got["char_name"] == "Phoenix");
    REQUIRE(got["emote"] == "normal");

    bridge.session().on_custom("CU", [&](std::any p) { got = std::any_cast<nlohmann::json>(p); });
    bridge.feed("CU#0#0#Phoenix#http://x#%");
    REQUIRE(got["authority"] == 0);
    REQUIRE(got["action"] == 0);
    REQUIRE(got["char_name"] == "Phoenix");
    REQUIRE(got["link"] == "http://x");

    bridge.session().on_custom("SD", [&](std::any p) { got = std::any_cast<nlohmann::json>(p); });
    bridge.feed("SD#wit*def#%");
    REQUIRE(got["positions"] == nlohmann::json::array({"wit", "def"}));

    bridge.session().on_custom("TT", [&](std::any p) { got = std::any_cast<nlohmann::json>(p); });
    bridge.feed("{\"$header\":\"TT\",\"state\":0,\"char_name\":\"Edgeworth\",\"emote\":\"sweat\"}");
    REQUIRE(got["state"] == 0);
    REQUIRE(got["char_name"] == "Edgeworth");
}

TEST_CASE("json mode switches on decryptor and sends JSON") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    CHECK(!bridge.json_mode());
    bridge.feed("decryptor#JSON#%");
    CHECK(bridge.json_mode());

    aolib::MSToServer ms;
    ms.character = "Phoenix";
    ms.emote = "normal";
    ms.message = "Objection!";
    ms.side = aolib::Side::def;
    ms.char_id = 1;
    bridge.session().SendMS(ms);
    const auto j = nlohmann::json::parse(sent.back());
    REQUIRE(j["$header"] == "MS");
    REQUIRE(j["character"] == "Phoenix");
    REQUIRE(j["emote"] == "normal");

    // JSON-only custom packets go through in json mode, payload included.
    aolib::register_packet("CHEER");
    bridge.session().send_custom("CHEER", {{"count", 3}});
    REQUIRE(nlohmann::json::parse(sent.back())["count"] == 3);
}

TEST_CASE("JSON-mode notice decryptor does not repeat the handshake") {
    // The server opens with decryptor#NOENCRYPT#%, then answers the
    // client_version advertisement with a decryptor whose value is "JSON".
    // Only the opening one starts the handshake: answering the notice with
    // another HI makes the server kick the client for a repeated HDID.
    aolib::decryptor opening;
    opening.value = "NOENCRYPT";
    CHECK(is_handshake_decryptor(opening));
    aolib::decryptor notice;
    notice.value = "JSON";
    CHECK_FALSE(is_handshake_decryptor(notice));

    std::vector<std::string> sent;
    aolib::SessionConfig cfg;
    cfg.send = [&](const std::string &w) { sent.push_back(w); };
    aolib::ServerSession s(cfg);
    int handshakes = 0;
    s.OnDecryptor([&](const aolib::decryptor &d) {
        if (!is_handshake_decryptor(d)) return;
        ++handshakes;
        aolib::HI hi;
        hi.hdid = "hdid-value";
        s.SendHI(hi);
    });

    s.receive("decryptor#NOENCRYPT#%");
    REQUIRE(handshakes == 1);
    REQUIRE(sent.back() == "HI#hdid-value#%");

    s.receive("{\"$header\":\"decryptor\",\"value\":\"JSON\"}");
    CHECK(s.json_mode());
    CHECK(handshakes == 1);
}

TEST_CASE("TCP framing extracts complete Fanta and JSON frames") {
    std::string buffer = "HI#1#%CC#3#x#%{\"$header\":\"TT\",\"state\":1,\"char_name\":\"A\",\"emote\":\"B\"}\npartial";
    const auto frames = AoBridge::extract_frames(buffer);
    REQUIRE(frames.size() == 3);
    REQUIRE(frames[0] == "HI#1#%");
    REQUIRE(frames[1] == "CC#3#x#%");
    REQUIRE(frames[2].find("$header") != std::string::npos);
    REQUIRE(buffer == "partial");
}
TEST_CASE("widened JSON MS decodes to typed struct plus extras") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });

    aolib::MSToClient got;
    bool fired = false;
    bridge.set_on_kfo_ms([&](const aolib::MSToClient& m) { got = m; fired = true; });

    // KFO-only values that the spec enums cannot hold must land in extras.
    bridge.feed("{\"$header\":\"MS\",\"character\":\"Edgeworth\",\"emote\":\"point\","
                "\"message\":\"Objection!\",\"side\":\"custom_pos\",\"char_id\":2,"
                "\"text_color\":\"12\",\"shout_modifier\":\"4&TAKE THAT\","
                "\"third_charid\":2,\"third_folder\":\"Edgeworth\",\"third_emote\":\"point\","
                "\"third_offset\":\"10&-10\",\"third_flip\":\"1\",\"video\":\"v.mp4\"}");
    REQUIRE(fired);
    REQUIRE(got.character == "Edgeworth");
    REQUIRE(got.emote == "point");
    REQUIRE(got.char_id == 2);
    REQUIRE(got.extras["side"] == "custom_pos");
    REQUIRE(got.extras["text_color"] == "12");
    REQUIRE(got.extras["shout_modifier"] == "4&TAKE THAT");
    REQUIRE(got.extras["third_charid"] == 2);
    REQUIRE(got.extras["third_folder"] == "Edgeworth");
    REQUIRE(got.extras["third_emote"] == "point");
    REQUIRE(got.extras["third_offset"] == "10&-10");
    REQUIRE(got.extras["third_flip"] == "1");
    REQUIRE(got.extras["video"] == "v.mp4");

    // Spec-valid enums still decode to the typed field.
    bridge.feed("{\"$header\":\"MS\",\"character\":\"Phoenix\",\"emote\":\"normal\","
                "\"side\":\"def\",\"char_id\":1}");
    REQUIRE(got.character == "Phoenix");
    REQUIRE(got.side == aolib::Side::def);
    REQUIRE(!got.extras.contains("side"));
}

TEST_CASE("widened JSON PU keeps KFO update types in extras") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::PU got;
    bridge.set_on_kfo_pu([&](const aolib::PU& p) { got = p; });

    bridge.feed("{\"$header\":\"PU\",\"id\":3,\"type\":\"4\",\"data\":\"desc\"}");
    REQUIRE(got.id == 3);
    REQUIRE(got.extras["type"] == "4");
    REQUIRE(got.data == "desc");

    bridge.feed("{\"$header\":\"PU\",\"id\":3,\"type\":\"0\",\"data\":\"name\"}");
    REQUIRE(got.type == aolib::PlayerDataType::ooc_name);
    REQUIRE(!got.extras.contains("type"));
}

TEST_CASE("Fanta frames terminate at % only: multiline CT survives framing") {
    std::string buffer =
        "CT#DEMO#line one\nline two\nline three#1#%MS#0#0#A#n#m#def#0#0#1#0#0#0#0#0#0#-#-1#0##0#0#0#0#0#0#0#0#0#0#%";
    const auto frames = AoBridge::extract_frames(buffer);
    REQUIRE(frames.size() == 2);
    REQUIRE(frames[0] == "CT#DEMO#line one\nline two\nline three#1#%");
    REQUIRE(buffer.empty());
}

TEST_CASE("legacy Fanta: old KFO PU types 4-7 decode into extras") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::PU got;
    bool fired = false;
    bridge.set_on_kfo_pu([&](const aolib::PU& p) { got = p; fired = true; });

    bridge.feed("PU#3#4#some description#%");
    REQUIRE(fired);
    REQUIRE(got.id == 3);
    REQUIRE(got.extras["type"] == "4");
    REQUIRE(got.data == "some description");

    bridge.feed("PU#3#ooc_name#Nick#%");
    REQUIRE(got.type == aolib::PlayerDataType::ooc_name);
    REQUIRE(!got.extras.contains("type"));
}

TEST_CASE("legacy Fanta: multiline and extra-slot CT decode leniently") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::CTToClient got;
    bool fired = false;
    bridge.set_on_kfo_ct([&](const aolib::CTToClient& c) { got = c; fired = true; });

    bridge.feed("CT#Demo#If you want to take things in the area into your evidence, you need to press 'Delete' for that evidence as well.&AREA#1#extra#%");
    REQUIRE(fired);
    REQUIRE(got.name == "Demo");
    REQUIRE(got.message.find("Delete") != std::string::npos);
    REQUIRE(got.is_from_server);

    bridge.feed("CT#Demo#line one\nline two#0#%");
    REQUIRE(got.message.find('\n') != std::string::npos);
    REQUIRE(!got.is_from_server);
}

TEST_CASE("legacy Fanta: raw KFO sfx channel decodes into extras") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::MCToClient got;
    bool fired = false;
    bridge.set_on_kfo_mc([&](const aolib::MCToClient& m) { got = m; fired = true; });

    bridge.feed("MC#s.mp3#-1##0#3#0#%");
    REQUIRE(fired);
    REQUIRE(got.name == "s.mp3");
    REQUIRE(got.extras["channel_raw"] == 3);
}


TEST_CASE("widened JSON SC keeps name-only rows in extras") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::SC got;
    bridge.set_on_kfo_sc([&](const aolib::SC& s) { got = s; });

    bridge.feed("{\"$header\":\"SC\",\"char_data\":["
                "{\"name\":\"Phoenix\",\"desc\":\"d\",\"evidence\":\"e\"},"
                "{\"name\":\"Edgeworth\"}]}");
    REQUIRE(got.char_data.size() == 2);
    REQUIRE(got.char_data[0].name == "Phoenix");
    REQUIRE(got.char_data[0].desc == "d");
    REQUIRE(got.extras["names_only"] == nlohmann::json::array({"Edgeworth"}));
}

TEST_CASE("spec Fanta MS still decodes through the typed session") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::MSToClient got;
    bool fired = false;
    bridge.session().OnMS([&](const aolib::MSToClient& m) { got = m; fired = true; });
    bridge.feed("MS#1##Phoenix#normal#Gotcha!#pro##0#2#0#0#0#0#0#2#Nick#-1###0&0#0&0#0#0#0#0####0#realization|custom|realize.wav#%");
    REQUIRE(fired);
    REQUIRE(got.character == "Phoenix");
    REQUIRE(got.side == aolib::Side::pro);
}

TEST_CASE("JSON MC keeps the KFO raw channel in extras") {
    std::vector<std::string> sent;
    AoBridge bridge([&](std::string w) { sent.push_back(std::move(w)); });
    aolib::MCToClient got;
    bridge.session().OnMC([&](const aolib::MCToClient& m) { got = m; });
    bridge.feed("{\"$header\":\"MC\",\"name\":\"s.mp3\",\"char_id\":-1,\"showname\":\"\","
                "\"looping\":true,\"channel\":\"ambience\",\"channel_raw\":3}");
    REQUIRE(got.channel == aolib::MusicChannel::ambience);
    REQUIRE(got.extras["channel_raw"] == 3);
}