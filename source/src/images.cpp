#include "images.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPointer>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>

#define T(x) QCoreApplication::translate("Inkling", x)

namespace images {
namespace {

struct DocInfo {
    std::function<QString()> folder;
    QSet<QString> pending;   // remote images being downloaded
    bool relayoutQueued = false;
};

QHash<const QTextDocument *, DocInfo> &docs()
{
    static QHash<const QTextDocument *, DocInfo> h;
    return h;
}

QString &fallback()
{
    static QString f;
    return f;
}

constexpr qint64 kMaxDownload = 20 * 1024 * 1024;

qreal screenRatio()
{
    return qMax<qreal>(1.0, qGuiApp ? qGuiApp->devicePixelRatio() : 1.0);
}

// Reads an image no wider than kMaxWidth, sharp on this screen.
QImage fit(QImageReader &r)
{
    r.setAutoTransform(true);
    const QSize src = r.size();
    const int cap = qRound(kMaxWidth * screenRatio());
    qreal f = 1;
    if (src.isValid() && qMax(src.width(), src.height()) > cap) {
        f = qreal(cap) / qMax(src.width(), src.height());
        r.setScaledSize(QSize(qMax(1, qRound(src.width() * f)), qMax(1, qRound(src.height() * f))));
    }
    QImage img = r.read();
    if (img.isNull())
        return img;
    const qreal shown = qMin<qreal>(img.width() / f, kMaxWidth);
    img.setDevicePixelRatio(img.width() / shown);
    return img;
}

QImage fitData(QByteArray data)
{
    QBuffer buf(&data);
    buf.open(QIODevice::ReadOnly);
    QImageReader r(&buf);
    return fit(r);
}

// A dashed box with the file name, for images that cannot be shown.
QImage placeholder(const QString &text)
{
    const qreal dpr = screenRatio();
    const QFont font = QGuiApplication::font();
    const QFontMetricsF fm(font);
    const QString label = fm.elidedText(text.isEmpty() ? QStringLiteral("?") : text, Qt::ElideMiddle, 360);
    const QSizeF size(fm.horizontalAdvance(label) + 50, fm.height() + 18);
    QImage img((size * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(dpr);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QColor muted = QGuiApplication::palette().color(QPalette::Text);
    muted.setAlphaF(0.55);
    QColor border = muted;
    border.setAlphaF(0.3);
    p.setPen(QPen(border, 1, Qt::DashLine));
    p.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1), 6, 6);
    // A small picture: frame, sun and hill.
    const QRectF ic(12, (size.height() - 14) / 2, 18, 14);
    p.setPen(QPen(muted, 1.3));
    p.drawRoundedRect(ic, 2, 2);
    p.drawEllipse(QPointF(ic.left() + 5.5, ic.top() + 4.5), 1.6, 1.6);
    QPainterPath hill;
    hill.moveTo(ic.left() + 2, ic.bottom() - 2);
    hill.lineTo(ic.left() + 8, ic.top() + 7);
    hill.lineTo(ic.left() + 12, ic.top() + 10);
    hill.lineTo(ic.right() - 2, ic.top() + 5);
    hill.lineTo(ic.right() - 2, ic.bottom() - 2);
    p.drawPath(hill);
    p.setFont(font);
    p.drawText(QRectF(38, 0, size.width() - 44, size.height()), Qt::AlignVCenter | Qt::AlignLeft, label);
    return img;
}

QString labelFor(const QUrl &url)
{
    const QString name = QFileInfo(url.path()).fileName();
    return name.isEmpty() ? url.toString() : name;
}

// Re-lays out the lines with images once a downloaded one arrives.
void queueRelayout(QTextDocument *doc)
{
    DocInfo &info = docs()[doc];
    if (info.relayoutQueued)
        return;
    info.relayoutQueued = true;
    QTimer::singleShot(50, doc, [doc] {
        docs()[doc].relayoutQueued = false;
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
            if (b.text().contains(QChar::ObjectReplacementCharacter))
                doc->markContentsDirty(b.position(), b.length());
    });
}

QNetworkAccessManager *network()
{
    static QPointer<QNetworkAccessManager> net;
    if (!net)
        net = new QNetworkAccessManager(QCoreApplication::instance());
    return net;
}

void fetch(QTextDocument *doc, const QUrl &url)
{
    DocInfo &info = docs()[doc];
    const QString key = url.toString();
    if (info.pending.contains(key))
        return;
    info.pending.insert(key);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString(QStringLiteral("Inkling/") + QCoreApplication::applicationVersion()));
    req.setTransferTimeout(20000);
    QNetworkReply *reply = network()->get(req);
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64 total) {
        if (got > kMaxDownload || total > kMaxDownload)
            reply->abort();
    });
    QPointer<QTextDocument> guard(doc);
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, guard, url] {
        reply->deleteLater();
        if (!guard || reply->error() != QNetworkReply::NoError)
            return;
        const QImage img = fitData(reply->readAll());
        if (img.isNull())
            return;
        guard->addResource(QTextDocument::ImageResource, url, img);
        queueRelayout(guard);
    });
}

QString localPath(const QUrl &url, const QString &folder)
{
    if (url.isLocalFile())
        return url.toLocalFile();
    const QString scheme = url.scheme();
    if (scheme.size() == 1) // "C:/…" reads as a scheme
        return QDir::fromNativeSeparators(scheme.toUpper() + u':' + url.path(QUrl::FullyDecoded));
    if (!scheme.isEmpty())
        return {};
    QString p = QDir::fromNativeSeparators(url.path(QUrl::FullyDecoded));
    if (p.startsWith(QStringLiteral("~/")))
        p = QDir::homePath() + p.mid(1);
    if (QDir::isAbsolutePath(p))
        return p;
    if (folder.isEmpty() || p.isEmpty())
        return {};
    return QDir(folder).filePath(p);
}

QVariant provide(QTextDocument *doc, const QUrl &url)
{
    const QString scheme = url.scheme().toLower();
    if (scheme == u"http" || scheme == u"https") {
        fetch(doc, url);
        return placeholder(labelFor(url));
    }
    if (scheme == u"data") {
        // data:image/png;base64,…
        const QByteArray s = url.toEncoded();
        const int comma = int(s.indexOf(','));
        if (comma > 0) {
            const QByteArray head = s.left(comma);
            QByteArray body = QByteArray::fromPercentEncoding(s.mid(comma + 1));
            if (head.endsWith(";base64"))
                body = QByteArray::fromBase64(body);
            const QImage img = fitData(body);
            if (!img.isNull())
                return img;
        }
        return placeholder(QStringLiteral("data:"));
    }
    const QString path = localPath(url, folderOf(doc));
    if (!path.isEmpty()) {
        QImageReader r(path);
        const QImage img = fit(r);
        if (!img.isNull())
            return img;
    }
    return placeholder(labelFor(url));
}

} // namespace

QUrl resolve(const QString &source, const QString &noteFolder)
{
    const QUrl url(source);
    const QString scheme = url.scheme().toLower();
    if (scheme == u"http" || scheme == u"https")
        return url;
    const QString path = localPath(url, noteFolder);
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

void install(QTextDocument *doc, std::function<QString()> folder)
{
    docs()[doc].folder = std::move(folder);
    QObject::connect(doc, &QObject::destroyed, [doc] { docs().remove(doc); });
    doc->setResourceProvider([doc](const QUrl &url) { return provide(doc, url); });
}

QString folderOf(const QTextDocument *doc)
{
    const auto it = docs().constFind(doc);
    return it != docs().cend() && it->folder ? it->folder() : QString();
}

bool isImageFile(const QString &path)
{
    static const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    const QByteArray suffix = QFileInfo(path).suffix().toLower().toLatin1();
    return !suffix.isEmpty() && formats.contains(suffix);
}

QString referenceFor(const QString &file, const QString &noteFolder)
{
    const QString abs = QDir::fromNativeSeparators(QFileInfo(file).absoluteFilePath());
    if (!noteFolder.isEmpty()) {
        const QString rel = QDir(noteFolder).relativeFilePath(abs);
        if (!rel.startsWith(QStringLiteral("..")) && !QDir::isAbsolutePath(rel))
            return rel;
    }
    return abs;
}

void setFallbackFolder(const QString &folder)
{
    fallback() = folder;
}

QString savePasted(const QImage &image, const QString &noteFolder, QString *error)
{
    const QString base = noteFolder.isEmpty() ? fallback() : noteFolder;
    QDir dir(base);
    if (base.isEmpty() || !dir.mkpath(QStringLiteral("images")) || !dir.cd(QStringLiteral("images"))) {
        *error = T("Could not create the folder %1").arg(QDir::toNativeSeparators(QDir(base).filePath(QStringLiteral("images"))));
        return {};
    }
    const QString stem = QStringLiteral("image-") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString path = dir.filePath(stem + QStringLiteral(".png"));
    for (int n = 2; QFileInfo::exists(path); ++n)
        path = dir.filePath(stem + u'-' + QString::number(n) + QStringLiteral(".png"));
    QImageWriter w(path, "png");
    if (!w.write(image)) {
        *error = w.errorString();
        QFile::remove(path);
        return {};
    }
    return referenceFor(path, noteFolder);
}

} // namespace images
