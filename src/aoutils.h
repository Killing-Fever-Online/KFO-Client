#ifndef AOUTILS_H
#define AOUTILS_H

#include <QRegularExpression>
#include <QSettings>

namespace AOUtils
{
/**
 * @brief Migrates the effects from the old format to version 2.
 * @param QSettings object reference of the old effects.ini
 */
void migrateEffects(QSettings &p_fileName);

/**
 * @brief Returns the regular expression used to find http(s) links in text.
 */
const QRegularExpression &urlRegex();
};

#endif // AOUTILS_H
