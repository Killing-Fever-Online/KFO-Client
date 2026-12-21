#include "backgroundpending.h"

void BackgroundPending::begin(const QString &position, bool desk,
                              const QString &path, bool present)
{
  // A warm-up that joins a download already started to show a background
  // must not cancel that display.
  if (m_path != path)
    m_present = present;
  else if (present)
    m_present = true;
  m_request.position = position;
  m_request.desk = desk;
  m_path = path;
}

bool BackgroundPending::finish(const QString &relativePath)
{
  if (m_path.isEmpty() || m_path != relativePath)
    return false;
  m_path.clear();
  return true;
}
