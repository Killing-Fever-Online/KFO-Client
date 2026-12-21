#include "charicondisplay.h"

void CharIconDisplay::beginCharacter(const QString &character)
{
  m_character = character;
  ++m_generation;
  m_mode = Mode::Text;
  m_text = character;
  m_imagePath.clear();
}

bool CharIconDisplay::isCurrentGeneration(quint64 generation) const
{
  return generation == m_generation;
}

void CharIconDisplay::showImage(const QString &imagePath)
{
  m_mode = Mode::Image;
  m_imagePath = imagePath;
  m_text.clear();
}

void CharIconDisplay::showText()
{
  m_mode = Mode::Text;
  m_text = m_character;
  m_imagePath.clear();
}
