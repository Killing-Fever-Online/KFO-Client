#include "aolib_core.h"

#include <set>

#include <nlohmann/json.hpp>

namespace kfo {

namespace {

aolib::ServerSession make_session(std::function<void(std::string)> write,
                                  std::function<void(std::string)> log) {
    aolib::SessionConfig cfg;
    cfg.send = std::move(write);
    cfg.on_malformed_frame = [log](const aolib::Error& e, const std::string&) {
        if (log) log("aolib: malformed frame: " + std::string(e.what()));
    };
    cfg.on_decode_error = [log](const std::string& header, const aolib::Error& e, const std::string&) {
        if (log) log("aolib: decode error on " + header + ": " + std::string(e.what()));
    };
    cfg.on_unknown_header = [log](const std::string& header, const std::string&) {
        if (log) log("aolib: unknown header " + header + " (not in spec or KFO registry)");
    };
    cfg.on_handler_error = [log](const std::string& header, const aolib::Error& e, const std::any&) {
        if (log) log("aolib: handler error on " + header + ": " + std::string(e.what()));
    };
    return aolib::server(cfg);
}

// ---------------------------------------------------------------------------
// Lenient decoders for the widened KFO JSON forms of spec packets. The spec's
// enum types are strict (Side, PlayerDataType, TextColor, ...), so any value
// that does not fit a stock field lands in `extras` under its original key,
// exactly where the UI expects KFO-only values.

const std::set<std::string> kMsKeys = {
    "desk_modifier", "preanim", "character", "emote", "message", "side",
    "sfx_name", "emote_modifier", "char_id", "sfx_delay", "shout_modifier",
    "evidence_id", "flip", "realization", "text_color", "showname",
    "paired_charid", "paired_order", "paired_name", "paired_emote", "offset",
    "paired_offset", "paired_flip", "noninterrupting_preanim", "sfx_looping",
    "screenshake", "frames_shake", "frames_realization", "frames_sfx",
    "additive", "effect",
};

void collect_unknown(const nlohmann::ordered_json& j, const std::set<std::string>& known,

                     const std::set<std::string>& touched, nlohmann::json& extras) {
    for (const auto& [k, v] : j.items()) {
        if (k == "$header") continue;
        if (known.count(k) == 0 || touched.count(k) != 0) {
            if (!extras.contains(k)) extras[k] = v;
        }
    }
}

aolib::MSToClient decode_kfo_ms(const std::string& frame) {
    const auto j = nlohmann::ordered_json::parse(frame);
    aolib::MSToClient ms;
    nlohmann::json extras = nlohmann::json::object();
    std::set<std::string> touched;

    auto str = [&](const char* k, std::string& out) {
        if (!j.contains(k)) return;
        try { out = j[k].get<std::string>(); }
        catch (...) { extras[k] = j[k]; touched.insert(k); }
    };
    auto num = [&](const char* k, int& out) {
        if (!j.contains(k)) return;
        try { out = j[k].get<int>(); }
        catch (...) { extras[k] = j[k]; touched.insert(k); }
    };
    auto boolean = [&](const char* k, bool& out) {
        if (!j.contains(k)) return;
        try { out = j[k].get<bool>(); }
        catch (...) { extras[k] = j[k]; touched.insert(k); }
    };
    auto from_string = [&](const char* k, auto conv, auto& out) {
        if (!j.contains(k)) return;
        try { out = conv(j[k].get<std::string>()); }
        catch (...) { extras[k] = j[k]; touched.insert(k); }
    };

    from_string("desk_modifier", aolib::desk_modifier_from_string, ms.desk_modifier);
    str("preanim", ms.preanim);
    str("character", ms.character);
    str("emote", ms.emote);
    str("message", ms.message);
    from_string("side", aolib::side_from_string, ms.side);
    str("sfx_name", ms.sfx_name);
    from_string("emote_modifier", aolib::emote_modifier_from_string, ms.emote_modifier);
    num("char_id", ms.char_id);
    num("sfx_delay", ms.sfx_delay);
    from_string("shout_modifier", aolib::shout_modifier_from_string, ms.shout_modifier);
    num("evidence_id", ms.evidence_id);
    from_string("flip", aolib::flip_from_string, ms.flip);
    boolean("realization", ms.realization);
    from_string("text_color", aolib::text_color_from_string, ms.text_color);
    str("showname", ms.showname);
    num("paired_charid", ms.paired_charid);
    num("paired_order", ms.paired_order);
    str("paired_name", ms.paired_name);
    str("paired_emote", ms.paired_emote);
    if (j.contains("offset")) {
        try { ms.offset = aolib::Offset::from_json_object(j["offset"]); }
        catch (...) { extras["offset"] = j["offset"]; touched.insert("offset"); }
    }
    if (j.contains("paired_offset")) {
        try { ms.paired_offset = aolib::Offset::from_json_object(j["paired_offset"]); }
        catch (...) { extras["paired_offset"] = j["paired_offset"]; touched.insert("paired_offset"); }
    }
    from_string("paired_flip", aolib::flip_from_string, ms.paired_flip);
    boolean("noninterrupting_preanim", ms.noninterrupting_preanim);
    boolean("sfx_looping", ms.sfx_looping);
    boolean("screenshake", ms.screenshake);
    str("frames_shake", ms.frames_shake);
    str("frames_realization", ms.frames_realization);
    str("frames_sfx", ms.frames_sfx);
    boolean("additive", ms.additive);
    if (j.contains("effect")) {
        try { ms.effect = aolib::Effect::from_json_object(j["effect"]); }
        catch (...) { extras["effect"] = j["effect"]; touched.insert("effect"); }
    }


    collect_unknown(j, kMsKeys, touched, extras);
    if (!extras.empty()) ms.extras = extras;
    return ms;
}

aolib::PU decode_kfo_pu(const std::string& frame) {
    const auto j = nlohmann::ordered_json::parse(frame);
    aolib::PU pu;
    nlohmann::json extras = nlohmann::json::object();
    if (j.contains("id")) {
        try { pu.id = j["id"].get<int>(); }
        catch (...) { extras["id"] = j["id"]; }
    }
    if (j.contains("type")) {
        try {
            pu.type = aolib::player_data_type_from_string(j["type"].get<std::string>());
        } catch (...) {
            // KFO sends the numeric type index as a string; map the spec
            // indexes onto the typed enum and keep KFO types "4"-"7" in extras.
            try {
                const std::string s = j["type"].get<std::string>();
                const bool numeric = !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
                if (numeric) {
                    const int n = std::stoi(s);
                    if (n >= 0 && n <= 3) pu.type = aolib::player_data_type_from_wire(n);
                    else extras["type"] = j["type"];
                } else {
                    extras["type"] = j["type"];
                }
            } catch (...) {
                extras["type"] = j["type"];
            }
        }
    }
    if (j.contains("data")) {
        try { pu.data = j["data"].get<std::string>(); }
        catch (...) { extras["data"] = j["data"]; }
    }
    if (!extras.empty()) pu.extras = extras;
    return pu;
}

aolib::SC decode_kfo_sc(const std::string& frame) {
    const auto j = nlohmann::ordered_json::parse(frame);
    aolib::SC sc;
    nlohmann::json extras = nlohmann::json::object();
    if (!j.contains("char_data") || !j["char_data"].is_array()) {
        if (j.contains("char_data")) extras["char_data"] = j["char_data"];
        if (!extras.empty()) sc.extras = extras;
        return sc;
    }
    nlohmann::json names_only = nlohmann::json::array();
    for (const auto& item : j["char_data"]) {
        if (!item.is_object()) continue;
        // KFO name-only rows carry just "name"; spec rows carry the full
        // item. Record name-only rows so the UI can refresh by name.
        const bool name_only_row = item.contains("name") && !item.contains("desc") && !item.contains("evidence");
        aolib::SCCharDataItem row;
        try {
            row = aolib::SCCharDataItem::from_json_object(item);
        } catch (...) {
            continue;
        }
        if (name_only_row) names_only.push_back(row.name);
        sc.char_data.push_back(row);
    }
    if (!names_only.empty()) extras["names_only"] = names_only;
    if (!extras.empty()) sc.extras = extras;
    return sc;
}

// ---------------------------------------------------------------------------
// Lenient Fanta decoders for headers old KFO servers send in KFO shapes on
// the classic wire. The spec decoders reject them (extra slots, unknown enum
// ints), so they are parsed here with the KFO-only values in `extras`, the
// same place the JSON path puts them.

std::vector<std::string> split_fanta_args(const std::string& frame) {
    std::string trimmed = frame;
    if (!trimmed.empty() && trimmed.back() == '%') trimmed.pop_back();
    std::vector<std::string> args;
    std::size_t pos = 0;
    while (pos <= trimmed.size()) {
        std::size_t sep = trimmed.find('#', pos);
        args.push_back(trimmed.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos));
        if (sep == std::string::npos) break;
        pos = sep + 1;
    }
    if (!args.empty()) args.erase(args.begin());  // drop the header
    return args;
}

aolib::PU decode_pu_fanta(const std::string& frame) {
    const auto a = split_fanta_args(frame);
    aolib::PU pu;
    nlohmann::json extras = nlohmann::json::object();
    if (a.size() > 0) {
        try { pu.id = std::stoi(a[0]); }
        catch (...) {}
    }
    if (a.size() > 1) {
        const std::string& t = a[1];
        try {
            pu.type = aolib::player_data_type_from_string(t);
        } catch (...) {
            const bool numeric = !t.empty() && t.find_first_not_of("0123456789") == std::string::npos;
            if (numeric) {
                const int n = std::stoi(t);
                if (n >= 0 && n <= 3) {
                    try { pu.type = aolib::player_data_type_from_wire(n); }
                    catch (...) { extras["type"] = t; }
                } else {
                    extras["type"] = t;  // old KFO update types "4"-"7"
                }
            } else {
                extras["type"] = t;
            }
        }
    }
    if (a.size() > 2)
        pu.data = aolib::unescape_fanta(a[2]);
    if (!extras.empty()) pu.extras = extras;
    return pu;
}

aolib::CTToClient decode_ct_fanta(const std::string& frame) {
    const auto a = split_fanta_args(frame);
    aolib::CTToClient ct;
    if (a.size() > 0) ct.name = aolib::unescape_fanta(a[0]);
    if (a.size() > 1) ct.message = aolib::unescape_fanta(a[1]);  // may contain '\n'
    if (a.size() > 2) ct.is_from_server = a[2] == "1";
    return ct;
}

aolib::MCToClient decode_mc_fanta(const std::string& frame) {
    const auto a = split_fanta_args(frame);
    aolib::MCToClient mc;
    nlohmann::json extras = nlohmann::json::object();
    if (a.size() > 0) mc.name = aolib::unescape_fanta(a[0]);
    if (a.size() > 1) {
        try { mc.char_id = std::stoi(a[1]); }
        catch (...) {}
    }
    if (a.size() > 2) mc.showname = aolib::unescape_fanta(a[2]);
    if (a.size() > 3) mc.looping = a[3] == "1";
    if (a.size() > 4) {
        const std::string& c = a[4];
        try {
            mc.channel = aolib::music_channel_from_wire(std::stoi(c));
        } catch (...) {
            extras["channel_raw"] = std::stoi(c);  // old KFO /sfx channel 3
        }
    }
    if (a.size() > 5) {
        try {
            const int flags = std::stoi(a[5]);
            mc.effects = aolib::MusicEffects{(flags & 1) != 0, (flags & 2) != 0,
                                             (flags & 4) != 0};
        } catch (...) {}
    }
    if (!extras.empty()) mc.extras = extras;
    return mc;
}

}  // namespace

AoBridge::AoBridge(std::function<void(std::string)> write, std::function<void(std::string)> log)
    : session_(make_session(std::move(write), std::move(log)))
{
    // The KFO registry must exist before the first frame is sent; character
    // select sends PW/CU/TT immediately after the handshake.
    register_kfo_packets();
}

void AoBridge::feed(const std::string& frame) {
    if (!frame.empty() && frame[0] == '{') {
        std::string header;
        try {
            header = aolib::read_header(frame);
        } catch (...) {
            session_.receive(frame);
            return;
        }
        if (header == "MS" && on_kfo_ms_) {
            try { on_kfo_ms_(decode_kfo_ms(frame)); } catch (...) {}
            return;
        }
        if (header == "PU" && on_kfo_pu_) {
            try { on_kfo_pu_(decode_kfo_pu(frame)); } catch (...) {}
            return;
        }
        if (header == "SC" && on_kfo_sc_) {
            try { on_kfo_sc_(decode_kfo_sc(frame)); } catch (...) {}
            return;
        }
        session_.receive(frame);
        return;
    }

    // Fanta: old KFO servers send KFO-shaped CT/MC/PU on the classic wire;
    // those decode leniently here instead of failing in the stock decoders.
    std::string header;
    try {
        header = aolib::read_header(frame);
    } catch (...) {
    }
    if (header == "PU" && on_kfo_pu_) {
        try { on_kfo_pu_(decode_pu_fanta(frame)); } catch (...) {}
        return;
    }
    if (header == "CT" && on_kfo_ct_) {
        try { on_kfo_ct_(decode_ct_fanta(frame)); } catch (...) {}
        return;
    }
    if (header == "MC" && on_kfo_mc_) {
        try { on_kfo_mc_(decode_mc_fanta(frame)); } catch (...) {}
        return;
    }
    session_.receive(frame);
}

std::vector<std::string> AoBridge::extract_frames(std::string& buffer) {
    std::vector<std::string> frames;
    while (true) {
        std::size_t cut = std::string::npos;
        if (!buffer.empty() && buffer[0] == '{') {
            // JSON frame: newline-terminated.
            cut = buffer.find('\n');
            if (cut == std::string::npos) break;
            cut += 1;
        } else {
            // Fanta frame: '%'-terminated, may contain raw newlines.
            cut = buffer.find('%');
            if (cut == std::string::npos) break;
            cut += 1;
        }
        frames.push_back(buffer.substr(0, cut));
        buffer.erase(0, cut);
    }
    return frames;
}

bool is_handshake_decryptor(const aolib::decryptor& d) {
    return d.value != "JSON";
}

// ---------------------------------------------------------------------------
// KFO custom packet registry (mirrors server/network/packets.py).

namespace {

aolib::PacketOptions with_schema(const char* json) {
    aolib::PacketOptions o;
    o.schema = nlohmann::ordered_json::parse(json);
    return o;
}

void reg(const char* header, const char* json) {
    aolib::register_packet(header, with_schema(json));
}

}  // namespace

void register_kfo_packets() {
    reg("TT", R"({"type":"object","properties":{"state":{"type":"integer"},"char_name":{"type":"string"},"emote":{"type":"string"}},"required":["state","char_name","emote"]})");
    reg("MM", R"({"type":"object","properties":{"mode":{"type":"integer"}},"required":["mode"]})");
    reg("GM", R"({"type":"object","properties":{"subtheme":{"type":"string"}},"required":["subtheme"]})");
    reg("TOD", R"({"type":"object","properties":{"time":{"type":"string"}},"required":["time"]})");
    reg("LP", R"({"type":"object","properties":{"entries":{"type":"array","items":{"type":"string"}}},"required":["entries"]})");
    reg("JSN", R"({"type":"object","properties":{"data":{"type":"string"}},"required":["data"]})");
    reg("LIST_REASON", R"({"type":"object","properties":{"reason":{"type":"integer"},"description":{"type":"string"}},"required":["reason","description"]})");
    reg("client_version", R"({"type":"object","properties":{"parts":{"type":"array","items":{"type":"string"}}},"required":["parts"]})");
    reg("area_ambient", R"({"type":"object","properties":{"path":{"type":"string"}},"required":["path"]})");
    reg("TST", R"({"type":"object","properties":{"timer_id":{"type":"integer"},"time":{"type":"number"}},"required":["timer_id","time"]})");
    reg("TSR", R"({"type":"object","properties":{"timer_id":{"type":"integer"},"format":{"type":"string"}},"required":["timer_id","format"]})");
    reg("TR", R"({"type":"object","properties":{"timer_id":{"type":"integer"}},"required":["timer_id"]})");
    reg("TP", R"({"type":"object","properties":{"timer_id":{"type":"integer"}},"required":["timer_id"]})");
    reg("TSS", R"({"type":"object","properties":{"timer_id":{"type":"integer"},"step_length":{"type":"number"}},"required":["timer_id","step_length"]})");
    reg("TSF", R"({"type":"object","properties":{"timer_id":{"type":"integer"},"interval":{"type":"number"}},"required":["timer_id","interval"]})");
    reg("TIN", R"({"type":"object","properties":{"timer_id":{"type":"integer"},"interval":{"type":"number"}},"required":["timer_id","interval"]})");
    reg("TF", R"({"type":"object","properties":{"timer_id":{"type":"integer"},"format":{"type":"string"},"time":{"type":"number"}},"required":["timer_id","format","time"]})");

    // Empty-schema packets: valid on both wires, no fields.
    aolib::register_packet("ackMS", with_schema(R"({"type":"object"})"));
    aolib::register_packet("joined_area", with_schema(R"({"type":"object"})"));

    // PW is a fan extension, not in the spec; vanilla servers ignore it.
    reg("PW", R"({"type":"object","properties":{"password":{"type":"string"}},"required":["password"]})");

    // CU: authority/action with an optional name/link tail that the schema
    // walker cannot express positionally.
    aolib::PacketOptions cu = with_schema(
        R"({"type":"object","properties":{"authority":{"type":"integer"},"action":{"type":"integer"},"char_name":{"type":"string","default":""},"link":{"type":"string","default":""}},"required":["authority","action"]})");
    cu.fanta.encode = [](const nlohmann::json& p) {
        std::vector<std::string> args;
        args.push_back(std::to_string(p.at("authority").get<int>()));
        args.push_back(std::to_string(p.at("action").get<int>()));
        const std::string name = p.value("char_name", "");
        const std::string link = p.value("link", "");
        if (!name.empty() || !link.empty()) args.push_back(aolib::escape_fanta(name));
        if (!link.empty()) args.push_back(aolib::escape_fanta(link));
        return args;
    };
    cu.fanta.decode = [](const std::vector<std::string>& a) {
        nlohmann::json p = nlohmann::json::object();
        p["authority"] = std::stoi(a[0]);
        p["action"] = std::stoi(a[1]);
        if (a.size() > 2) p["char_name"] = aolib::unescape_fanta(a[2]);
        if (a.size() > 3) p["link"] = aolib::unescape_fanta(a[3]);
        return p;
    };
    aolib::register_packet("CU", cu);

    // SD: a single `*`-joined positional slot.
    aolib::PacketOptions sd = with_schema(
        R"({"type":"object","properties":{"positions":{"type":"array","items":{"type":"string"},"default":[]}},"required":["positions"]})");
    sd.fanta.encode = [](const nlohmann::json& p) {
        std::string joined;
        if (p.contains("positions") && p["positions"].is_array()) {
            bool first = true;
            for (const auto& pos : p["positions"]) {
                if (!first) joined += '*';
                first = false;
                joined += aolib::escape_fanta(pos.get<std::string>());
            }
        }
        return std::vector<std::string>{joined};
    };
    sd.fanta.decode = [](const std::vector<std::string>& a) {
        nlohmann::json positions = nlohmann::json::array();
        if (!a.empty() && !a[0].empty()) {
            const std::string& s = a[0];
            std::size_t pos = 0;
            while (pos <= s.size()) {
                std::size_t star = s.find('*', pos);
                positions.push_back(aolib::unescape_fanta(
                    s.substr(pos, star == std::string::npos ? std::string::npos : star - pos)));
                if (star == std::string::npos) break;
                pos = star + 1;
            }
        }
        return nlohmann::json{{"positions", positions}};
    };
    aolib::register_packet("SD", sd);
}

}  // namespace kfo