#ifndef BACKGROUNDPOSITIONS_H
#define BACKGROUNDPOSITIONS_H

#include <QString>
#include <QStringList>
#include <QVector>

// Position names a background can offer and the image file stems that stand
// for them in the background folder (pre-2.8 layout: defenseempty.webp -> def).
namespace BackgroundPositions {

struct DefaultPosition
{
  QString stem;
  QString pos;
};

// In the order the position dropdown lists them.
const QVector<DefaultPosition> &defaults();

// Image suffixes a background image can use.
const QStringList &imageSuffixes();

// True when fileNames (plain names inside the background folder) contain an
// image for stem, e.g. "defenseempty.webp" for "defenseempty".
bool hasImage(const QStringList &fileNames, const QString &stem);

// Positions the listed files provide, in defaults() order.
QStringList fromFileNames(const QStringList &fileNames);

} // namespace BackgroundPositions

#endif // BACKGROUNDPOSITIONS_H
