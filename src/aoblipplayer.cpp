#include "aoblipplayer.h"
#include "webcache.h"

AOBlipPlayer::AOBlipPlayer(QWidget *parent, AOApplication *p_ao_app)
    : QObject(p_ao_app)
{
  m_parent = parent;
  ao_app = p_ao_app;

  connect(ao_app->webcache(), &WebCache::fileDownloaded, this, &AOBlipPlayer::on_webcache_file_downloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed, this, &AOBlipPlayer::on_webcache_download_failed);
}

AOBlipPlayer::~AOBlipPlayer()
{
  clearStreams();
}

void AOBlipPlayer::set_blips(QString p_char)
{
  if (m_current_char != p_char)
  {
    clearStreams();
    m_current_char = p_char;
    m_current_path.clear();
    m_pending_char.clear();
    m_pending_path.clear();
  }

  QString f_path = ao_app->get_sfx_suffix(
      ao_app->get_sounds_path(ao_app->get_blips(p_char)));
  if (f_path.isEmpty())
  {
    const QString lowerPath = ao_app->download_blips(p_char);
    if (!lowerPath.isEmpty())
    {
      m_pending_char = p_char;
      m_pending_path = lowerPath;
      return;
    }
    f_path = ao_app->get_sfx_suffix(
        ao_app->get_sounds_path(ao_app->get_blips(p_char)));
  }
  if (f_path.isEmpty())
  {
    qDebug() << "AOBlipPlayer: No playable blips for" << p_char;
    clearStreams();
    m_current_path.clear();
    return;
  }
  if (f_path == m_current_path)
  {
    set_volume_internal(m_volume);
    return;
  }

  clearStreams();
  m_current_path = f_path;
  qDebug() << "AOBlipPlayer: Loading" << f_path;
  bool load_failed = false;
  for (int n_stream = 0; n_stream < 5; ++n_stream) {
    if (f_path.endsWith(".opus"))
      m_stream_list[n_stream] = BASS_OPUS_StreamCreateFile(
          FALSE, f_path.utf16(), 0, 0, BASS_UNICODE | BASS_ASYNCFILE);
    else
      m_stream_list[n_stream] = BASS_StreamCreateFile(
          FALSE, f_path.utf16(), 0, 0, BASS_UNICODE | BASS_ASYNCFILE);
    load_failed |= m_stream_list[n_stream] == 0;
  }

  const int error = BASS_ErrorGetCode();
  if (load_failed) {
    qWarning() << "AOBlipPlayer: Failed to load" << f_path
               << "BASS error" << error;
    clearStreams();
    m_current_path.clear();
  }
  set_volume_internal(m_volume);
}

void AOBlipPlayer::clearStreams()
{
  for (int n_stream = 0; n_stream < 5; ++n_stream) {
    BASS_StreamFree(m_stream_list[n_stream]);
    m_stream_list[n_stream] = 0;
  }
}

void AOBlipPlayer::blip_tick()
{
  int f_cycle = m_cycle++;

  if (m_cycle == 5)
    m_cycle = 0;

  HSTREAM f_stream = m_stream_list[f_cycle];
  if (f_stream == 0) {
    return;
  }

  BASS_ChannelSetDevice(f_stream, BASS_GetDevice());
  BASS_ChannelPlay(f_stream, false);
}

void AOBlipPlayer::set_muted(bool toggle)
{
  m_muted = toggle;
  set_volume_internal(m_volume);
}

void AOBlipPlayer::set_volume(int p_value)
{
  m_volume = static_cast<qreal>(p_value) / 100;
  set_volume_internal(m_volume);
}

void AOBlipPlayer::set_volume_internal(qreal p_value)
{
  // If muted, volume will always be 0
  float volume = static_cast<float>(p_value) * !m_muted;

  for (int n_stream = 0; n_stream < 5; ++n_stream) {
    BASS_ChannelSetAttribute(m_stream_list[n_stream], BASS_ATTRIB_VOL, volume);
  }
}

void AOBlipPlayer::on_webcache_file_downloaded(const QString &relativePath)
{
  if (m_pending_path.isEmpty() || relativePath != m_pending_path)
  {
    return;
  }

  const QString pending_char = m_pending_char;
  m_pending_char.clear();
  m_pending_path.clear();
  set_blips(pending_char);
}

void AOBlipPlayer::on_webcache_download_failed(const QString &relativePath)
{
  if (m_pending_path.isEmpty() || relativePath != m_pending_path)
  {
    return;
  }

  const QString pending_char = m_pending_char;
  m_pending_char.clear();
  m_pending_path.clear();
  set_blips(pending_char);
}
