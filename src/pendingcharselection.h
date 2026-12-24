#ifndef PENDINGCHARSELECTION_H
#define PENDINGCHARSELECTION_H

#include <QString>

// Tracks the character whose char.ini is currently downloading so unrelated
// failures cannot discard the pending selection.
class PendingCharSelection {
public:
  void request(const QString &characterName);
  void clear();
  bool isPending() const;
  QString characterName() const { return m_characterName; }
  QString iniPath() const { return m_iniPath; }

  // Returns the pending character name when the downloaded path is its
  // char.ini, clearing the pending request; returns empty otherwise.
  QString onDownloaded(const QString &relativePath);
  // Clears the pending request only when the failed path is its char.ini.
  void onDownloadFailed(const QString &relativePath);

private:
  QString m_characterName;
  QString m_iniPath;
};

#endif // PENDINGCHARSELECTION_H
