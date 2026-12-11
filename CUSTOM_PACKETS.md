# Custom packets: adding features without touching the AO spec

This guide explains how to add your own packets and your own fields to the
KFO client **without forking or editing the AO wire spec**. It is the C++
counterpart of the server guide
([`docs/custom_packets.md`](https://github.com/Killing-Fever-Online/KFO-Server/blob/master/docs/custom_packets.md))
and uses the same mental model.

The client speaks the wire through **aolib-cpp** (vendored at `lib/aolib`).
The wire has two encodings, and they are **not equally forgiving**:

| | JSON envelope | FantaCode |
|---|---|---|
| Shape | `{"$header":"MS",…,"emote":"normal"}` — self-describing keys | `MS#0#…#%` — positional slots, `#`-separated |
| Unknown data | tolerated: unknown keys ride along or are ignored | not tolerated: an extra slot shifts every field after it |
| Escape rules | none | `#` `&` `%` `$` must be escaped |

**The one rule that keeps the wire intact:** never hand-roll a positional
FantaCode frame, and never rename a spec header. aolib owns framing,
escaping and header identity, so your extension cannot step on the spec.

Where the pieces live:

- `src/network/aolib_core.{h,cpp}` — the Qt-free bridge: it owns the
  `aolib::ServerSession`, feeds incoming frames, writes outgoing wire bytes,
  and registers every KFO header (`register_kfo_packets()`).
- `src/networkmanager.cpp` — hands complete frames to the bridge.
- `src/packet_distribution.cpp` — typed handlers that turn packets into UI.
- `lib/aolib` — the aolib git submodule (aolib-cpp).

---

## 1. Add fields to an existing packet (the quick path)

If your data belongs on a packet that already exists, do **not** add a slot
to its FantaCode form — put it in `extras`. It is JSON-only: KFO peers see
it, FantaCode peers never do, and the spec wire is untouched.

The triplex/video feature works exactly like this. Sending an MS with the
KFO extras:

```cpp
aolib::MSToClient ms;
ms.character = "Edgeworth";
ms.emote = "point";
ms.message = "Objection!";
ms.side = aolib::Side::pro;
ms.char_id = 2;
ms.extras = {
    {"third_charid", 2}, {"third_folder", "Edgeworth"},
    {"third_emote", "point"}, {"third_offset", "10&-10"},
    {"third_flip", "1"}, {"video", "vid.mp4"},
};
bridge.session().SendMS(ms);
```

Reading them back on receive — every packet struct carries an `extras`

---

## 2. Register a custom packet (a brand-new header) — the worked example

The **TT** packet (the typing indicator) is a real KFO packet that follows
this exact recipe end to end. You can copy it for any new header.

### Step 1 — register the header with a schema

In `src/network/aolib_core.cpp`, `register_kfo_packets()` registers every
KFO header once at startup (the registry is global — register before any
session receives). TT's whole definition:

```cpp
aolib::PacketOptions tt;
tt.schema = nlohmann::ordered_json::parse(R"({
    "type": "object",
    "properties": {
        "state":     {"type": "integer"},
        "char_name": {"type": "string"},
        "emote":     {"type": "string"}
    },
    "required": ["state", "char_name", "emote"]
})");
aolib::register_packet("TT", tt);
```

That one call is the whole definition:

- **JSON wire form** — named fields, validated against the schema, written
  in schema order.
- **FantaCode wire form** — derived from the schema by aolib's walker
  rules (positional slots, escaping handled for you).

`register_packet` throws if the header collides with a spec header, so you
can never accidentally redefine `MS` or `PN`.

### Step 2 — receive it

In `src/packet_distribution.cpp` the dispatch already routes every KFO
header to a handler. Custom packets arrive as `nlohmann::json`:

```cpp
bridge.session().on_custom("TT", [app](std::any p) {
    const auto j = std::any_cast<nlohmann::json>(p);
    int state = j.at("state").get<int>();
    std::string name = j.value("char_name", "");
    std::string emote = j.value("emote", "");
    app->handle_typing_indicator(state, name, emote);   // your UI code
});
```

No escaping or slot counting on your side — the payload is already decoded
and validated.

### Step 3 — send it

Anywhere in the client, sending a custom packet is one call:

```cpp
bridge.session().send_custom("TT", {
    {"state", 1}, {"char_name", "Phoenix"}, {"emote", "normal"},
});
```

Both wire forms come out of that one call:

```
TT#1#Phoenix#normal#%
```

```json
{"$header":"TT","state":1,"char_name":"Phoenix","emote":"normal"}
```

### A packet with an unusual FantaCode shape

Most packets work with a plain schema. When a header needs a FantaCode form
the walker rules cannot express, pass a `aolib::FantaForm` with hand-written
`encode`/`decode` lambdas in `PacketOptions` — the CU and SD registrations
in `register_kfo_packets()` are real examples. Keep this as the exception,
not the rule: positional wire is the part that is easy to break.

member that aolib fills with the keys the schema does not define:

```cpp
bridge.session().OnMS([](const aolib::MSToClient& m) {
    if (m.extras.is_object() && m.extras.contains("third_charid")) {
        int partner = m.extras["third_charid"].get<int>();
        // ...show the partner...
    }
});
```

On the wire the extras are top-level keys next to the spec fields, and they
are dropped automatically on FantaCode. Extras are **not type-checked** —
validate them yourself.


---

## 3. JSON-only packets (FantaCode peers never see them)

Register a header with **no schema** and it exists only on the JSON wire.
`ackMS` is a real example — its whole registration is:

```cpp
aolib::register_packet("ackMS");   // no options: JSON-only
```

Sending it is the same call as always, but a FantaCode session cannot carry
it — `send_custom` throws, so gate it on the peer's wire mode:

```cpp
if (bridge.session().json_mode())
    bridge.session().send_custom("ackMS", {});
```

On the JSON wire it appears as `{"$header":"ackMS"}`. A FantaCode peer never
sees it, so there is zero chance of corrupting a positional frame.

---

## 4. Reading KFO fields the server sends on widened JSON

Some KFO features extend a spec packet itself rather than adding a header.
The server widens the **JSON** form and keeps FantaCode stock. Because the
spec's enum types are strict (`Side`, `PlayerDataType`, `TextColor`), the
bridge (`src/network/aolib_core.cpp`) decodes widened JSON itself and hands
the UI a typed struct plus the raw KFO values in `extras`:

```cpp
// JSON MS: spec fields decode to their typed values; KFO-only values
// (custom positions, unbound colours, custom objections) ride in extras.
bridge.set_on_kfo_ms([](const aolib::MSToClient& m) {
    if (m.extras.is_object() && m.extras.contains("side"))
        use_custom_position(m.extras["side"].get<std::string>());
    if (m.extras.is_object() && m.extras.contains("text_color"))
        use_raw_colour(m.extras["text_color"].get<std::string>());
    if (m.extras.is_object() && m.extras.contains("shout_modifier"))
        use_custom_objection(m.extras["shout_modifier"].get<std::string>());
});

// MC passes through the stock decoder: the KFO raw channel is an extra.
bridge.session().OnMC([](const aolib::MCToClient& mc) {
    int raw_channel = mc.channel == aolib::MusicChannel::ambience ? 1 : 2;
    if (mc.extras.is_object() && mc.extras.contains("channel_raw"))
        raw_channel = mc.extras["channel_raw"].get<int>();   // KFO /sfx layer 3
});
```

The pattern is always the same: spec fields come from the typed struct,
KFO-only fields come from `extras`, and both survive whichever wire form
the server chose. The FantaCode path needs no special handling at all — it
is stock by definition.

---

## Checklist

- [ ] New header registered in `register_kfo_packets()` (never a spec header).
- [ ] New fields on an existing packet go into `extras`, not a new Fanta slot.
- [ ] JSON-only packets are gated on `json_mode()`.
- [ ] FantaCode forms, if any, are produced by the library (schema walker or
      a reviewed `FantaForm`), never by string concatenation.
- [ ] Tests pass: `ctest` (the client wire tests pin the standard frames and
      the KFO JSON forms — see `tests/wire_conformance`).
- [ ] The aolib submodule is pinned to a release tag in `lib/aolib`.

The server counterpart of this page lives in the
[KFO-Server](https://github.com/Killing-Fever-Online/KFO-Server) repository
as `docs/custom_packets.md` — the same mental model, in Python.
