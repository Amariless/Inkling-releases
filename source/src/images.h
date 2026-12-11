// Images in Markdown notes: "![alt](src)" is shown in the text. Sources are
// resolved against the note's folder; remote ones load in the background.
#pragma once

#include <QString>
#include <functional>

class QImage;
class QMimeData;
class QTextDocument;
class QUrl;

namespace images {

// Makes doc show its images. folder() gives the note's folder, or "" for a
// note that was never saved (only absolute sources work there).
void install(QTextDocument *doc, std::function<QString()> folder);
QString folderOf(const QTextDocument *doc);

bool isImageFile(const QString &path);
// Where an image source of a note in noteFolder points: a file or web URL,
// or an empty one when it cannot be resolved.
QUrl resolve(const QString &source, const QString &noteFolder);
// How a note in noteFolder refers to file: relative when it is inside that
// folder, absolute otherwise, with "/" separators.
QString referenceFor(const QString &file, const QString &noteFolder);

// Where pasted images of notes without a folder go (the data folder).
void setFallbackFolder(const QString &folder);
// Saves a pasted image as PNG in "<noteFolder>/images" (or the fallback
// folder's "images" for a note without a folder). Gives the reference to insert, or ""
// with *error set.
QString savePasted(const QImage &image, const QString &noteFolder, QString *error);

// Widest an image is drawn, in device-independent pixels.
inline constexpr int kMaxWidth = 1000;

} // namespace images
