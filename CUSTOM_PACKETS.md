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

**How to read the labels.** Every path below is tagged with its wire reach:

- **JSON-only (recommended)** — the packet exists only on the JSON wire.
  KFO peers see it; FantaCode peers never do, so the classic wire cannot be
  affected. This is the recommended path for new KFO features.
- **Fanta + JSON** — the packet exists on both wires. Use this only when
  the packet must also reach servers or clients that only speak FantaCode.

---

## 1. Add fields to an existing packet (the quick path) — **JSON-only (recommended)**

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

## 2. Register a custom packet (a brand-new header) — the worked example — **Fanta + JSON**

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

---

## 3. From scratch: build a brand-new packet in five minutes — **Fanta + JSON**

The TT example above is real; here is the same recipe applied to a packet
that does not exist yet, so you can watch every step. The goal: a **MOOD**
packet that tells the other players in the area what mood you are in.

**Step 1 — the schema.** Add the registration to `register_kfo_packets()`:

```cpp
aolib::PacketOptions mood;
mood.schema = nlohmann::ordered_json::parse(R"({
    "type": "object",
    "properties": {
        "mood":  {"type": "string"},
        "until": {"type": "integer", "default": 0}
    },
    "required": ["mood"]
})");
aolib::register_packet("MOOD", mood);
```

That is the entire wire definition: JSON fields `mood` (required) and
`until` (defaults to `0` when omitted), plus the FantaCode form
`MOOD#<mood>#<until>#%` derived by the walker.

**Step 2 — receive it.** Add a handler in `src/packet_distribution.cpp`:

```cpp
bridge.session().on_custom("MOOD", [app](std::any p) {
    const auto j = std::any_cast<nlohmann::json>(p);
    app->show_mood(j.value("mood", ""), j.value("until", 0));
});
```

**Step 3 — send it.** From anywhere in the client, one call:

```cpp
bridge.session().send_custom("MOOD", {{"mood", "happy"}, {"until", 60}});
```

**Step 4 — what goes on the wire.** Both forms, from the same call:

```
MOOD#happy#60#%
```

```json
{"$header":"MOOD","mood":"happy","until":60}
```

**Step 5 — done.** No changes to aolib, no changes to the spec, and
FantaCode servers receive `MOOD#happy#60#%` exactly like JSON servers
receive the JSON object. Add a test and you are finished.

Want the packet to be **JSON-only** instead (never reach FantaCode peers)?
That is the CHEER example in the next section.

---

## 4. JSON-only packets — **JSON-only (recommended)**

When the packet should only ever exist on the JSON wire, register it with
**no options at all**. Here is the full recipe for a **CHEER** packet —
a purely JSON-only custom packet with a field.

**Step 1 — register it (no options):**

```cpp
aolib::register_packet("CHEER");   // no options: JSON-only
```

That one line is the whole definition. No FantaCode form exists, so this
packet can never corrupt a positional frame on the classic wire.

**Step 2 — receive it.** The handler works exactly like any other custom
packet (see the TT example):

```cpp
bridge.session().on_custom("CHEER", [app](std::any p) {
    const auto j = std::any_cast<nlohmann::json>(p);
    app->applaud(j.value("count", 0));   // your UI code
});
```

**Step 3 — send it.** Gate on the peer's wire mode, because a FantaCode
session cannot carry a JSON-only packet — `send_custom` throws if you try:

```cpp
if (bridge.session().json_mode())
    bridge.session().send_custom("CHEER", {{"count", 3}});
```

**Step 4 — what goes on the wire.** JSON only:

```json
{"$header":"CHEER","count":3}
```

FantaCode peers never see the packet at all. The fields are **not
validated** (there is no schema), so check them yourself in the receiver.

> Note: `ackMS` is registered with an *empty schema* instead, which is
> different: an empty schema still derives a FantaCode form (`ackMS#%`).
> Use that when a packet may also appear on the Fanta wire, even with no
> fields.

---

## 5. Reading KFO fields the server sends on widened JSON — **JSON-only (recommended)**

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

## Which path should I pick?

| What you are adding | Path | Wire reach | When to use |
|---|---|---|---|
| Fields on an existing packet | `extras` | JSON-only | Recommended default |
| A brand-new header, KFO peers only | Register with **no options** | JSON-only | Recommended default |
| KFO fields on a spec packet | Widened JSON (server side) | JSON-only (Fanta stays stock) | Recommended |
| A brand-new header everyone must see | Register with **a schema** | Fanta + JSON | Only when Fanta-only peers must receive it |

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
