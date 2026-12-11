#pragma once

#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QWidget>

class CommandPalette;
class DocPage;
class Document;
class Editor;
class FindBar;
class FormatBar;
class Header;
class Outline;
class QAction;
class QLabel;
class QMenu;
class QMouseEvent;
class QStackedWidget;
class RichEditor;
class StatusBar;
class TabBar;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

    int tabCount() const;
    int currentIndex() const;
    void setCurrentIndex(int i);
    QList<Document *> documents() const;
    Document *currentDoc() const;
    DocPage *currentPage() const;
    DocPage *pageFor(const Document *d) const;
    Editor *currentEditor() const;
    // Split view: a second tab shown next to the current one.
    void showBeside(Document *d);
    void closeSplit();
    Document *besideDoc() const;

    void addDocument(Document *d, int index = -1, bool activate = true, DocPage *page = nullptr);
    DocPage *takeDocument(Document *d);
    void activateDocument(Document *d);
    void findInAllTabs();
    // Writes the note as a web page; asks where when target is empty.
    bool exportHtml(Document *d, QString target);
    // Word, OpenDocument, EPUB, LaTeX… through Pandoc, when it is installed.
    bool exportPandoc(Document *d, QString target);
    void newTab();
    bool closeTab(int index);
    bool saveDocument(Document *d, bool saveAs);
    bool currentIsPristine() const;
    void saveViewStates();
    void applySettings();
    // Puts every text in the window in the current language.
    void retranslate();
    void updateNotice();
    void showStorageError(const QString &error);
    void themeChanged();
    void applyShortcuts();
    void restoreFromJson(const class QJsonObject &o);
    class QJsonObject toJson() const;

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;
    void showEvent(QShowEvent *e) override;

private:
    void buildActions();
    void buildMenus();
    void applyTexts();
    QAction *act(const char *id) const;
    void onAction(const QString &id);
    void currentChanged(int index);
    void connectCurrent();
    void onEditorCreated(DocPage *page, Editor *e);
    void watchDocument(Document *d);
    void updateTabText(Document *d);
    void updateTitle();
    void updatePosition();
    void updateCounts();
    void updateFormatState();
    void updateStatusFile();
    void updateChrome();
    RichEditor *rich() const;

    void runSearch(bool jump, int direction);
    void replace(bool all);
    void openFindBar(bool withReplace);
    void insertDate();
    void gotoLine();
    void editLink();
    void openNoteLink(const QString &link);
    void insertImage();
    void showHistory();
    void printDocument(bool pdf);
    void renameTab(int index);
    void tabContextMenu(int index, const QPoint &global);
    void togglePin(Document *d);
    void duplicateTab(Document *d);
    void scheduleCounts();
    void startTabDrag(Document *d);
    void setFocusMode(bool on);
    void setFullscreen(bool on);
    void setOnTop(bool on);
    void switchMode(bool rich);
    void showInFolder(const QString &path);
    void openDialog();
    void buildRecentMenu();
    void buildClosedMenu();
    void escape();

    Header *m_header;
    TabBar *m_tabs;
    FormatBar *m_format;
    QStackedWidget *m_stack;
    class QSplitter *m_split;
    QWidget *m_side;
    QPointer<DocPage> m_sidePage;
    QList<DocPage *> pages() const;
    QWidget *m_body;
    FindBar *m_find;
    Outline *m_outline;
    QLabel *m_storage = nullptr;
    StatusBar *m_status;
    CommandPalette *m_palette;
    QHash<QString, QAction *> m_act;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_closedMenu = nullptr;
    QMenu *m_themeMenu = nullptr;
    QMenu *m_saveWith = nullptr;
    QMenu *m_reopenWith = nullptr;

    QTimer m_countTimer;
    QTimer m_outlineTimer;
    QTimer m_searchTimer;
    QList<QPair<int, int>> m_matches;
    int m_matchIndex = -1;
    QPointer<DocPage> m_connectedPage;
    QList<QMetaObject::Connection> m_conns;
    bool m_focusMode = false;
    bool m_wasMaximized = false;
    bool m_frameReady = false;
    bool m_updatingFormat = false;
};
