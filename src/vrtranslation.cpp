/*
 * <Qurcuma VR translations: languages of the headset panels.>
 * Copyright (C) 2015 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "vrtranslation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QTranslator>

namespace {

const QString kPrefix = QStringLiteral("qurcuma_vr_");

/// Folders searched for qurcuma_vr_<code>.qm, the first match wins: beside the executable, then built in.
QStringList searchDirs()
{
    return { QCoreApplication::applicationDirPath() + QStringLiteral("/translations"), QStringLiteral(":/i18n") };
}

QString qmFile(const QString& code)
{
    for (const QString& dir : searchDirs()) {
        const QString path = dir + QLatin1Char('/') + kPrefix + code + QStringLiteral(".qm");
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

// Owned by the application; installed for the whole process (qsTrId asks QCoreApplication).
QTranslator* s_english = nullptr;
QTranslator* s_language = nullptr;

} // namespace

namespace VrTranslation {

// Claude Generated 2026
QStringList availableLanguages()
{
    QStringList codes;
    for (const QString& dir : searchDirs()) {
        const QStringList files = QDir(dir).entryList({ kPrefix + QStringLiteral("*.qm") }, QDir::Files);
        for (const QString& file : files) {
            const QString code = file.mid(kPrefix.size()).chopped(3);
            if (!code.isEmpty() && !codes.contains(code))
                codes.append(code);
        }
    }
    codes.removeAll(QStringLiteral("en"));
    codes.sort();
    codes.prepend(QStringLiteral("en"));
    return codes;
}

// Claude Generated 2026 - QLocale("en").nativeLanguageName() is "American English", hence the exception.
QString nativeName(const QString& code)
{
    if (code == QLatin1String("en"))
        return QStringLiteral("English");
    QString name = QLocale(code).nativeLanguageName();
    if (name.isEmpty())
        return code;
    name[0] = name[0].toUpper();   // "українська" -> "Українська"
    return name;
}

// Claude Generated 2026
QString defaultLanguage()
{
    const QStringList available = availableLanguages();
    for (const QString& ui : QLocale::system().uiLanguages()) {
        const QString code = QLocale::languageToCode(QLocale(ui).language());
        if (available.contains(code))
            return code;
    }
    return QStringLiteral("en");
}

// Claude Generated 2026 - QCoreApplication searches the translator installed last first, so the
// chosen language goes on top of English.
QString install(const QString& code)
{
    if (!s_english) {
        s_english = new QTranslator(QCoreApplication::instance());
        if (s_english->load(qmFile(QStringLiteral("en"))))
            QCoreApplication::installTranslator(s_english);
        else
            qWarning("VR translations: qurcuma_vr_en.qm not found, the headset shows text IDs");
    }
    if (s_language) {
        QCoreApplication::removeTranslator(s_language);
        delete s_language;
        s_language = nullptr;
    }
    if (code.isEmpty() || code == QLatin1String("en"))
        return QStringLiteral("en");

    const QString path = qmFile(code);
    auto* translator = new QTranslator(QCoreApplication::instance());
    if (path.isEmpty() || !translator->load(path)) {
        qWarning("VR translations: no usable qurcuma_vr_%s.qm, using English", qPrintable(code));
        delete translator;
        return QStringLiteral("en");
    }
    QCoreApplication::installTranslator(translator);
    s_language = translator;
    return code;
}

} // namespace VrTranslation
