#pragma once

// Converts the legacy 36-slot MS layout the courtroom builds (datatypes.h
// CHAT_MESSAGE order) into a typed aolib MSToServer. Spec fields land on the
// typed struct; KFO-only values (custom positions, unbound colours, custom
// objections, triplex, video) land in extras so they ride JSON and are
// dropped on Fanta — keeping the Fanta wire stock (see CUSTOM_PACKETS.md).

#include <QString>
#include <QStringList>

#include <algorithm>

#include "datatypes.h"
#include "network/aolib_core.h"

namespace kfo {

inline aolib::MSToServer ms_from_legacy_contents(const QStringList &c)
{
  aolib::MSToServer ms;
  nlohmann::json extras = nlohmann::json::object();

  const auto get = [&](int i, const QString &fallback = QString()) {
    return i < c.size() ? c.at(i) : fallback;
  };
  const auto to_int = [&](int i, int fallback = 0) {
    bool ok = false;
    const int v = get(i).toInt(&ok);
    return ok ? v : fallback;
  };

  if (c.size() > DESK_MOD) {
    try {
      ms.desk_modifier = aolib::desk_modifier_from_wire(to_int(DESK_MOD));
    } catch (...) {
    }
  }
  if (c.size() > PRE_EMOTE)
    ms.preanim = get(PRE_EMOTE).toStdString();
  if (c.size() > CHAR_NAME)
    ms.character = get(CHAR_NAME).toStdString();
  if (c.size() > EMOTE)
    ms.emote = get(EMOTE).toStdString();
  if (c.size() > MESSAGE)
    ms.message = get(MESSAGE).replace("\\n", "\n").toStdString();
  if (c.size() > SIDE) {
    const std::string side = get(SIDE).toStdString();
    try {
      ms.side = aolib::side_from_string(side);
    } catch (...) {
      extras["side"] = side;  // KFO custom position: JSON-only
    }
  }
  if (c.size() > SFX_NAME)
    ms.sfx_name = get(SFX_NAME).toStdString();
  if (c.size() > EMOTE_MOD) {
    try {
      ms.emote_modifier = aolib::emote_modifier_from_wire(to_int(EMOTE_MOD));
    } catch (...) {
    }
  }
  if (c.size() > CHAR_ID)
    ms.char_id = to_int(CHAR_ID);
  if (c.size() > SFX_DELAY)
    ms.sfx_delay = to_int(SFX_DELAY);
  if (c.size() > OBJECTION_MOD) {
    const QString raw = get(OBJECTION_MOD);
    const QStringList parts = raw.split("&");
    const int shout = parts.at(0).toInt();
    try {
      ms.shout_modifier = aolib::shout_modifier_from_wire(shout);
    } catch (...) {
    }
    if (parts.size() > 1 && !parts.at(1).isEmpty())
      extras["shout_modifier"] = raw.toStdString();  // custom objection text
  }
  if (c.size() > EVIDENCE_ID)
    ms.evidence_id = to_int(EVIDENCE_ID);
  if (c.size() > FLIP) {
    const QString flip = get(FLIP);
    bool ok = false;
    const int n = flip.toInt(&ok);
    if (ok && (n == 0 || n == 1)) {
      try {
        ms.flip = aolib::flip_from_wire(n);
      } catch (...) {
      }
    }
  }
  if (c.size() > REALIZATION)
    ms.realization = to_int(REALIZATION) != 0;
  if (c.size() > TEXT_COLOR) {
    const QString raw = get(TEXT_COLOR);
    bool ok = false;
    const int color = raw.toInt(&ok);
    if (ok) {
      const int clamped = std::clamp(color, 0, 9);
      try {
        ms.text_color = aolib::text_color_from_wire(clamped);
      } catch (...) {
      }
      if (color != clamped)
        extras["text_color"] = raw.toStdString();  // unbound KFO colour
    }
  }
  if (c.size() > SHOWNAME)
    ms.showname = get(SHOWNAME).toStdString();
  if (c.size() > OTHER_CHARID) {
    const QStringList pair = get(OTHER_CHARID).split("^");
    const int cid = pair.at(0).toInt();
    if (cid > -1) {
      ms.paired_charid = cid;
      if (pair.size() > 1)
        ms.paired_order = pair.at(1).toInt();
    }
  }
  if (c.size() > OTHER_NAME)
    ms.paired_name = get(OTHER_NAME).toStdString();
  if (c.size() > OTHER_EMOTE)
    ms.paired_emote = get(OTHER_EMOTE).toStdString();
  if (c.size() > SELF_OFFSET) {
    const QStringList off = get(SELF_OFFSET).split("&");
    ms.offset = aolib::Offset{off.at(0).toInt(),
                              off.size() > 1 ? off.at(1).toInt() : 0};
  }
  if (c.size() > OTHER_OFFSET) {
    const QStringList off = get(OTHER_OFFSET).split("&");
    ms.paired_offset = aolib::Offset{off.at(0).toInt(),
                                     off.size() > 1 ? off.at(1).toInt() : 0};
  }
  if (c.size() > OTHER_FLIP) {
    try {
      ms.paired_flip = aolib::flip_from_wire(to_int(OTHER_FLIP));
    } catch (...) {
    }
  }
  if (c.size() > IMMEDIATE)
    ms.noninterrupting_preanim = to_int(IMMEDIATE) != 0;
  if (c.size() > LOOPING_SFX)
    ms.sfx_looping = to_int(LOOPING_SFX) != 0;
  if (c.size() > SCREENSHAKE)
    ms.screenshake = to_int(SCREENSHAKE) != 0;
  if (c.size() > FRAME_SCREENSHAKE)
    ms.frames_shake = get(FRAME_SCREENSHAKE).toStdString();
  if (c.size() > FRAME_REALIZATION)
    ms.frames_realization = get(FRAME_REALIZATION).toStdString();
  if (c.size() > FRAME_SFX)
    ms.frames_sfx = get(FRAME_SFX).toStdString();
  if (c.size() > ADDITIVE)
    ms.additive = to_int(ADDITIVE) != 0;
  if (c.size() > EFFECTS) {
    const QStringList fx = get(EFFECTS).split("|");
    if (!fx.at(0).isEmpty()) {
      ms.effect = aolib::Effect{
          fx.at(0).toStdString(),
          fx.size() > 1 ? fx.at(1).toStdString() : std::string(),
          fx.size() > 2 ? fx.at(2).toStdString() : std::string(),
      };
    }
  }
  if (c.size() > THIRD_CHARID) {
    const int third = to_int(THIRD_CHARID, -1);
    if (third > -1)
      extras["third_charid"] = third;
  }
  if (c.size() > VIDEO) {
    const QString video = get(VIDEO);
    if (!video.isEmpty())
      extras["video"] = video.toStdString();
  }

  if (!extras.empty())
    ms.extras = extras;
  return ms;
}

}  // namespace kfo
