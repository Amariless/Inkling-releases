// Asks GitHub for the newest published release of Inkling and, where Inkling
// can replace itself (the Windows installer, the AppImage, the .deb and .rpm
// packages), installs it.
#pragma once

#include <QHash>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QTemporaryDir;
class QWidget;

class Updates : public QObject
{
    Q_OBJECT
public:
    explicit Updates(QObject *parent);
    ~Updates() override;

    // A quiet check: only a newer version is reported, through available().
    // With install, an AppImage is also replaced by it, without asking; the
    // new version is the one that opens next time (see isReady()).
    void check(bool install = false);
    // Asks and answers with a dialog over parent.
    void checkNow(QWidget *parent);
    // The dialog offering the known newer version.
    void offer(QWidget *parent);

    QString latest() const { return m_latest; }
    QString url() const { return m_url; }
    bool hasUpdate() const { return !m_latest.isEmpty(); }
    // The newer version is in place, waiting for Inkling to open again.
    bool isReady() const { return m_ready; }

    // "inkling --update": the same from a terminal. Gives the exit code.
    static int runCommand(int &argc, char **argv);

    // How this copy was installed decides how it is updated.
    enum class Kind { Page, WindowsInstaller, AppImage, Deb, Rpm };
    static Kind kind();
    // Name of the release file for this kind, given the version ("1.2.0").
    static QString assetName(Kind kind, const QString &version);
    bool canInstall() const;
    // Downloads, checks and hands over the newer version (see canInstall()).
    void install(QWidget *parent);

    // "v1.2.0" against "1.1.9" and the like.
    static bool isNewer(const QString &remote, const QString &local);
    static QString downloadsPage();

Q_SIGNALS:
    void available();

private:
    struct Asset {
        QString url;
        QByteArray sha256;   // hex, from the release's digest
    };
    struct Release {
        QString version, url;
        QHash<QString, Asset> assets;
    };
    void fetch(const std::function<void(const Release &release, const QString &error)> &done);
    void remember(const Release &r);
    // Downloads the release file for this copy into m_dir and checks it.
    void download(const std::function<void(const QString &file, const QString &error)> &done);
    void installQuietly();
    bool finish(const QString &file, QWidget *parent, QString *error);
    static bool replaceAppImage(const QString &file, QString *error);
    static bool startInstaller(const QString &file);
    static QStringList packageCommand(const QString &file);
    void installPackage(const QString &file, QWidget *parent);
    void reopen();

    QNetworkAccessManager *m_net = nullptr;
    QString m_latest, m_url;
    QHash<QString, Asset> m_assets;
    std::unique_ptr<QTemporaryDir> m_dir;   // private, so nobody can swap the checked file
    QNetworkReply *m_reply = nullptr;       // the download going on
    bool m_quiet = false;                   // ...started by itself
    bool m_ready = false;
};
