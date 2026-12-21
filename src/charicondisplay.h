#ifndef CHARICONDISPLAY_H
#define CHARICONDISPLAY_H

#include <QString>

// State of one character-select button's icon area. Reassigning the character
// switches to text immediately so an icon from the previous page never stays
// visible while the new one is resolving.
class CharIconDisplay {
public:
  enum class Mode { Text, Image };

  void beginCharacter(const QString &character);
  quint64 generation() const { return m_generation; }
  bool isCurrentGeneration(quint64 generation) const;

  void showImage(const QString &imagePath);
  void showText();

  Mode mode() const { return m_mode; }
  const QString &text() const { return m_text; }
  const QString &imagePath() const { return m_imagePath; }
  const QString &character() const { return m_character; }

private:
  QString m_character;
  Mode m_mode = Mode::Text;
  QString m_text;
  QString m_imagePath;
  quint64 m_generation = 0;
};

#endif // CHARICONDISPLAY_H
