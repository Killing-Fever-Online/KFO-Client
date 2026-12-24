#ifndef SPRITEANIMATION_H
#define SPRITEANIMATION_H

#include <QImage>
#include <QString>
#include <QVector>

struct SpriteAnimationRequest
{
  QString filePath;
  int width = 0;
  int height = 0;
  bool stretch = false;
  bool flipped = false;
  Qt::TransformationMode transformationMode = Qt::FastTransformation;
};

struct SpriteAnimation
{
  QVector<QImage> frames;
  QVector<int> delays;
  int loopCount = -1;
  QString errorString;

  bool isValid() const
  {
    return errorString.isEmpty() && !frames.isEmpty()
        && frames.size() == delays.size();
  }
};

// QImage decoding and transformation are safe here; QPixmap creation is not.
SpriteAnimation loadSpriteAnimation(const SpriteAnimationRequest &request);

#endif // SPRITEANIMATION_H
