#include "platform.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objectarray.h>
#include <propvarutil.h>
#include <shlobj.h>
#include <shobjidl.h>
#elif defined(Q_OS_UNIX)
#include <QDomDocument>
#include <QMimeDatabase>
#endif

namespace platform {

namespace {

// Tests and screenshot runs leave the desktop alone, unless a test asks for
// it (with its own XDG folders).
bool quiet()
{
    if (qEnvironmentVariableIsSet("INKLING_DESKTOP_TEST"))
        return false;
    return QGuiApplication::platformName() == u"offscreen" || !qEnvironmentVariableIsEmpty("INKLING_SCREENSHOT");
}

#ifdef Q_OS_WIN

const wchar_t *wstr(const QString &s)
{
    return reinterpret_cast<const wchar_t *>(s.utf16());
}

template<typename T>
void release(T *&p)
{
    if (p) {
        p->Release();
        p = nullptr;
    }
}

// PKEY_Title, spelled out so no GUID library is needed.
const PROPERTYKEY kTitle = {{0xF29F85E0, 0x4FF9, 0x1068, {0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9}}, 2};

IShellLinkW *makeLink(const QString &args, const QString &title, const QString &tooltip)
{
    IShellLinkW *link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))))
        return nullptr;
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    link->SetPath(wstr(exe));
    link->SetArguments(wstr(args));
    link->SetIconLocation(wstr(exe), 0);
    if (!tooltip.isEmpty())
        link->SetDescription(wstr(tooltip.left(MAX_PATH - 1)));
    IPropertyStore *props = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&props)))) {
        PROPVARIANT pv;
        if (SUCCEEDED(InitPropVariantFromString(wstr(title), &pv))) {
            props->SetValue(kTitle, pv);
            props->Commit();
            PropVariantClear(&pv);
        }
        release(props);
    }
    return link;
}

// Arguments of the links the user removed from the jump list: adding one of
// them again makes the whole category fail.
QStringList removedArguments(IObjectArray *removed)
{
    QStringList out;
    UINT n = 0;
    if (!removed || FAILED(removed->GetCount(&n)))
        return out;
    for (UINT i = 0; i < n; ++i) {
        IShellLinkW *link = nullptr;
        if (FAILED(removed->GetAt(i, IID_PPV_ARGS(&link))))
            continue;
        wchar_t buf[1024] = {};
        if (SUCCEEDED(link->GetArguments(buf, 1024)))
            out << QString::fromWCharArray(buf);
        release(link);
    }
    return out;
}

#elif defined(Q_OS_UNIX)

bool inFlatpak()
{
    return !qEnvironmentVariableIsEmpty("FLATPAK_ID");
}

// The command that starts this copy of Inkling (the AppImage, not its mount point).
QString executable()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}

QString autostartFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/inkling-reopen.desktop");
}

// XDG_TEMPLATES_DIR from user-dirs.dirs; empty when it is not set (it then
// means the home folder, where an extra file would only be in the way).
QString templatesDir()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/user-dirs.dirs"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (!line.startsWith(u"XDG_TEMPLATES_DIR="))
            continue;
        QString v = line.mid(18);
        if (v.size() >= 2 && v.startsWith(u'"') && v.endsWith(u'"'))
            v = v.mid(1, v.size() - 2);
        v.replace(QStringLiteral("$HOME"), QDir::homePath());
        if (QDir(v) == QDir::home())
            return {};
        return v;
    }
    return {};
}

#endif

} // namespace

void startup(bool reopenAfterRestart)
{
    if (quiet())
        return;
#ifdef Q_OS_WIN
    if (reopenAfterRestart)
        RegisterApplicationRestart(wstr(QString::fromLatin1(kRestoreArg)), RESTART_NO_CRASH | RESTART_NO_HANG);
    else
        UnregisterApplicationRestart();
#else
    Q_UNUSED(reopenAfterRestart);
#ifdef Q_OS_UNIX
    QFile::remove(autostartFile());
#endif
#endif
}

void rememberForNextLogin()
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (quiet() || inFlatpak())
        return;
    const QString path = autostartFile();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QString exe = executable();
    exe.replace(u'\\', QStringLiteral("\\\\")).replace(u'"', QStringLiteral("\\\"")).replace(u'$', QStringLiteral("\\$"));
    QTextStream out(&f);
    out << "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=Inkling\n"
           "Comment=Reopens the notes that were open when the session ended\n"
           "Exec=\"" << exe << "\" " << kRestoreArg << "\n"
           "Icon=inkling\n"
           "NoDisplay=true\n"
           "X-GNOME-Autostart-enabled=true\n"
           "X-KDE-autostart-phase=2\n";
    out.flush();
    f.commit();
#endif
}

void addRecentDocument(const QString &path)
{
    if (quiet())
        return;
#ifdef Q_OS_WIN
    SHAddToRecentDocs(SHARD_PATHW, wstr(QDir::toNativeSeparators(path)));
#elif defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (inFlatpak())
        return;
    // ~/.local/share/recently-used.xbel: read by GTK apps and, through
    // kactivitymanagerd, by Dolphin's and Plasma's recent files.
    const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/recently-used.xbel");
    QDomDocument doc;
    {
        QFile f(file);
        if (f.open(QIODevice::ReadOnly)) {
            if (!doc.setContent(&f))
                return; // never rewrite a file we could not read
        }
    }
    QDomElement root = doc.documentElement();
    if (root.isNull()) {
        doc.appendChild(doc.createProcessingInstruction(QStringLiteral("xml"), QStringLiteral("version=\"1.0\" encoding=\"UTF-8\"")));
        root = doc.createElement(QStringLiteral("xbel"));
        root.setAttribute(QStringLiteral("version"), QStringLiteral("1.0"));
        root.setAttribute(QStringLiteral("xmlns:bookmark"), QStringLiteral("http://www.freedesktop.org/standards/desktop-bookmarks"));
        root.setAttribute(QStringLiteral("xmlns:mime"), QStringLiteral("http://www.freedesktop.org/standards/shared-mime-info"));
        doc.appendChild(root);
    } else if (root.tagName() != u"xbel") {
        return;
    }

    const QString href = QString::fromUtf8(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toEncoded());
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    // Named after the .desktop file, like the entries Plasma itself adds when
    // a file is opened with Inkling from Dolphin, so both count as one app.
    const QString appName = QGuiApplication::desktopFileName().isEmpty() ? QStringLiteral("inkling") : QGuiApplication::desktopFileName();
    const QString exec = u'"' + executable() + QStringLiteral("\" %f");

    QDomElement bm;
    for (QDomElement e = root.firstChildElement(QStringLiteral("bookmark")); !e.isNull(); e = e.nextSiblingElement(QStringLiteral("bookmark")))
        if (e.attribute(QStringLiteral("href")) == href) {
            bm = e;
            break;
        }
    if (bm.isNull()) {
        bm = doc.createElement(QStringLiteral("bookmark"));
        bm.setAttribute(QStringLiteral("href"), href);
        bm.setAttribute(QStringLiteral("added"), now);
        QDomElement info = doc.createElement(QStringLiteral("info"));
        QDomElement meta = doc.createElement(QStringLiteral("metadata"));
        meta.setAttribute(QStringLiteral("owner"), QStringLiteral("http://freedesktop.org"));
        QDomElement mime = doc.createElement(QStringLiteral("mime:mime-type"));
        mime.setAttribute(QStringLiteral("type"), QMimeDatabase().mimeTypeForFile(path).name());
        meta.appendChild(mime);
        meta.appendChild(doc.createElement(QStringLiteral("bookmark:applications")));
        info.appendChild(meta);
        bm.appendChild(info);
        root.appendChild(bm);
    }
    bm.setAttribute(QStringLiteral("modified"), now);
    bm.setAttribute(QStringLiteral("visited"), now);

    QDomElement meta;
    for (QDomElement m = bm.firstChildElement(QStringLiteral("info")).firstChildElement(QStringLiteral("metadata")); !m.isNull();
         m = m.nextSiblingElement(QStringLiteral("metadata")))
        if (m.attribute(QStringLiteral("owner")) == u"http://freedesktop.org")
            meta = m;
    if (meta.isNull())
        return;
    QDomElement apps = meta.firstChildElement(QStringLiteral("bookmark:applications"));
    if (apps.isNull())
        apps = meta.appendChild(doc.createElement(QStringLiteral("bookmark:applications"))).toElement();
    QDomElement app;
    for (QDomElement a = apps.firstChildElement(QStringLiteral("bookmark:application")); !a.isNull();
         a = a.nextSiblingElement(QStringLiteral("bookmark:application")))
        if (a.attribute(QStringLiteral("name")) == appName)
            app = a;
    if (app.isNull()) {
        app = doc.createElement(QStringLiteral("bookmark:application"));
        app.setAttribute(QStringLiteral("name"), appName);
        apps.appendChild(app);
    }
    app.setAttribute(QStringLiteral("exec"), exec);
    app.setAttribute(QStringLiteral("modified"), now);
    app.setAttribute(QStringLiteral("count"), app.attribute(QStringLiteral("count")).toInt() + 1);

    QSaveFile out(file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(doc.toByteArray(2));
        out.commit();
    }
#else
    Q_UNUSED(path);
#endif
}

void updateJumpList(const QStringList &recentFiles, const JumpListTexts &texts)
{
#ifdef Q_OS_WIN
    if (quiet())
        return;
    const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ICustomDestinationList *list = nullptr;
    IObjectArray *removed = nullptr;
    IObjectCollection *files = nullptr, *tasks = nullptr;
    IObjectArray *array = nullptr;
    UINT slots = 10;
    if (SUCCEEDED(CoCreateInstance(CLSID_DestinationList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&list)))
        && SUCCEEDED(list->BeginList(&slots, IID_PPV_ARGS(&removed)))) {
        const QStringList skip = removedArguments(removed);
        if (SUCCEEDED(CoCreateInstance(CLSID_EnumerableObjectCollection, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&files)))) {
            UINT added = 0;
            for (const QString &f : recentFiles) {
                if (added >= slots)
                    break;
                const QString native = QDir::toNativeSeparators(f);
                const QString args = u'"' + native + u'"';
                if (skip.contains(args) || !QFileInfo::exists(f))
                    continue;
                if (IShellLinkW *link = makeLink(args, QFileInfo(f).fileName(), native)) {
                    files->AddObject(link);
                    link->Release();
                    ++added;
                }
            }
            if (added > 0 && SUCCEEDED(files->QueryInterface(IID_PPV_ARGS(&array)))) {
                list->AppendCategory(wstr(texts.recent), array);
                release(array);
            }
        }
        if (SUCCEEDED(CoCreateInstance(CLSID_EnumerableObjectCollection, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tasks)))) {
            if (IShellLinkW *link = makeLink(QStringLiteral("--new-window"), texts.newWindow, QString())) {
                tasks->AddObject(link);
                link->Release();
            }
            if (SUCCEEDED(tasks->QueryInterface(IID_PPV_ARGS(&array)))) {
                list->AddUserTasks(array);
                release(array);
            }
        }
        list->CommitList();
    }
    release(files);
    release(tasks);
    release(removed);
    release(list);
    if (SUCCEEDED(co))
        CoUninitialize();
#else
    Q_UNUSED(recentFiles);
    Q_UNUSED(texts);
#endif
}

bool installTemplate(const QString &baseName)
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    if (quiet() || inFlatpak())
        return false;
    const QString dir = templatesDir();
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        return false;
    QString name = baseName;
    name.replace(u'/', u'-');
    QFile f(dir + u'/' + name + QStringLiteral(".md"));
    if (f.exists())
        return true;
    return f.open(QIODevice::WriteOnly);
#else
    Q_UNUSED(baseName);
    return false;
#endif
}

bool adoptData(const QString &from, const QString &to)
{
    const QDir src(from);
    if (!src.exists() || !QDir(to).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden))
        return false;
    bool ok = true;
    QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString rel = src.relativeFilePath(file);
        if (rel == u"instance.lock")
            continue;
        const QString target = to + u'/' + rel;
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (!QFileInfo::exists(target) && !QFile::copy(file, target))
            ok = false;
    }
    return ok;
}

} // namespace platform
