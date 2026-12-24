#ifndef BACKGROUNDPENDING_H
#define BACKGROUNDPENDING_H

#include <QString>

// Waiting state for the single background download a layer keeps in flight.
// A request made to show a background (load_image) may change what is on
// screen as soon as its files arrive; a request that only warms the cache for
// the message about to display (prefetch_image) finishes silently, so the
// background swaps in set_scene() together with that message.
class BackgroundPending {
public:
  struct Request {
    QString position;
    bool desk = false;
  };

  // Records a started download for a background position. present is true
  // when the background is needed on screen now, false for a cache warm-up.
  void begin(const QString &position, bool desk, const QString &path,
             bool present);

  bool isWaiting() const { return !m_path.isEmpty(); }
  const Request &request() const { return m_request; }

  // True while the pending work belongs to a request made to show the
  // background, also across the metadata fetched after its image.
  bool isPresenting() const { return m_present; }
  void clearPresentation() { m_present = false; }

  // The download of relativePath finished or failed. Returns true when it was
  // the awaited download and ends that wait; request() then holds the
  // position it was for.
  bool finish(const QString &relativePath);

private:
  Request m_request;
  QString m_path;
  bool m_present = false;
};

#endif // BACKGROUNDPENDING_H
