#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

Settings &Settings::instance()
{
    static Settings s;
    return s;
}

// The folder the user sees the program in: next to the .exe, or next to the
// AppImage file rather than inside its temporary mount.
static QString programDir()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return appImage.isEmpty() ? QCoreApplication::applicationDirPath() : QFileInfo(appImage).absolutePath();
}

bool Settings::portable()
{
    static const bool p = [] {
        const QDir d(programDir());
        return d.exists(QStringLiteral("portable")) || d.exists(QStringLiteral("portable.txt"));
    }();
    return p;
}

QString Settings::configDir()
{
    if (portable())
        return programDir() + QStringLiteral("/data");
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString Settings::dataDir()
{
    if (portable())
        return programDir() + QStringLiteral("/data");
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

static QSettings *openIni()
{
    QDir().mkpath(Settings::configDir());
    return new QSettings(Settings::configDir() + QStringLiteral("/settings.ini"), QSettings::IniFormat);
}

void Settings::load()
{
    std::unique_ptr<QSettings> s(openIni());
    loadFrom(*s);
}

void Settings::loadFrom(QSettings &ini)
{
    QSettings *s = &ini;
    const Settings d; // defaults
    // Up to 1.2 the first group was called "general", which QSettings writes
    // as [%General] but reads back as "General", so it never loaded. Values
    // still stored that way are picked up once.
    auto value = [&](const char *k, const QVariant &def) {
        const QString key = QLatin1String(k);
        if (!s->contains(key) && key.startsWith(u"app/")) {
            const QString old = QStringLiteral("General/") + key.mid(4);
            if (s->contains(old))
                return s->value(old);
        }
        return s->value(key, def);
    };
    auto str = [&](const char *k, const QString &def) { return value(k, def).toString(); };
    auto bl = [&](const char *k, bool def) { return value(k, def).toBool(); };
    auto in = [&](const char *k, int def) { return value(k, def).toInt(); };

    language = str("app/language", d.language);
    restoreSession = bl("app/restoreSession", d.restoreSession);
    secondLaunchNewWindow = bl("app/secondLaunchNewWindow", d.secondLaunchNewWindow);
    confirmClose = bl("app/confirmClose", d.confirmClose);
    closedMax = qBound(0, in("app/closedMax", d.closedMax), 200);
    closedDays = qBound(1, in("app/closedDays", d.closedDays), 365);
    historyEnabled = bl("app/historyEnabled", d.historyEnabled);
    historyMinutes = qBound(1, in("app/historyMinutes", d.historyMinutes), 240);
    historyMax = qBound(1, in("app/historyMax", d.historyMax), 500);
    autosaveMs = qBound(100, in("app/autosaveMs", d.autosaveMs), 10000);

    theme = str("appearance/theme", d.theme);
    themeLight = str("appearance/themeLight", d.themeLight);
    themeDark = str("appearance/themeDark", d.themeDark);
    accent = str("appearance/accent", d.accent);
    showStatusBar = bl("appearance/showStatusBar", d.showStatusBar);
    showFormatBar = bl("appearance/showFormatBar", d.showFormatBar);
    showOutline = bl("appearance/showOutline", d.showOutline);
    tabCloseAlways = bl("appearance/tabCloseAlways", d.tabCloseAlways);
    uiFontSize = qBound(0, in("appearance/uiFontSize", d.uiFontSize), 32);

    fontFamily = str("editor/fontFamily", d.fontFamily);
    fontSize = qBound(6.0, s->value(QStringLiteral("editor/fontSize"), d.fontSize).toDouble(), 72.0);
    codeFontFamily = str("editor/codeFontFamily", d.codeFontFamily);
    lineHeight = qBound(80, in("editor/lineHeight", d.lineHeight), 250);
    maxWidth = qBound(0, in("editor/maxWidth", d.maxWidth), 4000);
    wordWrap = bl("editor/wordWrap", d.wordWrap);
    lineNumbers = bl("editor/lineNumbers", d.lineNumbers);
    limitWidth = bl("editor/limitWidth", d.limitWidth);
    tabWidth = qBound(1, in("editor/tabWidth", d.tabWidth), 16);
    useSpaces = bl("editor/useSpaces", d.useSpaces);
    highlightLine = bl("editor/highlightLine", d.highlightLine);
    cursorWidth = qBound(1, in("editor/cursorWidth", d.cursorWidth), 4);
    focusDim = str("editor/focusDim", d.focusDim);
    if (focusDim != u"sentence" && focusDim != u"paragraph")
        focusDim = d.focusDim;
    typewriter = bl("editor/typewriter", d.typewriter);
    autoFormat = bl("editor/autoFormat", d.autoFormat);
    autoLinks = bl("editor/autoLinks", d.autoLinks);
    smartLists = bl("editor/smartLists", d.smartLists);
    dateFormat = str("editor/dateFormat", d.dateFormat);
    spellcheck = bl("editor/spellcheck", d.spellcheck);
    checkUpdates = bl("app/checkUpdates", d.checkUpdates);
    autoUpdate = bl("app/autoUpdate", d.autoUpdate);
    reopenAfterRestart = bl("app/reopenAfterRestart", d.reopenAfterRestart);
    spellLanguages = s->value(QStringLiteral("editor/spellLanguages"), d.spellLanguages).toStringList();

    defaultMode = str("files/defaultMode", d.defaultMode);
    saveDir = str("files/saveDir", d.saveDir);
    defaultEncoding = str("files/defaultEncoding", d.defaultEncoding);
    defaultEol = str("files/defaultEol", d.defaultEol);
    largeFileMB = qBound(1, in("files/largeFileMB", d.largeFileMB), 512);
    watchFiles = bl("files/watchFiles", d.watchFiles);
    autoReload = bl("files/autoReload", d.autoReload);

    shortcuts.clear();
    s->beginGroup(QStringLiteral("shortcuts"));
    for (const QString &k : s->childKeys())
        shortcuts.insert(k, s->value(k).toString());
    s->endGroup();

    firstRunDone = bl("state/firstRunDone", false);
    templateOffered = bl("state/templateOffered", false);
    fileModes.clear();
    for (const QString &e : s->value(QStringLiteral("state/fileModes")).toStringList()) {
        const int bar = int(e.indexOf(u'|'));
        if (bar > 0)
            fileModes.insert(e.mid(bar + 1), e.left(bar));
    }
    recentFiles = s->value(QStringLiteral("state/recentFiles")).toStringList();
    prefsGeometry = s->value(QStringLiteral("state/prefsGeometry")).toByteArray();
}

void Settings::save() const
{
    std::unique_ptr<QSettings> s(openIni());
    saveTo(*s);
}

// Preferences and shortcuts, without the list of recent files and other
// things that belong to this computer.
bool Settings::exportTo(const QString &file) const
{
    QFile::remove(file);
    QSettings s(file, QSettings::IniFormat);
    saveTo(s);
    s.remove(QStringLiteral("state"));
    s.sync();
    return s.status() == QSettings::NoError;
}

bool Settings::importFrom(const QString &file)
{
    if (!QFileInfo(file).isReadable())
        return false;
    QSettings s(file, QSettings::IniFormat);
    if (s.status() != QSettings::NoError || s.allKeys().isEmpty())
        return false;
    const Settings here = *this;
    loadFrom(s);
    firstRunDone = here.firstRunDone;
    templateOffered = here.templateOffered;
    fileModes = here.fileModes;
    recentFiles = here.recentFiles;
    prefsGeometry = here.prefsGeometry;
    if (saveDir != here.saveDir && !QFileInfo(saveDir).isDir())
        saveDir = here.saveDir; // a folder from another computer
    save();
    return true;
}

void Settings::saveTo(QSettings &ini) const
{
    QSettings *s = &ini;
    s->remove(QStringLiteral("General"));
    s->setValue(QStringLiteral("app/language"), language);
    s->setValue(QStringLiteral("app/restoreSession"), restoreSession);
    s->setValue(QStringLiteral("app/secondLaunchNewWindow"), secondLaunchNewWindow);
    s->setValue(QStringLiteral("app/confirmClose"), confirmClose);
    s->setValue(QStringLiteral("app/closedMax"), closedMax);
    s->setValue(QStringLiteral("app/closedDays"), closedDays);
    s->setValue(QStringLiteral("app/historyEnabled"), historyEnabled);
    s->setValue(QStringLiteral("app/historyMinutes"), historyMinutes);
    s->setValue(QStringLiteral("app/historyMax"), historyMax);
    s->setValue(QStringLiteral("app/autosaveMs"), autosaveMs);

    s->setValue(QStringLiteral("appearance/theme"), theme);
    s->setValue(QStringLiteral("appearance/themeLight"), themeLight);
    s->setValue(QStringLiteral("appearance/themeDark"), themeDark);
    s->setValue(QStringLiteral("appearance/accent"), accent);
    s->setValue(QStringLiteral("appearance/showStatusBar"), showStatusBar);
    s->setValue(QStringLiteral("appearance/showFormatBar"), showFormatBar);
    s->setValue(QStringLiteral("appearance/showOutline"), showOutline);
    s->setValue(QStringLiteral("appearance/tabCloseAlways"), tabCloseAlways);
    s->setValue(QStringLiteral("appearance/uiFontSize"), uiFontSize);

    s->setValue(QStringLiteral("editor/fontFamily"), fontFamily);
    s->setValue(QStringLiteral("editor/fontSize"), fontSize);
    s->setValue(QStringLiteral("editor/codeFontFamily"), codeFontFamily);
    s->setValue(QStringLiteral("editor/lineHeight"), lineHeight);
    s->setValue(QStringLiteral("editor/maxWidth"), maxWidth);
    s->setValue(QStringLiteral("editor/wordWrap"), wordWrap);
    s->setValue(QStringLiteral("editor/lineNumbers"), lineNumbers);
    s->setValue(QStringLiteral("editor/limitWidth"), limitWidth);
    s->setValue(QStringLiteral("editor/tabWidth"), tabWidth);
    s->setValue(QStringLiteral("editor/useSpaces"), useSpaces);
    s->setValue(QStringLiteral("editor/highlightLine"), highlightLine);
    s->setValue(QStringLiteral("editor/cursorWidth"), cursorWidth);
    s->setValue(QStringLiteral("editor/focusDim"), focusDim);
    s->setValue(QStringLiteral("editor/typewriter"), typewriter);
    s->setValue(QStringLiteral("editor/autoFormat"), autoFormat);
    s->setValue(QStringLiteral("editor/autoLinks"), autoLinks);
    s->setValue(QStringLiteral("editor/smartLists"), smartLists);
    s->setValue(QStringLiteral("editor/dateFormat"), dateFormat);
    s->setValue(QStringLiteral("editor/spellcheck"), spellcheck);
    s->setValue(QStringLiteral("app/checkUpdates"), checkUpdates);
    s->setValue(QStringLiteral("app/autoUpdate"), autoUpdate);
    s->setValue(QStringLiteral("app/reopenAfterRestart"), reopenAfterRestart);
    s->setValue(QStringLiteral("editor/spellLanguages"), spellLanguages);

    s->setValue(QStringLiteral("files/defaultMode"), defaultMode);
    s->setValue(QStringLiteral("files/saveDir"), saveDir);
    s->setValue(QStringLiteral("files/defaultEncoding"), defaultEncoding);
    s->setValue(QStringLiteral("files/defaultEol"), defaultEol);
    s->setValue(QStringLiteral("files/largeFileMB"), largeFileMB);
    s->setValue(QStringLiteral("files/watchFiles"), watchFiles);
    s->setValue(QStringLiteral("files/autoReload"), autoReload);

    s->remove(QStringLiteral("shortcuts"));
    s->beginGroup(QStringLiteral("shortcuts"));
    for (auto it = shortcuts.cbegin(); it != shortcuts.cend(); ++it)
        s->setValue(it.key(), it.value());
    s->endGroup();

    s->setValue(QStringLiteral("state/firstRunDone"), firstRunDone);
    s->setValue(QStringLiteral("state/templateOffered"), templateOffered);
    QStringList modes;
    for (auto it = fileModes.cbegin(); it != fileModes.cend(); ++it)
        modes << it.value() + u'|' + it.key();
    s->setValue(QStringLiteral("state/fileModes"), modes);
    s->setValue(QStringLiteral("state/recentFiles"), recentFiles);
    s->setValue(QStringLiteral("state/prefsGeometry"), prefsGeometry);
}

void Settings::setFileMode(const QString &path, const QString &mode)
{
    fileModes.insert(QFileInfo(path).absoluteFilePath(), mode);
    while (fileModes.size() > 400)
        fileModes.erase(fileModes.begin());
}

void Settings::addRecent(const QString &path)
{
    const QString p = QFileInfo(path).absoluteFilePath();
    recentFiles.removeAll(p);
    recentFiles.prepend(p);
    while (recentFiles.size() > 15)
        recentFiles.removeLast();
}
