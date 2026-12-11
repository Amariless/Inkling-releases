// User preferences, persisted as an INI file in the config directory.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

struct Settings {
    // General
    QString language = QStringLiteral("system");
    bool restoreSession = true;
    bool secondLaunchNewWindow = true;
    bool confirmClose = true;
    int closedMax = 20;
    int closedDays = 7;
    bool historyEnabled = true;
    int historyMinutes = 5;
    int historyMax = 25;
    int autosaveMs = 400;
    bool checkUpdates = true;
    bool autoUpdate = true;      // AppImage only: replaced without asking
    bool reopenAfterRestart = true;   // after a reboot or logout, if it was open

    // Appearance
    QString theme = QStringLiteral("system");
    QString themeLight = QStringLiteral("light");
    QString themeDark = QStringLiteral("dark");
    QString accent;                 // empty = theme default
    bool showStatusBar = true;
    bool showFormatBar = true;
    bool showOutline = false;
    bool tabCloseAlways = false;
    int uiFontSize = 0;             // 0 = system

    // Editor
    QString fontFamily;             // empty = platform default sans
    double fontSize = 11.5;
    QString codeFontFamily;
    int lineHeight = 130;           // percent
    int maxWidth = 900;             // px
    bool limitWidth = true;         // centred reading column
    bool wordWrap = true;
    bool lineNumbers = false;
    int tabWidth = 4;
    bool useSpaces = false;
    bool highlightLine = false;
    int cursorWidth = 2;
    QString focusDim = QStringLiteral("off"); // off | sentence | paragraph: the rest is dimmed
    bool typewriter = false;        // the line being written stays in the middle
    bool autoFormat = true;
    bool autoLinks = true;
    bool smartLists = true;
    QString dateFormat;             // empty = locale long format
    bool spellcheck = true;
    QStringList spellLanguages;     // empty = automatic

    // Files
    QString defaultMode = QStringLiteral("rich");   // rich | plain
    QString saveDir;
    QString defaultEncoding = QStringLiteral("UTF-8");
    QString defaultEol = QStringLiteral("system");  // system | lf | crlf
    int largeFileMB = 3;
    bool watchFiles = true;
    bool autoReload = true;

    QHash<QString, QString> shortcuts;  // action id -> portable key sequence

    // State
    bool firstRunDone = false;
    bool templateOffered = false;   // "Markdown document" in the Templates folder
    QHash<QString, QString> fileModes;  // path -> "rich" | "plain", chosen by the user
    QStringList recentFiles;
    QByteArray prefsGeometry;

    void load();
    void save() const;
    bool exportTo(const QString &file) const;
    bool importFrom(const QString &file);   // keeps recent files and the like
    void addRecent(const QString &path);
    void setFileMode(const QString &path, const QString &mode);

    void loadFrom(class QSettings &s);
    void saveTo(class QSettings &s) const;

    static Settings &instance();
    static bool portable();
    static QString configDir();
    static QString dataDir();
};

inline Settings &cfg() { return Settings::instance(); }
