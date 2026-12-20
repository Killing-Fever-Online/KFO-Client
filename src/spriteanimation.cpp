#include "spriteanimation.h"

#include <QImageReader>

#include <algorithm>
#include <utility>

namespace {
QImage transformFrame(QImage image, const SpriteAnimationRequest &request)
{
  if (request.flipped) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    image = image.flipped(Qt::Horizontal);
#else
    image = image.mirrored(true /* horizontal */, false /* vertical */);
#endif
  }

  Qt::TransformationMode mode = request.transformationMode;
  if (request.height > 0 && image.height() > request.height) {
    mode = Qt::SmoothTransformation;
  }

  if (request.stretch && request.width > 0 && request.height > 0) {
    return image.scaled(request.width, request.height, Qt::IgnoreAspectRatio, mode);
  }
  if (!request.stretch && request.height > 0) {
    return image.scaledToHeight(request.height, mode);
  }
  return image;
}
}

SpriteAnimation loadSpriteAnimation(const SpriteAnimationRequest &request)
{
  SpriteAnimation result;
  QImageReader reader(request.filePath);
  if (!reader.canRead()) {
    result.errorString = reader.errorString().isEmpty()
        ? QStringLiteral("Unable to read image: %1").arg(request.filePath)
        : reader.errorString();
    return result;
  }

  result.loopCount = reader.loopCount();
  const int reportedFrames = reader.imageCount();
  const int frameCount = (std::max)(1, reportedFrames);
  result.frames.reserve(frameCount);
  result.delays.reserve(frameCount);

  for (int index = 0; index < frameCount; ++index) {
    QImage image = reader.read();
    if (image.isNull()) {
      result.frames.clear();
      result.delays.clear();
      result.errorString = reader.errorString().isEmpty()
          ? QStringLiteral("Unable to decode frame %1: %2")
                .arg(index)
                .arg(request.filePath)
          : reader.errorString();
      return result;
    }

    image = transformFrame(std::move(image), request);
    if (image.isNull()) {
      result.frames.clear();
      result.delays.clear();
      result.errorString = QStringLiteral("Unable to transform frame %1: %2")
                               .arg(index)
                               .arg(request.filePath);
      return result;
    }
    result.frames.append(std::move(image));
    result.delays.append((std::max)(0, reader.nextImageDelay()));

    if (reportedFrames <= 0) {
      break;
    }
  }

  return result;
}
