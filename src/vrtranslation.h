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
#pragma once

#include <QString>
#include <QStringList>

/**
 * @brief Languages of the headset panels (Claude Generated 2026).
 *
 * The VR QML marks its texts with qsTrId("vr.<panel>.<item>") and the English default text in a
 * "//%" comment. lrelease turns translations/qurcuma_vr_<code>.ts into qurcuma_vr_<code>.qm, built
 * into the program under :/i18n. A .qm in a "translations" folder beside the executable is used
 * instead of the built-in one, so a language can be added or corrected without a rebuild.
 *
 * English (qurcuma_vr_en.qm, the default texts) is always installed underneath the chosen
 * language, so a text the translation lacks shows in English rather than as its ID.
 */
namespace VrTranslation {

/// Language codes with a VR translation, "en" first, the others sorted.
QStringList availableLanguages();

/// Name of the language in itself ("English", "Deutsch"), for the language choice.
QString nativeName(const QString& code);

/// First of the system's UI languages that has a translation, else "en".
QString defaultLanguage();

/// Install the translation for @p code over English (process-wide, QCoreApplication translators).
/// Returns the code in use: "en" when @p code has no .qm file.
QString install(const QString& code);

} // namespace VrTranslation
