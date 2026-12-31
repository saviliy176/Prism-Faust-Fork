// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2024 Tayou <git@tayou.org>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "ThemeManager.h"

#include <QApplication>
#include <QDir>
#include <QDirListing>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <utility>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "ui/themes/BrightTheme.h"
#include "ui/themes/BuiltinThemes.h"
#include "ui/themes/CatPack.h"
#include "ui/themes/CustomTheme.h"
#include "ui/themes/DarkTheme.h"
#include "ui/themes/FaustTheme.h"
#include "ui/themes/SystemTheme.h"

namespace {

QString sanitizeThemeId(const QString& raw)
{
    QString id = raw.trimmed().toLower();
    id.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("_"));
    while (id.startsWith(QLatin1Char('_'))) {
        id.remove(0, 1);
    }
    while (id.endsWith(QLatin1Char('_'))) {
        id.chop(1);
    }
    if (id.isEmpty()) {
        id = QStringLiteral("custom_theme");
    }
    return id;
}

bool readJsonObjectFile(const QString& filePath, QJsonObject& outObj, QString* outError = nullptr)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (outError) {
            *outError = QStringLiteral("Could not open '%1': %2").arg(filePath, file.errorString());
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (outError) {
            *outError = QStringLiteral("Invalid JSON in '%1': %2").arg(filePath, parseError.errorString());
        }
        return false;
    }

    outObj = doc.object();
    return true;
}

bool isDarkPalette(const QPalette& pal)
{
    return pal.window().color().lightnessF() < 0.5;
}

QString resolveDefaultThemeId()
{
    if (QGuiApplication::styleHints()) {
        return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light ? QStringLiteral("daylight_studio")
                                                                                      : QStringLiteral("emerald_forge");
    }
    return QStringLiteral("emerald_forge");
}

}  // namespace

ThemeManager::ThemeManager(QObject* parent) : QObject(parent), m_tokens(BuiltinThemes::emeraldForge())
{
    QIcon::setFallbackThemeName(QIcon::themeName());
    auto searchPaths = QIcon::themeSearchPaths();
    searchPaths.removeOne(QStringLiteral(":/icons"));
    searchPaths.prepend(m_iconThemeFolder.path());
    searchPaths.prepend(QStringLiteral(":/icons"));
    QIcon::setThemeSearchPaths(searchPaths);

    themeDebugLog() << "Determining System Widget Theme...";
    const auto* style = QApplication::style();
    m_defaultStyle = style->objectName();
    themeDebugLog() << "System theme seems to be:" << m_defaultStyle;

    m_defaultPalette = QApplication::palette();

    FaustTheme::captureSystemFontIfNeeded();
    initializeThemes();
    initializeCatPacks();
}

ThemeManager::~ThemeManager()
{
    stopSettingNewWindowColorsOnMac();
}

/// @brief Adds the Theme to the list of themes
/// @param theme The Theme to add
/// @return Theme ID
QString ThemeManager::addTheme(std::unique_ptr<ITheme> theme)
{
    const QString id = theme->id();
    if (!m_themes.contains(id)) {
        m_themes.emplace(id, std::move(theme));
        m_themeOrder.append(id);
    } else {
        themeWarningLog() << "Theme(" << id << ") not added to prevent id duplication";
    }
    return id;
}

/// @brief Gets the Theme from the List via ID
/// @param themeId Theme ID of theme to fetch
/// @return Theme at themeId or nullptr
ITheme* ThemeManager::getTheme(const QString& themeId) const
{
    const auto it = m_themes.find(themeId);
    return it != m_themes.end() ? it->second.get() : nullptr;
}

QString ThemeManager::addIconTheme(IconTheme theme)
{
    const QString id = theme.id();
    if (!m_icons.contains(id)) {
        m_icons.emplace(id, std::move(theme));
    } else {
        themeWarningLog() << "IconTheme(" << id << ") not added to prevent id duplication";
    }
    return id;
}

void ThemeManager::initializeThemes()
{
    initializeIcons();
    initializeWidgets();
}

void ThemeManager::initializeIcons()
{
    themeDebugLog() << "<> Initializing Icon Themes";

    for (const QString& id : s_builtinIcons) {
        IconTheme theme(id, QStringLiteral(":/icons/%1").arg(id));
        if (!theme.load()) {
            themeWarningLog() << "Couldn't load built-in icon theme" << id;
            continue;
        }

        addIconTheme(std::move(theme));
        themeDebugLog() << "Loaded Built-In Icon Theme" << id;
    }

    if (!m_iconThemeFolder.mkpath(QStringLiteral("."))) {
        themeWarningLog() << "Couldn't create icon theme folder";
    }
    themeDebugLog() << "Icon Theme Folder Path:" << m_iconThemeFolder.absolutePath();

    for (const auto& entry :
         QDirListing(m_iconThemeFolder.path(), QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QDir dir(entry.filePath());
        IconTheme theme(dir.dirName(), dir.path());
        if (!theme.load()) {
            continue;
        }

        addIconTheme(std::move(theme));
        themeDebugLog() << "Loaded Custom Icon Theme from" << dir.path();
    }

    themeDebugLog() << "<> Icon themes initialized.";
}

bool ThemeManager::tryLoadFaustJsonTheme(const QFileInfo& jsonInfo,
                                         const QStringList& searchPaths,
                                         QString* outId,
                                         QString* outError)
{
    QJsonObject root;
    if (!readJsonObjectFile(jsonInfo.absoluteFilePath(), root, outError)) {
        return false;
    }

    const QString schema = root.value(QStringLiteral("schema")).toString();
    if (schema != QLatin1String("faust-v2") && schema != QLatin1String("faust-v1")) {
        if (outError) {
            *outError = QStringLiteral("Not a faust-v2 or faust-v1 theme manifest.");
        }
        return false;
    }

    const bool isDark = root.value(QStringLiteral("isDark")).toBool(true);
    const DesignTokens fallback = isDark ? BuiltinThemes::emeraldForge() : BuiltinThemes::daylightStudio();

    QString parseWarning;
    DesignTokens parsed = DesignTokens::fromJson(root, fallback, &parseWarning);
    if (!parseWarning.isEmpty()) {
        themeWarningLog() << "Theme warning in" << jsonInfo.absoluteFilePath() << ":" << parseWarning;
    }

    if (parsed.id.isEmpty()) {
        parsed.id = sanitizeThemeId(jsonInfo.baseName());
    }

    const QString candidateId = parsed.id;
    if (m_themes.contains(candidateId)) {
        if (outError) {
            *outError = QStringLiteral("Theme ID '%1' already exists.").arg(candidateId);
        }
        themeWarningLog() << "Theme(" << candidateId << ") from" << jsonInfo.absoluteFilePath() << "skipped to prevent id duplication";
        return false;
    }

    const QString id = addTheme(std::make_unique<FaustTheme>(std::move(parsed), searchPaths));
    const QString canonical = jsonInfo.canonicalFilePath();
    m_customThemeFiles.insert(id, canonical.isEmpty() ? jsonInfo.absoluteFilePath() : canonical);
    if (outId) {
        *outId = id;
    }
    return true;
}

void ThemeManager::initializeWidgets()
{
    themeDebugLog() << "<> Initializing Curated Faust Themes";
    for (DesignTokens tokens : BuiltinThemes::all()) {
        themeDebugLog() << "Loading Faust Theme:" << addTheme(std::make_unique<FaustTheme>(std::move(tokens)));
    }

    themeDebugLog() << "<> Initializing Legacy Built-in Themes";
    themeDebugLog() << "Loading Built-in Theme:" << addTheme(std::make_unique<SystemTheme>(m_defaultStyle, m_defaultPalette, true));
    const QString darkThemeId = addTheme(std::make_unique<DarkTheme>());
    themeDebugLog() << "Loading Built-in Theme:" << darkThemeId;
    themeDebugLog() << "Loading Built-in Theme:" << addTheme(std::make_unique<BrightTheme>());

    themeDebugLog() << "<> Initializing System Widget Themes";
    const QStringList styles = QStyleFactory::keys();
    for (const auto& st : styles) {
#ifdef Q_OS_WINDOWS
        if (QSysInfo::productVersion() != QLatin1String("11") && st == QLatin1String("windows11")) {
            continue;
        }
#endif
        themeDebugLog() << "Loading System Theme:" << addTheme(std::make_unique<SystemTheme>(st, m_defaultPalette, false));
    }

    if (!m_applicationThemeFolder.mkpath(QStringLiteral("."))) {
        themeWarningLog() << "Couldn't create theme folder";
    }
    themeDebugLog() << "Theme Folder Path:" << m_applicationThemeFolder.absolutePath();

    // Load standalone *.json faust-v1 themes dropped directly into themes/
    for (const auto& fileEntry :
         QDirListing(m_applicationThemeFolder.path(), { QStringLiteral("*.json") },
                     QDirListing::IteratorFlag::FilesOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QFileInfo info(fileEntry.absoluteFilePath());
        QString loadedId;
        if (tryLoadFaustJsonTheme(info, {}, &loadedId)) {
            themeDebugLog() << "Loaded standalone Faust JSON Theme:" << loadedId << "from" << info.absoluteFilePath();
        }
    }

    for (const auto& directoryEntry :
         QDirListing(m_applicationThemeFolder.path(), QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QDir dir(directoryEntry.filePath());
        const QFileInfo faustJson(dir.absoluteFilePath(QStringLiteral("faust-theme.json")));
        const QFileInfo themeJson(dir.absoluteFilePath(QStringLiteral("theme.json")));
        const QString resourcesPath = dir.absoluteFilePath(QStringLiteral("resources"));
        const QStringList resPaths = QFileInfo::exists(resourcesPath) ? QStringList{ resourcesPath } : QStringList{};

        if (faustJson.exists() && tryLoadFaustJsonTheme(faustJson, resPaths)) {
            themeDebugLog() << "Loading Faust JSON Theme from:" << faustJson.absoluteFilePath();
        } else if (themeJson.exists()) {
            // Check if theme.json uses schema "faust-v1"
            QString loadedId;
            if (tryLoadFaustJsonTheme(themeJson, resPaths, &loadedId)) {
                themeDebugLog() << "Loading Faust v1 theme.json:" << loadedId << "from" << themeJson.absoluteFilePath();
            } else {
                // Legacy Prism Launcher "theme.json"
                QFileInfo mutableInfo(themeJson);
                themeDebugLog() << "Loading Legacy JSON Theme from:" << mutableInfo.absoluteFilePath();
                addTheme(std::make_unique<CustomTheme>(getTheme(darkThemeId), mutableInfo, true));
            }
        } else {
            // Pure QSS Themes
            for (const auto& stylesheetEntry :
                 QDirListing(dir.absoluteFilePath(QString()), { QStringLiteral("*.qss"), QStringLiteral("*.css") },
                             QDirListing::IteratorFlag::FilesOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
                QFileInfo customThemeFileInfo(stylesheetEntry.absoluteFilePath());
                themeDebugLog() << "Loading QSS Theme from:" << customThemeFileInfo.absoluteFilePath();
                addTheme(std::make_unique<CustomTheme>(getTheme(darkThemeId), customThemeFileInfo, false));
            }
        }
    }

    themeDebugLog() << "<> Widget themes initialized.";
}

#ifndef Q_OS_MACOS
void ThemeManager::setTitlebarColorOnMac(WId windowId, const QColor& color) {}
void ThemeManager::setTitlebarColorOfAllWindowsOnMac(const QColor& color) {}
void ThemeManager::stopSettingNewWindowColorsOnMac() {}
#endif

QList<IconTheme*> ThemeManager::getValidIconThemes()
{
    QList<IconTheme*> ret;
    ret.reserve(static_cast<qsizetype>(m_icons.size()));
    for (auto&& [id, theme] : m_icons) {
        ret.append(&theme);
    }
    return ret;
}

QList<ITheme*> ThemeManager::getValidApplicationThemes()
{
    QList<ITheme*> ret;
    ret.reserve(static_cast<qsizetype>(m_themes.size()));
    for (const QString& id : m_themeOrder) {
        if (auto* theme = getTheme(id)) {
            ret.append(theme);
        }
    }
    return ret;
}

QList<CatPack*> ThemeManager::getValidCatPacks()
{
    QList<CatPack*> ret;
    ret.reserve(static_cast<qsizetype>(m_catPacks.size()));
    for (auto&& [id, theme] : m_catPacks) {
        ret.append(theme.get());
    }
    return ret;
}

bool ThemeManager::isValidIconTheme(const QString& id)
{
    return !id.isEmpty() && m_icons.contains(id);
}

bool ThemeManager::isValidApplicationTheme(const QString& id)
{
    return !id.isEmpty() && m_themes.contains(id);
}

QDir ThemeManager::getIconThemesFolder()
{
    return m_iconThemeFolder;
}

QDir ThemeManager::getApplicationThemesFolder()
{
    return m_applicationThemeFolder;
}

QDir ThemeManager::getCatPacksFolder()
{
    return m_catPacksFolder;
}

void ThemeManager::setIconTheme(const QString& name)
{
    if (!m_icons.contains(name)) {
        themeWarningLog() << "Tried to set invalid icon theme:" << name;
        return;
    }

    QIcon::setThemeName(name);
}

DesignTokens ThemeManager::deriveFallbackTokens(ITheme* theme, const QPalette& palette) const
{
    const bool dark = isDarkPalette(palette);
    DesignTokens t = dark ? BuiltinThemes::emeraldForge() : BuiltinThemes::daylightStudio();
    t.id = theme ? theme->id() : QStringLiteral("system");
    t.name = theme ? theme->name() : QStringLiteral("System");
    t.description = theme ? theme->tooltip() : QString();
    t.isDark = dark;
    t.canvasBg = palette.color(QPalette::Window);
    t.bgDeep = t.canvasBg;
    t.bgMid = t.canvasBg;
    t.cardBg = palette.color(QPalette::Base);
    t.surfaceSolid = t.cardBg;
    t.surfaceGlass = t.cardBg;
    t.surfaceGlass.setAlpha(dark ? 200 : 228);
    t.raisedBg = palette.color(QPalette::Button);
    t.sidebarBg = palette.color(QPalette::AlternateBase);
    t.textPrimary = palette.color(QPalette::WindowText);
    t.accent = palette.color(QPalette::Highlight);
    t.accent2 = t.accent;
    t.info = t.accent;
    t.bgGlow1 = t.accent;
    t.bgGlow2 = t.accent2;
    t.accentText = DesignTokens::bestForegroundFor(t.accent, QColor(QStringLiteral("#060A14")), QColor(QStringLiteral("#FFFFFF")));
    return t;
}

void ThemeManager::setApplicationTheme(const QString& name, bool initial)
{
    auto themeIter = m_themes.find(name);
    if (themeIter == m_themes.end()) {
        themeWarningLog() << "Tried to set invalid theme:" << name;
        return;
    }

    ITheme* theme = themeIter->second.get();
    themeDebugLog() << "applying theme" << theme->name();

    if (!initial) {
        emit themeAboutToChange(name);
    }

    theme->apply(initial);
    setTitlebarColorOfAllWindowsOnMac(qApp->palette().window().color());

    m_currentThemeId = name;
    if (auto* faust = dynamic_cast<FaustTheme*>(theme)) {
        m_tokens = faust->tokens();
    } else {
        FaustTheme::applyFontOverride(DesignTokens::withOverridesApplied(deriveFallbackTokens(theme, qApp->palette())));
        m_tokens = DesignTokens::withOverridesApplied(deriveFallbackTokens(theme, qApp->palette()));
    }

    DesignTokens::setCurrent(m_tokens);
    m_logColors = theme->logColorScheme();

    emit tokensChanged(m_tokens);
    emit themeApplied(name);
}

void ThemeManager::applyCurrentlySelectedTheme(bool initial)
{
    auto* settings = APPLICATION->settings();
    setIconTheme(settings->get(QStringLiteral("IconTheme")).toString());
    themeDebugLog() << "<> Icon theme set.";

    QString applicationTheme = settings->get(QStringLiteral("ApplicationTheme")).toString();
    if (applicationTheme.isEmpty()) {
        applicationTheme = resolveDefaultThemeId();
    } else if (!isValidApplicationTheme(applicationTheme)) {
        // Resolve legacy v1 theme IDs (e.g. graphite_dark, warm_paper) seamlessly onto v2 themes
        const DesignTokens mapped = BuiltinThemes::findById(applicationTheme);
        applicationTheme = isValidApplicationTheme(mapped.id) ? mapped.id : resolveDefaultThemeId();
    } else if (!settings->get(QStringLiteral("UiLegacyMode")).toBool() && !isFaustTheme(applicationTheme)) {
        // Showcase the vibrant flagship Faust theme when migrating from stock Prism system styles
        applicationTheme = resolveDefaultThemeId();
    }
    if (!isValidApplicationTheme(applicationTheme)) {
        applicationTheme = m_defaultStyle;
    }
    setApplicationTheme(applicationTheme, initial);
    themeDebugLog() << "<> Application theme set.";
}

DesignTokens ThemeManager::baseTokensForTheme(const QString& themeId) const
{
    if (auto* theme = getTheme(themeId)) {
        if (auto* faust = dynamic_cast<FaustTheme*>(theme)) {
            return faust->baseTokens();
        }
        return deriveFallbackTokens(theme, theme->colorScheme());
    }
    return BuiltinThemes::findById(themeId);
}

bool ThemeManager::isFaustTheme(const QString& themeId) const
{
    return dynamic_cast<FaustTheme*>(getTheme(themeId)) != nullptr;
}

bool ThemeManager::isCustomFaustTheme(const QString& themeId) const
{
    return !themeId.isEmpty() && m_customThemeFiles.contains(themeId);
}

QList<DesignTokens> ThemeManager::customFaustThemes() const
{
    QList<DesignTokens> result;
    for (const QString& id : m_themeOrder) {
        if (!m_customThemeFiles.contains(id)) {
            continue;
        }
        if (auto* faust = dynamic_cast<FaustTheme*>(getTheme(id))) {
            result.append(faust->baseTokens());
        }
    }
    return result;
}

bool ThemeManager::saveCustomTheme(const DesignTokens& tokens, QString* outThemeId, QString* outError)
{
    const QString trimmedName = tokens.name.trimmed();
    if (trimmedName.isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("Theme name cannot be empty.");
        }
        return false;
    }

    DesignTokens saved = tokens;
    saved.name = trimmedName;
    saved.description = tokens.description.trimmed();
    saved.author = tokens.author.trimmed();

    QString id;
    QString destFile;
    QStringList existingSearchPaths;
    const bool editingExisting = !tokens.id.isEmpty() && isCustomFaustTheme(tokens.id);

    if (editingExisting) {
        id = tokens.id;
        destFile = m_customThemeFiles.value(id);
        if (auto* existing = dynamic_cast<FaustTheme*>(getTheme(id))) {
            existingSearchPaths = existing->searchPaths();
        }
    } else {
        const QString seed = tokens.id.isEmpty() ? trimmedName : tokens.id;
        QString slug = sanitizeThemeId(seed);
        bool isBuiltin = false;
        BuiltinThemes::findById(slug, &isBuiltin);
        if (isBuiltin || (m_themes.contains(slug) && !isCustomFaustTheme(slug))) {
            slug = QStringLiteral("custom_") + slug;
        }
        if (m_themes.contains(slug)) {
            int suffix = 2;
            while (m_themes.contains(QStringLiteral("%1_%2").arg(slug).arg(suffix))) {
                ++suffix;
            }
            slug = QStringLiteral("%1_%2").arg(slug).arg(suffix);
        }
        id = slug;
        if (!m_applicationThemeFolder.mkpath(QStringLiteral("."))) {
            if (outError) {
                *outError = QStringLiteral("Could not create themes folder '%1'.").arg(m_applicationThemeFolder.absolutePath());
            }
            return false;
        }
        destFile = m_applicationThemeFolder.filePath(id + QStringLiteral(".json"));
    }

    saved.id = id;
    saved.effectMode = saved.defaultEffect;

    const QFileInfo destInfo(destFile);
    if (!destInfo.dir().mkpath(QStringLiteral("."))) {
        if (outError) {
            *outError = QStringLiteral("Could not create folder for '%1'.").arg(destFile);
        }
        return false;
    }

    QFile outFile(destFile);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError) {
            *outError = QStringLiteral("Could not write '%1': %2").arg(destFile, outFile.errorString());
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(saved.toJson()).toJson(QJsonDocument::Indented);
    if (outFile.write(payload) != payload.size()) {
        if (outError) {
            *outError = QStringLiteral("Failed to write complete JSON theme to '%1'.").arg(destFile);
        }
        return false;
    }
    outFile.close();

    const QString canonical = QFileInfo(destFile).canonicalFilePath();
    m_customThemeFiles.insert(id, canonical.isEmpty() ? destInfo.absoluteFilePath() : canonical);

    if (m_themes.contains(id)) {
        m_themes[id] = std::make_unique<FaustTheme>(saved, existingSearchPaths);
    } else {
        addTheme(std::make_unique<FaustTheme>(saved, existingSearchPaths));
    }

    if (outThemeId) {
        *outThemeId = id;
    }
    return true;
}

bool ThemeManager::deleteCustomTheme(const QString& themeId, QString* outError)
{
    if (!isCustomFaustTheme(themeId)) {
        if (outError) {
            *outError = QStringLiteral("Built-in themes cannot be deleted.");
        }
        return false;
    }

    const QString filePath = m_customThemeFiles.value(themeId);
    const QFileInfo info(filePath);
    if (info.exists() && !QFile::remove(filePath)) {
        if (outError) {
            *outError = QStringLiteral("Could not delete '%1'.").arg(filePath);
        }
        return false;
    }

    // Clean up an empty dedicated theme subfolder created by importThemeJson
    QDir parentDir = info.dir();
    if (parentDir.canonicalPath() != m_applicationThemeFolder.canonicalPath() && parentDir.isEmpty()) {
        m_applicationThemeFolder.rmdir(parentDir.dirName());
    }

    const bool wasActive = (m_currentThemeId == themeId);
    m_customThemeFiles.remove(themeId);
    m_themeOrder.removeAll(themeId);
    m_themes.erase(themeId);

    if (wasActive) {
        QString fallbackId = QStringLiteral("emerald_forge");
        if (!isValidApplicationTheme(fallbackId)) {
            fallbackId = m_themeOrder.isEmpty() ? m_defaultStyle : m_themeOrder.first();
        }
        if (APPLICATION && APPLICATION->settings()) {
            APPLICATION->settings()->set(QStringLiteral("ApplicationTheme"), fallbackId);
        }
        if (isValidApplicationTheme(fallbackId)) {
            setApplicationTheme(fallbackId);
        }
    }

    return true;
}

void ThemeManager::applyCustomizationOverrides()
{
    ITheme* theme = getTheme(m_currentThemeId);
    if (!theme) {
        m_tokens = DesignTokens::withOverridesApplied(m_tokens);
        DesignTokens::setCurrent(m_tokens);
        emit tokensChanged(m_tokens);
        return;
    }

    if (auto* faust = dynamic_cast<FaustTheme*>(theme)) {
        faust->refreshEffectiveTokens();
        m_tokens = faust->tokens();
        DesignTokens::setCurrent(m_tokens);
        FaustTheme::applyFontOverride(m_tokens);
        QApplication::setPalette(faust->colorScheme());
        APPLICATION->setStyleSheet(faust->appStyleSheet());
        m_logColors = faust->logColorScheme();
    } else {
        m_tokens = DesignTokens::withOverridesApplied(deriveFallbackTokens(theme, theme->colorScheme()));
        DesignTokens::setCurrent(m_tokens);
        FaustTheme::applyFontOverride(m_tokens);
    }

    emit tokensChanged(m_tokens);
}

bool ThemeManager::importThemeJson(const QString& filePath, QString* outThemeId, QString* outError)
{
    QJsonObject root;
    if (!readJsonObjectFile(filePath, root, outError)) {
        return false;
    }

    const QString schema = root.value(QStringLiteral("schema")).toString(QStringLiteral("faust-v2"));
    if (schema != QLatin1String("faust-v2") && schema != QLatin1String("faust-v1")) {
        if (outError) {
            *outError = QStringLiteral("Unsupported theme schema '%1' (expected 'faust-v2' or 'faust-v1').").arg(schema);
        }
        return false;
    }

    const bool isDark = root.value(QStringLiteral("isDark")).toBool(true);
    const DesignTokens fallback = isDark ? BuiltinThemes::emeraldForge() : BuiltinThemes::daylightStudio();

    QString parseError;
    DesignTokens imported = DesignTokens::fromJson(root, fallback, &parseError);
    if (!root.contains(QStringLiteral("colors")) || !root.value(QStringLiteral("colors")).isObject()) {
        if (outError) {
            *outError = parseError.isEmpty() ? QStringLiteral("Theme JSON is missing a 'colors' object.") : parseError;
        }
        return false;
    }

    QFileInfo srcInfo(filePath);
    QString rawId = imported.id.isEmpty() ? srcInfo.baseName() : imported.id;
    QString id = sanitizeThemeId(rawId);

    // Avoid overwriting built-in theme IDs on import
    bool isBuiltin = false;
    BuiltinThemes::findById(id, &isBuiltin);
    if (isBuiltin) {
        id += QStringLiteral("_custom");
    }
    imported.id = id;
    if (imported.name.isEmpty()) {
        imported.name = srcInfo.baseName();
    }

    const QString destDirPath = m_applicationThemeFolder.absoluteFilePath(id);
    QDir destDir(destDirPath);
    if (!destDir.mkpath(QStringLiteral("."))) {
        if (outError) {
            *outError = QStringLiteral("Could not create theme folder '%1'.").arg(destDirPath);
        }
        return false;
    }

    const QString destFile = destDir.absoluteFilePath(QStringLiteral("faust-theme.json"));
    QFile outFile(destFile);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError) {
            *outError = QStringLiteral("Could not write '%1': %2").arg(destFile, outFile.errorString());
        }
        return false;
    }

    outFile.write(QJsonDocument(imported.toJson()).toJson(QJsonDocument::Indented));
    outFile.close();

    // Register or replace immediately in memory
    if (m_themes.contains(id)) {
        m_themes[id] = std::make_unique<FaustTheme>(imported);
    } else {
        addTheme(std::make_unique<FaustTheme>(imported));
    }

    const QString canonicalDest = QFileInfo(destFile).canonicalFilePath();
    m_customThemeFiles.insert(id, canonicalDest.isEmpty() ? destFile : canonicalDest);

    if (outThemeId) {
        *outThemeId = id;
    }
    if (outError && !parseError.isEmpty()) {
        *outError = parseError;
    }
    return true;
}

bool ThemeManager::exportThemeJson(const QString& themeId, const QString& filePath, QString* outError) const
{
    DesignTokens exportTokens = (themeId == m_currentThemeId) ? m_tokens : baseTokensForTheme(themeId);
    if (exportTokens.id.isEmpty()) {
        exportTokens.id = sanitizeThemeId(themeId);
    }

    QFile outFile(filePath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError) {
            *outError = QStringLiteral("Could not write '%1': %2").arg(filePath, outFile.errorString());
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(exportTokens.toJson()).toJson(QJsonDocument::Indented);
    if (outFile.write(payload) != payload.size()) {
        if (outError) {
            *outError = QStringLiteral("Failed to write complete JSON theme to '%1'.").arg(filePath);
        }
        return false;
    }

    outFile.close();
    return true;
}

QString ThemeManager::getCatPack(const QString& catName)
{
    auto catIter = m_catPacks.find(!catName.isEmpty() ? catName : APPLICATION->settings()->get(QStringLiteral("BackgroundCat")).toString());
    if (catIter != m_catPacks.end()) {
        auto& catPack = catIter->second;
        themeDebugLog() << "applying catpack" << catPack->id();
        return catPack->path();
    }
    themeWarningLog() << "Tried to get invalid catPack:" << catName;

    return m_catPacks.begin()->second->path();
}

QString ThemeManager::addCatPack(std::unique_ptr<CatPack> catPack)
{
    const QString id = catPack->id();
    if (!m_catPacks.contains(id)) {
        m_catPacks.emplace(id, std::move(catPack));
    } else {
        themeWarningLog() << "CatPack(" << id << ") not added to prevent id duplication";
    }
    return id;
}

void ThemeManager::initializeCatPacks()
{
    const QList<std::pair<QString, QString>> defaultCats{ { QStringLiteral("kitteh"), QObject::tr("Background Cat (from MultiMC)") },
                                                          { QStringLiteral("rory"), QObject::tr("Rory ID 11 (drawn by Ashtaka)") },
                                                          { QStringLiteral("rory-flat"), QObject::tr("Rory ID 11 (flat edition, drawn by Ashtaka)") },
                                                          { QStringLiteral("teawie"), QObject::tr("Teawie (drawn by SympathyTea)") } };
    for (const auto& [id, name] : defaultCats) {
        addCatPack(std::make_unique<BasicCatPack>(id, name));
    }
    if (!m_catPacksFolder.mkpath(QStringLiteral("."))) {
        themeWarningLog() << "Couldn't create catpacks folder";
    }
    themeDebugLog() << "CatPacks Folder Path:" << m_catPacksFolder.absolutePath();

    QStringList supportedImageFormats;
    for (const auto& format : QImageReader::supportedImageFormats()) {
        supportedImageFormats.append(QStringLiteral("*.") + QString::fromLatin1(format));
    }
    auto loadFiles = [this, supportedImageFormats](const QDir& dir) {
        for (const auto& entry : QDirListing(dir.absoluteFilePath(QString()), supportedImageFormats,
                                             QDirListing::IteratorFlag::FilesOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
            QFileInfo customCatFileInfo(entry.absoluteFilePath());
            themeDebugLog() << "Loading CatPack from:" << customCatFileInfo.absoluteFilePath();
            addCatPack(std::make_unique<FileCatPack>(customCatFileInfo));
        }
    };

    loadFiles(m_catPacksFolder);

    for (const auto& dirEntry :
         QDirListing(m_catPacksFolder.path(), QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QDir dir(dirEntry.filePath());
        QFileInfo manifest(dir.absoluteFilePath(QStringLiteral("catpack.json")));
        if (manifest.isFile()) {
            themeDebugLog() << "Loading background manifest from:" << manifest.absoluteFilePath();
            auto catPack = JsonCatPack::create(manifest);
            if (!catPack) {
                themeWarningLog() << "Couldn't load catpack json:" << catPack.error();
            } else {
                addCatPack(std::move(*catPack));
            }
        } else {
            loadFiles(dir);
        }
    }
}

void ThemeManager::refresh()
{
    m_themes.clear();
    m_themeOrder.clear();
    m_customThemeFiles.clear();
    m_icons.clear();
    m_catPacks.clear();

    initializeThemes();
    initializeCatPacks();
}
