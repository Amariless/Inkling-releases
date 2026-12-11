#include "updates.h"
#include "app.h"
#include "settings.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <cstdio>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {
const char *kLatest = "https://api.github.com/repos/Amariless/Inkling-releases/releases/latest";

QString plainVersion(const QString &tag)
{
    return tag.startsWith(u'v') || tag.startsWith(u'V') ? tag.mid(1) : tag;
}

bool isRoot()
{
#ifdef Q_OS_UNIX
    return ::geteuid() == 0;
#else
    return false;
#endif
}
} // namespace

Updates::Updates(QObject *parent)
    : QObject(parent)
{
}

Updates::~Updates() = default;

QString Updates::downloadsPage()
{
    return QStringLiteral("https://github.com/Amariless/Inkling-releases/releases/latest");
}

bool Updates::isNewer(const QString &remote, const QString &local)
{
    auto parts = [](QString v) {
        v = plainVersion(v.trimmed());
        v = v.section(u'-', 0, 0); // pre-release suffixes are ignored
        QList<int> n;
        for (const QString &p : v.split(u'.'))
            n << p.toInt();
        while (n.size() < 3)
            n << 0;
        return n;
    };
    const QList<int> r = parts(remote), l = parts(local);
    for (int i = 0; i < qMin(r.size(), l.size()); ++i)
        if (r[i] != l[i])
            return r[i] > l[i];
    return r.size() > l.size();
}

Updates::Kind Updates::kind()
{
#ifdef Q_OS_WIN
    // Installed by the setup program (the portable zip has no uninstaller).
    const QDir dir(QCoreApplication::applicationDirPath());
    if (!Settings::portable() && dir.exists(QStringLiteral("unins000.exe")))
        return Kind::WindowsInstaller;
#elif defined(Q_OS_LINUX)
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty() && QFileInfo(QFileInfo(appImage).absolutePath()).isWritable())
        return Kind::AppImage;
    const QByteArray forced = qgetenv("INKLING_UPDATE_TEST_KIND"); // tests
    if (forced == "deb")
        return Kind::Deb;
    if (forced == "rpm")
        return Kind::Rpm;
    // Installed from our .deb or .rpm: the package manager replaces it, with
    // the system's password prompt (pkexec).
    static const Kind package = [] {
        // /proc works before the application object exists too (--version).
        const QString exe = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath();
        if (!exe.startsWith(QStringLiteral("/usr/")) || !qEnvironmentVariableIsEmpty("FLATPAK_ID")
            || (!isRoot() && QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()))
            return Kind::Page;
        QFile list(QStringLiteral("/var/lib/dpkg/info/inkling.list"));
        if (list.open(QIODevice::ReadOnly) && list.readAll().contains(QByteArray(QFile::encodeName(exe) + '\n'))
            && !QStandardPaths::findExecutable(QStringLiteral("apt-get")).isEmpty())
            return Kind::Deb;
        const QString rpm = QStandardPaths::findExecutable(QStringLiteral("rpm"));
        if (!rpm.isEmpty() && !QStandardPaths::findExecutable(QStringLiteral("dnf")).isEmpty()) {
            QProcess q;
            q.start(rpm, {QStringLiteral("-qf"), QStringLiteral("--qf"), QStringLiteral("%{NAME}"), exe});
            if (q.waitForFinished(3000) && q.exitCode() == 0 && q.readAllStandardOutput().trimmed() == "inkling")
                return Kind::Rpm;
        }
        return Kind::Page;
    }();
    return package;
#endif
    return Kind::Page;
}

QString Updates::assetName(Kind kind, const QString &version)
{
    // The build for this processor: ARM computers get the ARM64 one.
#if defined(Q_PROCESSOR_ARM_64)
    constexpr bool arm = true;
#else
    constexpr bool arm = false;
#endif
    switch (kind) {
    case Kind::WindowsInstaller:
        return QString::fromLatin1(arm ? "Inkling-%1-Windows-ARM64-Setup.exe" : "Inkling-%1-Windows-Setup.exe").arg(version);
    case Kind::AppImage:
        return QString::fromLatin1(arm ? "Inkling-%1-Linux-aarch64.AppImage" : "Inkling-%1-Linux-x86_64.AppImage").arg(version);
    case Kind::Deb:
        return arm ? QString() : QStringLiteral("Inkling-%1-Debian-Ubuntu-amd64.deb").arg(version);
    case Kind::Rpm:
        return arm ? QString() : QStringLiteral("Inkling-%1-Fedora-x86_64.rpm").arg(version);
    case Kind::Page:
        break;
    }
    return {};
}

bool Updates::canInstall() const
{
    const Asset a = m_assets.value(assetName(kind(), m_latest));
    return !a.url.isEmpty() && a.sha256.size() == 64;
}

void Updates::fetch(const std::function<void(const Release &, const QString &)> &done)
{
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(QLatin1String(kLatest))};
    req.setHeader(QNetworkRequest::UserAgentHeader, QString(QStringLiteral("Inkling/") + QCoreApplication::applicationVersion()));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);
    QNetworkReply *reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            done({}, reply->errorString());
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        Release r;
        r.version = plainVersion(o.value(u"tag_name").toString());
        if (r.version.isEmpty()) {
            done({}, tr("The answer from GitHub could not be read."));
            return;
        }
        r.url = o.value(u"html_url").toString();
        if (r.url.isEmpty())
            r.url = downloadsPage();
        for (const QJsonValue &v : o.value(u"assets").toArray()) {
            const QJsonObject a = v.toObject();
            QString digest = a.value(u"digest").toString();
            Asset asset;
            asset.url = a.value(u"browser_download_url").toString();
            if (digest.startsWith(u"sha256:"))
                asset.sha256 = digest.mid(7).toLatin1().toLower();
            r.assets.insert(a.value(u"name").toString(), asset);
        }
        done(r, {});
    });
}

void Updates::remember(const Release &r)
{
    if (r.version != m_latest)
        m_ready = false;
    m_latest = r.version;
    m_url = r.url;
    m_assets = r.assets;
    Q_EMIT available();
}

void Updates::check(bool install)
{
    fetch([this, install](const Release &r, const QString &error) {
        if (!error.isEmpty() || !isNewer(r.version, m_ready ? m_latest : QCoreApplication::applicationVersion()))
            return;
        if (m_reply)
            return; // already on its way
        remember(r);
        if (install)
            installQuietly();
    });
}

void Updates::installQuietly()
{
    // Only the AppImage can be replaced while it is in use and without a password.
    if (kind() != Kind::AppImage || !canInstall())
        return;
    m_quiet = true;
    download([this](const QString &file, const QString &error) {
        m_quiet = false;
        QString e;
        // If it fails, the notice is still there to update by hand.
        m_ready = error.isEmpty() && replaceAppImage(file, &e);
        m_dir.reset();
        if (m_ready)
            Q_EMIT available();
    });
}

void Updates::checkNow(QWidget *parent)
{
    QPointer<QWidget> guard(parent);
    fetch([this, guard](const Release &r, const QString &error) {
        QWidget *p = guard.data();
        const QString current = QCoreApplication::applicationVersion();
        if (!error.isEmpty()) {
            QMessageBox::warning(p, tr("Check for updates"), tr("Could not check for updates.") + u"\n\n" + error);
            return;
        }
        if (!isNewer(r.version, current)) {
            QMessageBox::information(p, tr("Check for updates"), tr("You have the latest version of Inkling (%1).").arg(current));
            return;
        }
        remember(r);
        offer(p);
    });
}

void Updates::offer(QWidget *parent)
{
    if (!hasUpdate())
        return;
    if (m_ready) {
        QMessageBox box(QMessageBox::Information, tr("Update"),
                        tr("Inkling %1 is installed. It opens the next time you start Inkling.").arg(m_latest),
                        QMessageBox::NoButton, parent);
        QPushButton *now = box.addButton(tr("Restart now"), QMessageBox::AcceptRole);
        QPushButton *page = box.addButton(tr("What's new"), QMessageBox::HelpRole);
        box.addButton(tr("Later"), QMessageBox::RejectRole);
        box.setDefaultButton(now);
        box.exec();
        if (box.clickedButton() == now)
            reopen();
        else if (box.clickedButton() == page)
            QDesktopServices::openUrl(QUrl(m_url));
        return;
    }
    const bool installable = canInstall();
    QMessageBox box(QMessageBox::Information, tr("Check for updates"),
                    tr("Inkling %1 is available. You have %2.").arg(m_latest, QCoreApplication::applicationVersion()),
                    QMessageBox::NoButton, parent);
    if (installable)
        box.setInformativeText(kind() == Kind::Deb || kind() == Kind::Rpm
                                   ? tr("Your notes stay as they are. Your system asks for your password to install it; "
                                        "then Inkling closes for a moment and opens again.")
                                   : tr("Your notes stay as they are. Inkling closes for a moment and opens again."));
    QPushButton *install = installable ? box.addButton(tr("Update now"), QMessageBox::AcceptRole) : nullptr;
    QPushButton *page = box.addButton(installable ? tr("What's new") : tr("Open the download page"),
                                      installable ? QMessageBox::HelpRole : QMessageBox::AcceptRole);
    box.addButton(tr("Later"), QMessageBox::RejectRole);
    box.setDefaultButton(install ? install : page);
    box.exec();
    if (install && box.clickedButton() == install)
        this->install(parent);
    else if (box.clickedButton() == page)
        QDesktopServices::openUrl(QUrl(m_url));
}

void Updates::download(const std::function<void(const QString &, const QString &)> &done)
{
    const Kind k = kind();
    const QString name = assetName(k, m_latest);
    const Asset asset = m_assets.value(name);
    // Next to the AppImage, so it can take its place in one step, or in the
    // temporary folder. Only this user can look into it.
    const QString where = k == Kind::AppImage ? QFileInfo(qEnvironmentVariable("APPIMAGE")).absolutePath()
                                              : QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString unsaved = tr("Could not save the update in %1.").arg(QDir::toNativeSeparators(where));
    m_dir = std::make_unique<QTemporaryDir>(where + QStringLiteral("/.inkling-update-XXXXXX"));
#ifdef Q_OS_WIN
    m_dir->setAutoRemove(false); // the installer runs from here once Inkling has closed
#endif
    auto file = std::make_shared<QFile>(m_dir->filePath(name));
    if (!m_dir->isValid() || !file->open(QIODevice::WriteOnly)) {
        m_dir.reset();
        done({}, unsaved);
        return;
    }
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(asset.url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QString(QStringLiteral("Inkling/") + QCoreApplication::applicationVersion()));
    req.setTransferTimeout(30000);
    QNetworkReply *reply = m_net->get(req);
    m_reply = reply;
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    auto take = [reply, file, hash] {
        const QByteArray data = reply->readAll();
        hash->addData(data);
        file->write(data);
    };
    connect(reply, &QNetworkReply::readyRead, this, take);
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, hash, take, done, unsaved, sha = asset.sha256] {
        reply->deleteLater();
        m_reply = nullptr;
        QString error;
        if (reply->error() != QNetworkReply::NoError) {
            error = reply->errorString();
        } else {
            take();
            if (!file->flush() || file->error() != QFileDevice::NoError)
                error = unsaved;
            else if (hash->result().toHex() != sha)
                error = tr("The downloaded file is damaged (its checksum does not match).");
        }
        file->close();
        if (!error.isEmpty())
            m_dir.reset();
        done(error.isEmpty() ? file->fileName() : QString(), error);
    });
}

void Updates::install(QWidget *parent)
{
    if (m_reply) {
        if (!m_quiet)
            return; // already downloading, with its own window
        m_reply->abort(); // start again where it can be seen
    }
    auto *progress = new QProgressDialog(tr("Downloading Inkling %1…").arg(m_latest), tr("Cancel"), 0, 0, parent);
    progress->setWindowTitle(tr("Update"));
    progress->setMinimumDuration(0);
    progress->setAttribute(Qt::WA_DeleteOnClose);
    progress->show();
    QPointer<QWidget> guard(parent);
    QPointer<QProgressDialog> bar(progress);
    download([this, bar, guard](const QString &file, QString error) {
        const bool cancelled = bar && bar->wasCanceled();
        if (bar)
            bar->close();
        if (cancelled) {
            m_dir.reset();
            return;
        }
        if (!error.isEmpty()) {
            QMessageBox::warning(guard, tr("Update"), tr("The update could not be downloaded.") + u"\n\n" + error);
            return;
        }
        if (!finish(file, guard, &error)) {
            m_dir.reset();
            QMessageBox::warning(guard, tr("Update"), tr("The update could not be installed.") + u"\n\n" + error);
        }
    });
    if (!m_reply)
        return;
    connect(progress, &QProgressDialog::canceled, m_reply, &QNetworkReply::abort);
    connect(m_reply, &QNetworkReply::downloadProgress, progress, [progress](qint64 got, qint64 total) {
        if (total > 0) {
            progress->setMaximum(int(total / 1024));
            progress->setValue(int(got / 1024));
        }
    });
}

// Hands the verified download over and closes Inkling (the session is saved
// as on any quit); the new version opens by itself.
bool Updates::finish(const QString &file, QWidget *parent, QString *error)
{
    const bool test = qEnvironmentVariableIsSet("INKLING_UPDATE_TEST"); // tests stop before anything closes
    switch (kind()) {
    case Kind::Deb:
    case Kind::Rpm:
        if (!test)
            installPackage(file, parent);
        return true;
    case Kind::WindowsInstaller:
        if (test)
            return true;
        if (!startInstaller(file)) {
            *error = tr("The installer could not be started.");
            return false;
        }
        inkApp()->quitApp();
        return true;
    case Kind::AppImage:
        if (!replaceAppImage(file, error))
            return false;
        m_dir.reset();
        if (!test)
            reopen();
        return true;
    case Kind::Page:
        break;
    }
    return false;
}

bool Updates::startInstaller(const QString &file)
{
    const QString exe = QCoreApplication::applicationFilePath();
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    const bool allUsers = !programFiles.isEmpty()
        && QDir::fromNativeSeparators(exe).startsWith(QDir::fromNativeSeparators(programFiles) + u'/', Qt::CaseInsensitive);
    // /update makes the installer start Inkling again when it is done.
    return QProcess::startDetached(file, {QStringLiteral("/SILENT"), QStringLiteral("/SP-"), QStringLiteral("/NOCANCEL"),
                                          QStringLiteral("/CLOSEAPPLICATIONS"), QStringLiteral("/update=1"),
                                          allUsers ? QStringLiteral("/ALLUSERS") : QStringLiteral("/CURRENTUSER")});
}

// The running AppImage stays usable until Inkling closes, so the new file can
// take its place at once.
bool Updates::replaceAppImage(const QString &file, QString *error)
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    QFile::setPermissions(file, QFile::permissions(appImage) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
    if (std::rename(QFile::encodeName(file).constData(), QFile::encodeName(appImage).constData()) == 0)
        return true;
    *error = tr("Could not replace %1.").arg(appImage);
    return false;
}

// Closes Inkling (the session is saved as on any quit) and opens it again,
// once this instance has gone, or it would just hand over to it.
void Updates::reopen()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString program = QCoreApplication::applicationFilePath();
    if (kind() == Kind::AppImage) {
        program = qEnvironmentVariable("APPIMAGE");
        // Without the variables pointing into this AppImage's mount.
        const QString mount = env.value(QStringLiteral("APPDIR"));
        for (const QString &key : env.keys())
            if (!mount.isEmpty() && env.value(key).contains(mount))
                env.remove(key);
        for (const char *key : {"APPDIR", "APPIMAGE", "ARGV0", "OWD"})
            env.remove(QString::fromLatin1(key));
    }
    QProcess p;
    p.setProgram(QStringLiteral("/bin/sh"));
    p.setArguments({QStringLiteral("-c"), QStringLiteral("sleep 1; exec \"$0\""), program});
    p.setProcessEnvironment(env);
    p.startDetached();
    inkApp()->quitApp();
}

// What installs a .deb or .rpm; pkexec asks for the password.
QStringList Updates::packageCommand(const QString &file)
{
    const QString manager = kind() == Kind::Deb ? QStringLiteral("apt-get") : QStringLiteral("dnf");
    QStringList cmd = {QStandardPaths::findExecutable(manager), QStringLiteral("install"), QStringLiteral("-y"), file};
    if (!isRoot())
        cmd.prepend(QStringLiteral("pkexec"));
    return cmd;
}

// Inkling stays open (and usable) while the system installs the package.
void Updates::installPackage(const QString &file, QWidget *parent)
{
    auto *proc = new QProcess(this);
    auto *progress = new QProgressDialog(tr("Installing Inkling %1…").arg(m_latest), QString(), 0, 0, parent);
    progress->setWindowTitle(tr("Update"));
    progress->setMinimumDuration(0);
    progress->setAttribute(Qt::WA_DeleteOnClose);
    progress->show();
    QPointer<QWidget> guard(parent);
    QPointer<QProgressDialog> bar(progress);
    auto failed = [this, proc, bar, guard](const QString &details) {
        if (bar)
            bar->close();
        proc->deleteLater();
        m_dir.reset();
        if (details.isNull())
            return;
        QMessageBox box(QMessageBox::Warning, tr("Update"), tr("The update could not be installed."), QMessageBox::Ok, guard);
        if (!details.isEmpty())
            box.setDetailedText(details.right(4000));
        box.exec();
    };
    connect(proc, &QProcess::finished, this, [this, proc, failed](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0) {
            m_dir.reset();
            reopen();
            return;
        }
        // pkexec gives 126 when the password window was dismissed: no need to say more.
        const bool dismissed = status == QProcess::NormalExit && code == 126;
        failed(dismissed ? QString() : QStringLiteral("") + QString::fromLocal8Bit(proc->readAll()).trimmed());
    });
    connect(proc, &QProcess::errorOccurred, this, [proc, failed](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            failed(proc->errorString());
    });
    proc->setProcessChannelMode(QProcess::MergedChannels);
    QStringList cmd = packageCommand(file);
    const QString program = cmd.takeFirst();
    proc->start(program, cmd);
}

int Updates::runCommand(int &argc, char **argv)
{
    QCoreApplication core(argc, argv);
    core.setApplicationVersion(QStringLiteral(INKLING_VERSION));
    Updates u(nullptr);
    auto end = [](int code, const QString &text) {
        fprintf(code ? stderr : stdout, "%s\n", qPrintable(text));
        QCoreApplication::exit(code);
    };
    u.fetch([&](const Release &r, const QString &error) {
        if (!error.isEmpty())
            return end(1, QStringLiteral("Could not check for updates: ") + error);
        if (!isNewer(r.version, QCoreApplication::applicationVersion()))
            return end(0, QStringLiteral("You have the latest version of Inkling (%1).").arg(QCoreApplication::applicationVersion()));
        u.remember(r);
        if (!u.canInstall())
            return end(1, QStringLiteral("Inkling %1 is available, but this copy cannot update itself. Get it from %2").arg(r.version, r.url));
        fprintf(stdout, "Downloading Inkling %s...\n", qPrintable(r.version));
        fflush(stdout);
        u.download([&, version = r.version](const QString &file, QString error) {
            if (error.isEmpty() && kind() == Kind::AppImage) {
                replaceAppImage(file, &error);
            } else if (error.isEmpty() && kind() == Kind::WindowsInstaller) {
                if (!startInstaller(file))
                    error = QStringLiteral("the installer could not be started.");
            } else if (error.isEmpty()) {
                QStringList cmd = packageCommand(file);
                const QString program = cmd.takeFirst();
                QProcess p;
                p.setProcessChannelMode(QProcess::ForwardedChannels);
                p.setInputChannelMode(QProcess::ForwardedInputChannel);
                p.start(program, cmd);
                if (!p.waitForFinished(-1) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
                    error = QStringLiteral("the package manager did not finish.");
            }
            u.m_dir.reset();
            if (!error.isEmpty())
                return end(1, QStringLiteral("Could not update Inkling: ") + error);
            end(0, QStringLiteral("Inkling %1 is installed. If Inkling is open, close it and open it again.").arg(version));
        });
    });
    return core.exec();
}
