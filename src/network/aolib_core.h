#pragma once

// Qt-free bridge between the socket layer and aolib-cpp. Everything that
// touches the wire lives here (or in aolib itself) so it can be unit-tested
// without Qt. The Qt side (NetworkManager) only feeds frames and writes
// bytes.

#include <functional>
#include <string>
#include <vector>

#include "aolib/aolib.hpp"

namespace kfo {

class AoBridge {
public:
    // `write` ships one fully-framed wire string (Fanta `...#%` or a JSON
    // object). `log` receives human-readable protocol errors.
    explicit AoBridge(std::function<void(std::string)> write,
                      std::function<void(std::string)> log = {});

    aolib::ServerSession& session() { return session_; }
    bool json_mode() const { return session_.json_mode(); }

    // Send a typed spec packet (encoded for the session's wire mode).
    void send(const aolib::Outgoing& p) { session_.core()->send(p); }

    // Send a registered custom packet (encoded for the session's wire mode).
    void send_custom(const std::string& header, const nlohmann::json& payload) {
        session_.send_custom(header, payload);
    }

    // Feed one complete frame (Fanta or JSON). Widened KFO JSON for MS/PU/SC
    // is decoded here — the spec's enum types are strict and cannot hold the
    // widened values — and dispatched to the kfo hooks; everything else goes
    // through the typed session.
    void feed(const std::string& frame);

    // Widened-JSON handlers. The typed struct holds every spec value; KFO-only
    // values (custom positions, unbound colours, update types 4-7, name-only
    // SC rows) arrive in `extras`.
    void set_on_kfo_ms(std::function<void(const aolib::MSToClient&)> h) { on_kfo_ms_ = std::move(h); }
    void set_on_kfo_pu(std::function<void(const aolib::PU&)> h) { on_kfo_pu_ = std::move(h); }
    void set_on_kfo_sc(std::function<void(const aolib::SC&)> h) { on_kfo_sc_ = std::move(h); }
    // Legacy Fanta handlers: old KFO servers send KFO-shaped CT/MC/PU on the
    // classic wire; the stock decoders reject those, so they decode leniently
    // here and KFO-only values land in `extras` exactly like the JSON path.
    void set_on_kfo_ct(std::function<void(const aolib::CTToClient&)> h) { on_kfo_ct_ = std::move(h); }
    void set_on_kfo_mc(std::function<void(const aolib::MCToClient&)> h) { on_kfo_mc_ = std::move(h); }

    // Extract complete frames from a TCP byte buffer. Fanta frames end with
    // '%' and may contain raw newlines; JSON frames end with a newline.
    // Incomplete trailing data stays in `buffer`.
    static std::vector<std::string> extract_frames(std::string& buffer);

private:
    aolib::ServerSession session_;
    std::function<void(const aolib::MSToClient&)> on_kfo_ms_;
    std::function<void(const aolib::PU&)> on_kfo_pu_;
    std::function<void(const aolib::SC&)> on_kfo_sc_;
    std::function<void(const aolib::CTToClient&)> on_kfo_ct_;
    std::function<void(const aolib::MCToClient&)> on_kfo_mc_;
};

// Register every KFO-only header once at startup, before any session
// receives. Mirrors server/network/packets.py in the KFO server so both
// sides share the same wire shapes.
void register_kfo_packets();

// True when this decryptor starts the AO2 handshake (the client answers with
// HI). The JSON-mode notice reuses the decryptor header with value "JSON"
// mid-session; aolib switches the wire mode from it and it must not trigger
// a second handshake.
bool is_handshake_decryptor(const aolib::decryptor& d);

}  // namespace kfo
