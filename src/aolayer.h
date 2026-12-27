#ifndef AOLAYER_H
#define AOLAYER_H

#include "backgroundpending.h"
#include "spriteanimation.h"
#include "webcache.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHash>
#include <QLabel>
#include <QTimer>
#include <QBitmap>
#include <QGraphicsEffect>
#include <QPointer>
#include <QPropertyAnimation>
#include <QSet>

class AOApplication;
class VPath;

// "Brief" explanation of what the hell this is:
//
// AOLayer handles all animations both inside and outside
// the viewport. It was originally devised as a layering
// system, but turned into a full refactor of the existing
// animation code. 
//
// AOLayer has six subclasses, all of which differ mainly in
// how they handle path resolution.
//
//  - BackgroundLayer: self-explanatory, handles files found in base/background
//  - CharLayer: handles all the "wonderful" quirks of character path resolution 
//  - SplashLayer: handles elements that can either be provided by a misc/ directory
//    or by the theme - speedlines, shouts, WT/CE, et cetera
//  - EffectLayer: this is basically a dummy layer since effects do their own wonky
//    path resolution in a different file
//  - InterfaceLayer: handles UI elements like the chat arrow and the music display
//  - StickerLayer: Crystalwarrior really wanted this. Handles "stickers," whatever those are.
//
// For questions comments or concerns, bother someone else

class AOLayer : public QLabel {
  Q_OBJECT

public:
  AOLayer(QWidget *p_parent, AOApplication *p_ao_app);

  QString filename;    // file name without extension, i.e. "witnesstestimony"
  int static_duration; // time in ms for static images to be displayed, if
                       // applicable. set to 0 for infinite
  int max_duration;    // maximum duration in ms, image will be culled if it is
                       // exceeded. set this to 0 for infinite duration
  bool play_once = false; // Whether to loop this animation or not
  bool cull_image = true; // if we're done playing this animation, should we
                          // hide it? also controls durational culling
  // Are we loading this from the same frame we left off on? 
  bool continuous = false;
  // Whether or not to forcibly bypass the simple check done by start_playback
  // and use the existent value of continuous instead
  bool force_continuous = false;
  Qt::TransformationMode transform_mode = Qt::FastTransformation; // transformation mode to use for this image
  bool stretch = false; // Should we stretch/squash this image to fill the screen?
  bool masked = true; // Set a mask to the dimensions of the widget?

  // Set the movie's image to provided paths, preparing for playback.
  virtual void start_playback(QString p_image);

  void set_play_once(bool p_play_once);
  void set_cull_image(bool p_cull_image);
  void set_static_duration(int p_static_duration);
  void set_max_duration(int p_max_duration);

  // Stop the movie, clearing the image
  void stop();

  // Stop playback and cancel pending loads, but keep the current frame visible.
  void stop_animation();

  // Stop the movie and clear all vectors
  void kill();

  // Set the m_flipped variable to true/false
  void set_flipped(bool p_flipped) { m_flipped = p_flipped; }

  // Set the movie's playback speed (between 10% and 1000%)
  void set_speed(int modifier) { speed = std::clamp(modifier, 10, 1000); }

  // Move the label itself around
  void move(int ax, int ay);

  // Move the label and center it
  void move_and_center(int ax, int ay);

  // This is somewhat pointless now as there's no "QMovie" object to resize, aka
  // no "combo" to speak of
  void combo_resize(int w, int h);

  // Return the frame delay adjusted for speed
  int get_frame_delay(int delay);

  // iterate through a list of paths and return the first entry that exists. if
  // none exist, return NULL (safe because we check again for existence later)
  QString find_image(QStringList p_list);

  void fade(bool in, int duration);

  void invert();

protected:
  AOApplication *ao_app;
  QVector<QImage> movie_frames;
  QVector<int> movie_delays;

  QTimer *preanim_timer;
  QTimer *shfx_timer;
  QTimer *ticker;
  QString last_path;

  QElapsedTimer actual_time;

  // These are the X and Y values before they are fixed based on the sprite's
  // width.
  int x = 0;
  int y = 0;
  // These are the width and height values before they are fixed based on the
  // sprite's width.
  int f_w = 0;
  int f_h = 0;

  int frame = 0;
  int max_frames = 0;
  int last_max_frames = 0;

  int speed = 100;

  bool m_flipped = false;

  int duration = 0;

  void request_animation_metadata(const QString &relativePath);
  bool consume_animation_metadata(const QString &relativePath);
  QString m_pending_metadata_path;

  // Start playback of the movie (if animated).
  virtual void play();
  bool isLoading() const { return m_loading; }

  // Freeze the movie at the current frame.
  void freeze();

  // Called after the current animation is decoded and before playback starts.
  virtual void on_animation_ready();

  QPixmap get_pixmap(const QImage &image) const;
  void set_frame(const QImage &image);
  void center_pixmap();

  virtual void on_playback_failed();

  // Decoded-animation caching hooks. Only CharLayer opts in; all other layer
  // types always decode directly.
  virtual bool lookup_cached_animation(const QString &key,
                                       SpriteAnimation &animation);
  virtual void cache_decoded_animation(const QString &key,
                                       const SpriteAnimation &animation);

private:
  void finish_frame_load(QFutureWatcher<SpriteAnimation> *watcher,
                         quint64 generation);
  void apply_loaded_animation(const SpriteAnimation &animation);
  void schedule_playback_failed();
  QPointer<QFutureWatcher<SpriteAnimation>> m_frame_watcher;
  QString m_loading_key;
  quint64 m_playback_generation = 0;
  bool m_loading = false;
  bool m_play_when_ready = false;
  bool m_show_when_ready = false;
  bool m_load_continuous = false;
  int m_load_frame = 0;

signals:
  void done();
  void animationPrepared();

protected slots:
  virtual void preanim_done();
  void shfx_timer_done();
  virtual void movie_ticker();

  virtual void fadeout_finished();
  virtual void fadein_finished();
};

class BackgroundLayer : public AOLayer {
  Q_OBJECT
public:
  BackgroundLayer(QWidget *p_parent, AOApplication *p_ao_app);
  // Returns true if a download was started (or is already in flight).
  // The exact filenames come from positions.ini when available.
  bool download_image(QString p_position, bool p_desk = false);
  // Warms the background of an upcoming message without changing what is on
  // screen; the swap happens in set_scene()'s load_image() when the message
  // displays. Stays true while the downloaded image's animation metadata is
  // still on its way as well.
  bool prefetch_image(const QString &p_position, bool p_desk = false);

  void load_image(QString p_position, bool p_desk = false);
  bool hasPendingDownload() const { return m_pending.isWaiting(); }
signals:
  void hide_void();
protected slots:
  void fadein_finished() override; // overridden to send the courtroom a signal to hide the void element
private:
  // Ensures positions.ini is available before resolving a background.
  // Returns true while the positions.ini download is started or in flight.
  bool ensure_positions_ini(const QString &p_position, bool p_desk, bool present);
  // Starts the first missing download for a position. present marks requests
  // made to show the background now (load_image) instead of cache warm-ups.
  bool request_position(const QString &p_position, bool p_desk, bool present);
  // Reloads the pending position after its metadata arrived, but only when a
  // display request is waiting for it.
  void reload_if_presenting();
  QString resolve_image(const VPath &path) const;
  void on_webcache_file_downloaded(const QString &relativePath);
  void on_webcache_download_failed(const QString &relativePath);

  BackgroundPending m_pending;
};

class CharLayer : public AOLayer {
  Q_OBJECT
public:
  CharLayer(QWidget *p_parent, AOApplication *p_ao_app);
  QString current_emote = ""; // name of the emote we're using
  bool is_preanim;     // equivalent to the old play_once, if true we don't want
                       // to loop this
  QString prefix = ""; // prefix, left blank if it's a preanim

  // returns true if download is needed or not
  bool download_image(QString p_filename, QString p_charname, bool p_is_preanim,
                      bool p_reload_on_finish = true, int p_duration = -1);
  // Warms the first missing sprite candidate for one animation at the given
  // priority without touching the layer's pending playback request. Warmed
  // downloads fetch their .ini metadata like playback downloads, but never
  // reload or restart playback.
  bool prefetch_image(const QString &p_filename, const QString &p_charname,
                      bool p_is_preanim, FetchPriority priority);
  bool prepare_image(const QString &p_filename, const QString &p_charname,
                     bool p_is_preanim, bool p_flipped);

  void load_image(QString p_filename, QString p_charname, int p_duration, bool p_is_preanim);
  void play() override; // overloaded so we can play effects
  void start_playback(QString p_image) override;

  bool prepare_animation(const SpriteAnimationRequest &request);
  void clear_animation_cache();
  // Trims the shared decoded-sprite cache to the configured byte budget.
  static void trim_animation_cache();

  // networked frame fx string
  QStringList network_strings;

private:
  struct PendingSpriteRequest {
    QString filename;
    QString charname;
    bool preanim = false;
    bool reload_on_finish = true;
    int duration = 0;
  };

  QString last_char;        // name of the last character we used
  QString last_emote;       // name of the last animation we used
  QString last_prefix;      // prefix of the last animation we played
  bool was_preanim = false; // whether is_preanim was true last time

  // Effects such as sfx, screenshakes and realization flashes are stored in
  // here. QString entry format: "sfx^[sfx_name]", "shake", "flash". The program
  // uses the QVector index as reference.
  QVector<QVector<QString>> movie_effects;

  // used for effect loading
  QString m_char = "";
  QString m_emote = "";
  QHash<QString, PendingSpriteRequest> m_pending_requests;
  QSet<QString> m_prefetched_paths;
  QHash<QString, QPointer<QFutureWatcher<SpriteAnimation>>> m_prepare_watchers;

  // Returns a pending ticket for the first missing candidate of an animation,
  // or an empty ticket when it is already available or has no candidate left.
  AssetTicket request_sprite(const QString &p_filename,
                             const QString &p_charname, bool p_is_preanim,
                             FetchPriority priority);

  void on_animation_ready() override;
  void on_playback_failed() override;
  bool lookup_cached_animation(const QString &key,
                               SpriteAnimation &animation) override;
  void cache_decoded_animation(const QString &key,
                               const SpriteAnimation &animation) override;

  // Initialize the frame-specific effects from the char.ini
  void load_effects();

  // Initialize the frame-specific effects from the provided network_strings,
  // this is only initialized if network_strings has size more than 0.
  void load_network_effects();

  // Play a frame-specific effect, if there's any defined for that specific
  // frame.
  void play_frame_effect(int p_frame);

private slots:
  void preanim_done() override; // overridden so we don't accidentally cull characters
  void movie_ticker() override; // overridden so we can play effects
  void on_webcache_file_downloaded(const QString &relativePath);
  void on_webcache_download_failed(const QString &relativePath);

signals:
  void shake();
  void flash();
  void play_sfx(QString sfx);
};

class SplashLayer : public AOLayer {
  Q_OBJECT
public:
  SplashLayer(QWidget *p_parent, AOApplication *p_ao_app);
  // returns true if a webcache download was started. Set p_reload_on_finish to
  // false when prefetching, so the image isn't played before the message that
  // requested it is unpacked.
  bool download_image(QString p_filename, QString p_charname, QString p_miscname,
                      bool p_reload_on_finish = true);
  void load_image(QString p_filename, QString p_charname, QString p_miscname);

private:
  QString m_pending_filename;
  QString m_pending_charname;
  QString m_pending_miscname;
  QString m_pending_path;
  bool m_reload_on_finish = true;

private slots:
  void on_webcache_file_downloaded(const QString &relativePath);
  void on_webcache_download_failed(const QString &relativePath);
};

class EffectLayer : public AOLayer {
  Q_OBJECT
public:
  EffectLayer(QWidget *p_parent, AOApplication *p_ao_app);
  void load_image(QString p_filename, bool p_looping);
};

class InterfaceLayer : public AOLayer {
  Q_OBJECT
public:
  InterfaceLayer(QWidget *p_parent, AOApplication *p_ao_app);
  void load_image(QString p_filename, QString p_miscname);

private:
  QString m_pending_filename;
  QString m_pending_miscname;
  QString m_pending_path;

private slots:
  void on_webcache_file_downloaded(const QString &relativePath);
  void on_webcache_download_failed(const QString &relativePath);
};

class StickerLayer : public AOLayer {
  Q_OBJECT
public:
  StickerLayer(QWidget *p_parent, AOApplication *p_ao_app);
  void load_image(QString p_charname);
};

#endif // AOLAYER_H
