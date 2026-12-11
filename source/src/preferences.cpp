#include "preferences.h"
#include "i18n.h"
#include "actions.h"
#include "app.h"
#include "settings.h"
#include "spell.h"
#include "theme.h"
#include "updates.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QDir>
#include <QStandardPaths>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include "dialogs.h"
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QUrl>
#include <QSpacerItem>

namespace {

struct Builder {
    PreferencesDialog *dlg;
    QFormLayout *form;
    std::function<void()> changed;

    QLabel *section(const QString &title)
    {
        auto *l = new QLabel(QStringLiteral("<b>%1</b>").arg(title));
        l->setContentsMargins(0, form->rowCount() ? 14 : 0, 0, 2);
        form->addRow(l);
        return l;
    }
    QCheckBox *check(const QString &label, bool &ref)
    {
        auto *c = new QCheckBox(label);
        c->setChecked(ref);
        auto fn = changed;
        QObject::connect(c, &QCheckBox::toggled, dlg, [&ref, fn](bool v) {
            ref = v;
            fn();
        });
        form->addRow(c);
        return c;
    }
    QSpinBox *spin(const QString &label, int &ref, int min, int max, const QString &suffix = {})
    {
        auto *s = new QSpinBox;
        s->setRange(min, max);
        s->setValue(ref);
        s->setSuffix(suffix);
        s->setMaximumWidth(140);
        auto fn = changed;
        QObject::connect(s, &QSpinBox::valueChanged, dlg, [&ref, fn](int v) {
            ref = v;
            fn();
        });
        form->addRow(label, s);
        return s;
    }
    QComboBox *combo(const QString &label, const QList<QPair<QString, QString>> &items, QString &ref)
    {
        auto *c = new QComboBox;
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(14);
        for (const auto &it : items)
            c->addItem(it.first, it.second);
        c->setCurrentIndex(qMax(0, c->findData(ref)));
        auto fn = changed;
        QObject::connect(c, &QComboBox::currentIndexChanged, dlg, [&ref, fn, c](int) {
            ref = c->currentData().toString();
            fn();
        });
        form->addRow(label, c);
        return c;
    }
    QLabel *hint(const QString &text)
    {
        auto *l = new QLabel(text);
        l->setObjectName(QStringLiteral("Hint"));
        l->setWordWrap(true);
        form->addRow(l);
        return l;
    }
};

QWidget *page(QFormLayout **form)
{
    auto *inner = new QWidget;
    *form = new QFormLayout(inner);
    (*form)->setContentsMargins(24, 20, 24, 20);
    (*form)->setHorizontalSpacing(18);
    (*form)->setVerticalSpacing(10);
    (*form)->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    (*form)->setLabelAlignment(Qt::AlignLeft);
    auto *scroll = new QScrollArea;
    scroll->setWidget(inner);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return scroll;
}

QList<QPair<QString, QString>> themeItems(bool withSystem)
{
    QList<QPair<QString, QString>> items;
    if (withSystem)
        items.append({QApplication::translate("Inkling", "Automatic (follow system)"), QStringLiteral("system")});
    for (const Theme &t : theme::all())
        items.append({QApplication::translate("Inkling", t.name), t.id});
    return items;
}

} // namespace

PreferencesDialog::PreferencesDialog(QWidget *parent)
    : FramedDialog(parent, true)
{
    setWindowTitle(tr("Preferences"));
    setMinimumSize(820, 560);
    if (!cfg().prefsGeometry.isEmpty())
        restoreGeometry(cfg().prefsGeometry);

    m_nav = new QListWidget(body());
    m_nav->setObjectName(QStringLiteral("PrefsNav"));
    m_nav->setFixedWidth(190);
    m_pages = new QStackedWidget(body());

    const QList<QPair<QString, QWidget *>> pages = {
        {tr("General"), buildPage(General)},
        {tr("Appearance"), buildPage(Appearance)},
        {tr("Editor"), buildPage(EditorPage)},
        {tr("Spelling"), buildPage(Spelling)},
        {tr("Files"), buildPage(Files)},
        {tr("Keyboard shortcuts"), buildPage(Shortcuts)},
        {tr("Advanced"), buildPage(Advanced)},
    };
    for (const auto &p : pages) {
        m_nav->addItem(p.first);
        m_pages->addWidget(p.second);
    }
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);

    auto *h = new QHBoxLayout(body());
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    h->addWidget(m_nav);
    h->addWidget(m_pages, 1);
}

void PreferencesDialog::showPage(int index)
{
    m_nav->setCurrentRow(index);
}

int PreferencesDialog::currentPage() const
{
    return m_nav->currentRow();
}

void PreferencesDialog::closeEvent(QCloseEvent *e)
{
    cfg().prefsGeometry = saveGeometry();
    cfg().save();
    FramedDialog::closeEvent(e);
}

void PreferencesDialog::changed()
{
    inkApp()->applySettings();
}

namespace {
// Scrolling the page must not change a value by accident: the wheel only
// reaches these controls once they were clicked.
class WheelGuard : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Wheel) {
            auto *w = static_cast<QWidget *>(o);
            if (!w->hasFocus()) {
                if (QWidget *p = w->parentWidget())
                    QCoreApplication::sendEvent(p, e);
                return true;
            }
        }
        return false;
    }
};
} // namespace

void PreferencesDialog::guardWheel(QWidget *page)
{
    auto *guard = new WheelGuard(page);
    for (QWidget *w : page->findChildren<QWidget *>()) {
        if (qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w)) {
            w->setFocusPolicy(Qt::StrongFocus);
            w->installEventFilter(guard);
        }
    }
}

void PreferencesDialog::addReset(QFormLayout *form, int page)
{
    auto *row = new QHBoxLayout;
    row->addStretch(1);
    auto *b = new QPushButton(tr("Reset this section"));
    b->setToolTip(tr("Puts every option on this page back to its default value."));
    connect(b, &QPushButton::clicked, this, [this, page] { resetSection(page); });
    row->addWidget(b);
    form->addItem(new QSpacerItem(0, 18));
    form->addRow(row);
}

QWidget *PreferencesDialog::buildPage(int page)
{
    QWidget *w = nullptr;
    switch (page) {
    case General: w = buildGeneral(); break;
    case Appearance: w = buildAppearance(); break;
    case EditorPage: w = buildEditor(); break;
    case Spelling: w = buildSpelling(); break;
    case Files: w = buildFiles(); break;
    case Shortcuts: w = buildShortcuts(); break;
    default: w = buildAdvanced(); break;
    }
    guardWheel(w);
    return w;
}

void PreferencesDialog::resetSection(int page)
{
    Settings &s = cfg();
    const Settings d;
    switch (page) {
    case General:
        s.language = d.language;
        s.restoreSession = d.restoreSession;
        s.reopenAfterRestart = d.reopenAfterRestart;
        s.secondLaunchNewWindow = d.secondLaunchNewWindow;
        s.confirmClose = d.confirmClose;
        s.closedMax = d.closedMax;
        s.closedDays = d.closedDays;
        s.historyEnabled = d.historyEnabled;
        s.historyMinutes = d.historyMinutes;
        s.historyMax = d.historyMax;
        s.autosaveMs = d.autosaveMs;
        s.checkUpdates = d.checkUpdates;
        s.autoUpdate = d.autoUpdate;
        break;
    case Appearance:
        s.theme = d.theme;
        s.themeLight = d.themeLight;
        s.themeDark = d.themeDark;
        s.accent = d.accent;
        s.showStatusBar = d.showStatusBar;
        s.showFormatBar = d.showFormatBar;
        s.showOutline = d.showOutline;
        s.tabCloseAlways = d.tabCloseAlways;
        s.uiFontSize = d.uiFontSize;
        break;
    case EditorPage:
        s.fontFamily = d.fontFamily;
        s.fontSize = d.fontSize;
        s.codeFontFamily = d.codeFontFamily;
        s.lineHeight = d.lineHeight;
        s.maxWidth = d.maxWidth;
        s.limitWidth = d.limitWidth;
        s.wordWrap = d.wordWrap;
        s.lineNumbers = d.lineNumbers;
        s.highlightLine = d.highlightLine;
        s.cursorWidth = d.cursorWidth;
        s.focusDim = d.focusDim;
        s.typewriter = d.typewriter;
        s.autoFormat = d.autoFormat;
        s.autoLinks = d.autoLinks;
        s.smartLists = d.smartLists;
        s.tabWidth = d.tabWidth;
        s.useSpaces = d.useSpaces;
        s.dateFormat = d.dateFormat;
        break;
    case Spelling:
        s.spellcheck = d.spellcheck;
        s.spellLanguages = d.spellLanguages;
        break;
    case Files:
        s.defaultMode = d.defaultMode;
        s.saveDir = d.saveDir;
        s.defaultEncoding = d.defaultEncoding;
        s.defaultEol = d.defaultEol;
        s.largeFileMB = d.largeFileMB;
        s.watchFiles = d.watchFiles;
        s.autoReload = d.autoReload;
        break;
    default:
        return;
    }
    changed();
    // Rebuild the page so every control shows its default again.
    QWidget *old = m_pages->widget(page);
    m_pages->insertWidget(page, buildPage(page));
    m_pages->removeWidget(old);
    old->deleteLater();
    m_pages->setCurrentIndex(page);
}

QWidget *PreferencesDialog::buildGeneral()
{
    QFormLayout *f;
    QWidget *w = page(&f);
    Builder b{this, f, [this] { changed(); }};
    Settings &s = cfg();
    b.section(tr("Language"));
    QList<QPair<QString, QString>> langs{{tr("Automatic"), QStringLiteral("system")}};
    for (const auto &[code, name] : i18n::languages())
        langs.append({name, code});
    b.combo(tr("Interface language"), langs, s.language);

    b.section(tr("Startup and windows"));
    b.check(tr("Restore tabs and windows from the last session"), s.restoreSession);
    b.check(tr("Open Inkling again after restarting the computer, if it was open"), s.reopenAfterRestart);
    auto *c = new QComboBox;
    c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    c->setMinimumContentsLength(14);
    c->addItem(tr("Open a new window"), true);
    c->addItem(tr("Open a new tab in the last window"), false);
    c->setCurrentIndex(s.secondLaunchNewWindow ? 0 : 1);
    connect(c, &QComboBox::currentIndexChanged, this, [this, c] {
        cfg().secondLaunchNewWindow = c->currentData().toBool();
        changed();
    });
    f->addRow(tr("When Inkling is launched again"), c);

    b.section(tr("Closing tabs"));
    b.check(tr("Ask before closing a tab that has unsaved changes"), s.confirmClose);
    b.spin(tr("Closed tabs to remember"), s.closedMax, 0, 200);
    b.spin(tr("Keep closed tabs for"), s.closedDays, 1, 365, tr(" days"));
    b.hint(tr("Closed tabs can be reopened with Ctrl+Shift+T or from File ▸ Recently closed."));

    b.section(tr("Safety"));
    b.spin(tr("Autosave delay"), s.autosaveMs, 100, 5000, QStringLiteral(" ms"));
    b.check(tr("Keep a version history of every note"), s.historyEnabled);
    b.spin(tr("Save a version every"), s.historyMinutes, 1, 240, tr(" min"));
    b.spin(tr("Versions to keep per note"), s.historyMax, 1, 500);
    b.hint(tr("Notes are always written to disk while you type, even when they have never been saved as a file."));

    b.section(tr("Updates"));
    b.check(tr("Let me know when a new version is available"), s.checkUpdates);
    if (Updates::kind() == Updates::Kind::AppImage)
        b.check(tr("Install new versions automatically"), s.autoUpdate);
    b.hint(tr("Inkling asks GitHub for the latest release once a day. Nothing about you or your notes is sent."));
    addReset(f, General);
    return w;
}

QWidget *PreferencesDialog::buildAppearance()
{
    QFormLayout *f;
    QWidget *w = page(&f);
    Builder b{this, f, [this] { changed(); }};
    Settings &s = cfg();
    b.section(tr("Theme"));
    b.combo(tr("Theme"), themeItems(true), s.theme);
    b.combo(tr("Light theme for automatic mode"), themeItems(false), s.themeLight);
    b.combo(tr("Dark theme for automatic mode"), themeItems(false), s.themeDark);

    auto *accentRow = new QWidget;
    auto *ah = new QHBoxLayout(accentRow);
    ah->setContentsMargins(0, 0, 0, 0);
    auto *pick = new QPushButton(tr("Choose…"));
    auto *reset = new QPushButton(tr("Use theme colour"));
    auto *system = new QPushButton(tr("Use system colour"));
    auto *swatch = new QLabel;
    swatch->setFixedSize(22, 22);
    auto updateSwatch = [swatch] {
        swatch->setStyleSheet(QStringLiteral("background:%1; border-radius:11px;").arg(theme::current().accent.name()));
    };
    updateSwatch();
    ah->addWidget(swatch);
    ah->addWidget(pick);
    ah->addWidget(reset);
    ah->addWidget(system);
    ah->addStretch(1);
    connect(pick, &QPushButton::clicked, this, [this, updateSwatch] {
        const QColor c = dialogs::getColor(this, theme::current().accent, tr("Accent colour"));
        if (c.isValid()) {
            cfg().accent = c.name();
            changed();
            updateSwatch();
        }
    });
    connect(reset, &QPushButton::clicked, this, [this, updateSwatch] {
        cfg().accent.clear();
        changed();
        updateSwatch();
    });
    connect(system, &QPushButton::clicked, this, [this, updateSwatch] {
        cfg().accent = QStringLiteral("system");
        changed();
        updateSwatch();
    });
    f->addRow(tr("Accent colour"), accentRow);

    b.section(tr("Layout"));
    b.check(tr("Show the formatting bar"), s.showFormatBar);
    b.check(tr("Show the status bar"), s.showStatusBar);
    b.check(tr("Show the outline panel"), s.showOutline);
    b.check(tr("Always show the close button on tabs"), s.tabCloseAlways);
    b.spin(tr("Interface text size"), s.uiFontSize, 0, 32, tr(" pt"))->setSpecialValueText(tr("System"));
    addReset(f, Appearance);
    return w;
}

QWidget *PreferencesDialog::buildEditor()
{
    QFormLayout *f;
    QWidget *w = page(&f);
    Builder b{this, f, [this] { changed(); }};
    Settings &s = cfg();
    b.section(tr("Text"));
    auto *font = new QFontComboBox;
    font->setCurrentFont(QFont(s.fontFamily.isEmpty() ? inkApp()->defaultEditorFamily() : s.fontFamily));
    connect(font, &QFontComboBox::currentFontChanged, this, [this](const QFont &ft) {
        cfg().fontFamily = ft.family();
        changed();
    });
    f->addRow(tr("Font"), font);
    auto *size = new QDoubleSpinBox;
    size->setRange(6, 72);
    size->setSingleStep(0.5);
    size->setValue(s.fontSize);
    size->setSuffix(tr(" pt"));
    size->setMaximumWidth(140);
    connect(size, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        cfg().fontSize = v;
        changed();
    });
    f->addRow(tr("Size"), size);
    auto *code = new QFontComboBox;
    code->setFontFilters(QFontComboBox::MonospacedFonts);
    code->setCurrentFont(QFont(s.codeFontFamily.isEmpty() ? inkApp()->defaultMonoFamily() : s.codeFontFamily));
    connect(code, &QFontComboBox::currentFontChanged, this, [this](const QFont &ft) {
        cfg().codeFontFamily = ft.family();
        changed();
    });
    f->addRow(tr("Code font"), code);
    b.spin(tr("Line spacing"), s.lineHeight, 80, 250, QStringLiteral(" %"));
    b.hint(tr("Changing the line spacing resets the undo history of open formatted notes."));
    b.check(tr("Keep the text in a centred column (reading margins)"), s.limitWidth);
    b.spin(tr("Maximum column width"), s.maxWidth, 300, 4000, QStringLiteral(" px"));
    b.check(tr("Wrap long lines"), s.wordWrap);
    b.check(tr("Show line numbers in plain text"), s.lineNumbers);
    b.check(tr("Highlight the current line"), s.highlightLine);
    b.spin(tr("Cursor width"), s.cursorWidth, 1, 4, QStringLiteral(" px"));
    b.combo(tr("Dim the rest of the text"), {{QStringLiteral("off"), tr("No")},
                                             {QStringLiteral("sentence"), tr("All but the current sentence")},
                                             {QStringLiteral("paragraph"), tr("All but the current paragraph")}},
            s.focusDim);
    b.check(tr("Typewriter scrolling: keep the current line in the middle"), s.typewriter);

    b.section(tr("Typing"));
    b.check(tr("Format Markdown while typing (# heading, - list, **bold**…)"), s.autoFormat);
    b.check(tr("Turn web addresses into links"), s.autoLinks);
    b.check(tr("Continue lists in plain text files"), s.smartLists);
    b.spin(tr("Tab width"), s.tabWidth, 1, 16);
    b.check(tr("Insert spaces instead of tabs"), s.useSpaces);
    auto *date = new QLineEdit(s.dateFormat);
    date->setPlaceholderText(tr("System default (e.g. dd/MM/yyyy HH:mm)"));
    connect(date, &QLineEdit::textChanged, this, [this](const QString &t) {
        cfg().dateFormat = t;
        changed();
    });
    f->addRow(tr("Date format (F5)"), date);
    addReset(f, EditorPage);
    return w;
}

QWidget *PreferencesDialog::buildSpelling()
{
    QFormLayout *f;
    QWidget *w = page(&f);
    Builder b{this, f, [this] { changed(); }};
    Settings &s = cfg();
    SpellChecker *sc = SpellChecker::instance();
    if (!SpellChecker::compiledIn()) {
        b.hint(tr("This build of Inkling was compiled without spell checking."));
        return w;
    }
    b.check(tr("Check spelling while typing"), s.spellcheck);
    b.section(tr("Dictionaries"));
    auto *list = new QListWidget;
    list->setMinimumHeight(180);
    const QStringList avail = sc->availableLanguages();
    const QStringList active = s.spellLanguages.isEmpty() ? sc->defaultLanguages() : s.spellLanguages;
    for (const QString &l : avail) {
        const QLocale loc(l);
        QString name = loc.nativeLanguageName();
        if (!loc.nativeTerritoryName().isEmpty())
            name += QStringLiteral(" (") + loc.nativeTerritoryName() + u')';
        auto *it = new QListWidgetItem(name.isEmpty() ? l : name + QStringLiteral("  ·  ") + l, list);
        it->setData(Qt::UserRole, l);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(active.contains(l) ? Qt::Checked : Qt::Unchecked);
    }
    connect(list, &QListWidget::itemChanged, this, [this, list] {
        QStringList langs;
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->checkState() == Qt::Checked)
                langs << list->item(i)->data(Qt::UserRole).toString();
        cfg().spellLanguages = langs;
        changed();
    });
    f->addRow(list);
    const QString userDir = Settings::dataDir() + QStringLiteral("/dictionaries");
    if (avail.isEmpty())
        b.hint(tr("No dictionaries were found. Install your distribution's Hunspell dictionaries (for example "
                  "hunspell-es and hunspell-en) or copy .aff and .dic files into:"));
    else
        b.hint(tr("More dictionaries can be added by copying .aff and .dic files into:"));
    auto *open = new QPushButton(userDir);
    connect(open, &QPushButton::clicked, this, [userDir] {
        QDir().mkpath(userDir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(userDir));
    });
    f->addRow(open);
    addReset(f, Spelling);
    return w;
}

QWidget *PreferencesDialog::buildFiles()
{
    QFormLayout *f;
    QWidget *w = page(&f);
    Builder b{this, f, [this] { changed(); }};
    Settings &s = cfg();
    b.section(tr("New notes"));
    b.combo(tr("Format of new notes"), {{tr("Formatted text (Markdown, .md)"), QStringLiteral("rich")},
                                        {tr("Plain text (.txt)"), QStringLiteral("plain")}}, s.defaultMode);
    auto *dirRow = new QWidget;
    auto *dh = new QHBoxLayout(dirRow);
    dh->setContentsMargins(0, 0, 0, 0);
    auto *dir = new QLineEdit(s.saveDir);
    dir->setPlaceholderText(tr("Documents folder"));
    auto *choose = new QPushButton(tr("Choose…"));
    dh->addWidget(dir, 1);
    dh->addWidget(choose);
    connect(dir, &QLineEdit::textChanged, this, [this](const QString &t) {
        cfg().saveDir = t;
        changed();
    });
    connect(choose, &QPushButton::clicked, this, [this, dir] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Default folder"), dir->text());
        if (!d.isEmpty())
            dir->setText(d);
    });
    f->addRow(tr("Default folder for saving"), dirRow);
    b.combo(tr("Encoding of new files"), {{QStringLiteral("UTF-8"), QStringLiteral("UTF-8")},
                                          {tr("UTF-8 with BOM"), QStringLiteral("UTF-8 BOM")},
                                          {QStringLiteral("UTF-16 LE"), QStringLiteral("UTF-16 LE")}}, s.defaultEncoding);
    b.combo(tr("Line endings of new files"), {{tr("System default"), QStringLiteral("system")},
                                              {QStringLiteral("LF (Linux, macOS)"), QStringLiteral("lf")},
                                              {QStringLiteral("CRLF (Windows)"), QStringLiteral("crlf")}}, s.defaultEol);
    b.section(tr("Opening files"));
    b.spin(tr("Open as plain text when larger than"), s.largeFileMB, 1, 512, QStringLiteral(" MB"));
    b.check(tr("Watch open files for changes made by other programs"), s.watchFiles);
    b.check(tr("Reload them automatically when there are no unsaved changes"), s.autoReload);
    addReset(f, Files);
    return w;
}

QWidget *PreferencesDialog::buildShortcuts()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(24, 20, 24, 20);
    m_keyFilter = new QLineEdit;
    m_keyFilter->setPlaceholderText(tr("Search commands"));
    m_keyFilter->setClearButtonEnabled(true);
    v->addWidget(m_keyFilter);
    m_keys = new QTableWidget(0, 2);
    m_keys->setHorizontalHeaderLabels({tr("Command"), tr("Shortcut")});
    m_keys->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_keys->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_keys->verticalHeader()->hide();
    m_keys->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_keys->setSelectionMode(QAbstractItemView::SingleSelection);
    m_keys->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_keys->setShowGrid(false);
    v->addWidget(m_keys, 1);

    auto *row = new QHBoxLayout;
    m_keyEdit = new QKeySequenceEdit;
    m_keyEdit->setMinimumWidth(190);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    m_keyEdit->setMaximumSequenceLength(1);
#endif
    auto *assign = new QPushButton(tr("Assign"));
    auto *clear = new QPushButton(tr("Remove"));
    auto *reset = new QPushButton(tr("Default"));
    auto *resetAll = new QPushButton(tr("Reset all"));
    row->addWidget(m_keyEdit, 1);
    row->addWidget(assign);
    row->addWidget(clear);
    row->addWidget(reset);
    row->addStretch(1);
    row->addWidget(resetAll);
    v->addLayout(row);
    m_keyConflict = new QLabel;
    m_keyConflict->setObjectName(QStringLiteral("Hint"));
    v->addWidget(m_keyConflict);

    auto currentId = [this]() -> QString {
        const int r = m_keys->currentRow();
        return r >= 0 ? m_keys->item(r, 0)->data(Qt::UserRole).toString() : QString();
    };
    auto setKeys = [this, currentId](const QList<QKeySequence> &k, bool isDefault) {
        const QString id = currentId();
        if (id.isEmpty())
            return;
        if (isDefault)
            cfg().shortcuts.remove(id);
        else
            cfg().shortcuts.insert(id, actions::toText(k));
        const int r = m_keys->currentRow();
        fillShortcuts();
        m_keys->selectRow(r);
        changed();
    };
    connect(m_keys, &QTableWidget::currentCellChanged, this, [this, currentId] {
        const QList<QKeySequence> k = actions::shortcuts(currentId());
        m_keyEdit->setKeySequence(k.value(0));
        m_keyConflict->clear();
    });
    connect(m_keyEdit, &QKeySequenceEdit::keySequenceChanged, this, [this, currentId](const QKeySequence &k) {
        m_keyConflict->clear();
        if (k.isEmpty())
            return;
        for (const ActionDef &d : actions::all()) {
            if (QLatin1String(d.id) != currentId() && actions::shortcuts(QLatin1String(d.id)).contains(k)) {
                m_keyConflict->setText(tr("Already used by “%1”. Assigning it moves it here.").arg(tr(d.text)));
                break;
            }
        }
    });
    connect(assign, &QPushButton::clicked, this, [this, setKeys, currentId] {
        const QKeySequence k = m_keyEdit->keySequence();
        if (k.isEmpty())
            return;
        // Steal the shortcut from any other command first.
        for (const ActionDef &d : actions::all()) {
            const QString id = QLatin1String(d.id);
            if (id == currentId())
                continue;
            QList<QKeySequence> ks = actions::shortcuts(id);
            if (ks.removeAll(k))
                cfg().shortcuts.insert(id, actions::toText(ks));
        }
        setKeys({k}, false);
    });
    connect(clear, &QPushButton::clicked, this, [setKeys] { setKeys({}, false); });
    connect(reset, &QPushButton::clicked, this, [setKeys] { setKeys({}, true); });
    connect(resetAll, &QPushButton::clicked, this, [this] {
        cfg().shortcuts.clear();
        fillShortcuts();
        changed();
    });
    connect(m_keyFilter, &QLineEdit::textChanged, this, [this] { fillShortcuts(); });
    fillShortcuts();
    return w;
}

void PreferencesDialog::fillShortcuts()
{
    const QString filter = m_keyFilter ? m_keyFilter->text().trimmed() : QString();
    m_keys->setRowCount(0);
    for (const ActionDef &d : actions::all()) {
        const QString text = tr(d.text).remove(u'&');
        const QString keys = actions::toText(actions::shortcuts(QLatin1String(d.id)));
        QStringList nat;
        for (const QKeySequence &k : actions::shortcuts(QLatin1String(d.id)))
            nat << k.toString(QKeySequence::NativeText);
        if (!filter.isEmpty() && !text.contains(filter, Qt::CaseInsensitive) && !keys.contains(filter, Qt::CaseInsensitive))
            continue;
        const int r = m_keys->rowCount();
        m_keys->insertRow(r);
        auto *a = new QTableWidgetItem(text);
        a->setData(Qt::UserRole, QLatin1String(d.id));
        m_keys->setItem(r, 0, a);
        m_keys->setItem(r, 1, new QTableWidgetItem(nat.join(QStringLiteral(", "))));
    }
}

QWidget *PreferencesDialog::buildAdvanced()
{
    QFormLayout *f;
    QWidget *w = page(&f);
    Builder b{this, f, [this] { changed(); }};
    b.section(tr("Data"));
    b.hint(tr("Your session, closed tabs and version history are stored in:"));
    auto *open = new QPushButton(Settings::dataDir());
    connect(open, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(Settings::dataDir())); });
    f->addRow(open);
    if (Settings::portable())
        b.hint(tr("Portable mode is active (a “portable” file sits next to the program)."));
    b.section(tr("Settings file"));
    b.hint(tr("Take your preferences and shortcuts to another computer, or keep a copy."));
    auto *exportBtn = new QPushButton(tr("Export settings…"));
    auto *importBtn = new QPushButton(tr("Import settings…"));
    connect(exportBtn, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getSaveFileName(this, tr("Export settings"),
                                                          QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                                              + QStringLiteral("/inkling-settings.ini"),
                                                          tr("Settings (*.ini)"));
        if (!file.isEmpty() && !cfg().exportTo(file))
            dialogs::message(this, tr("Export settings"), tr("Could not write %1.").arg(QDir::toNativeSeparators(file)));
    });
    connect(importBtn, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Import settings"),
                                                          QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                                                          tr("Settings (*.ini)"));
        if (file.isEmpty())
            return;
        if (!cfg().importFrom(file)) {
            dialogs::message(this, tr("Import settings"), tr("%1 is not an Inkling settings file.").arg(QDir::toNativeSeparators(file)));
            return;
        }
        changed();
        close();
    });
    auto *moveRow = new QHBoxLayout;
    moveRow->addWidget(exportBtn);
    moveRow->addWidget(importBtn);
    moveRow->addStretch(1);
    f->addRow(moveRow);
    b.section(tr("Maintenance"));
    auto *clearClosed = new QPushButton(tr("Forget recently closed tabs"));
    connect(clearClosed, &QPushButton::clicked, this, [this] {
        if (dialogs::confirm(this, tr("Forget closed tabs"), tr("Permanently forget every recently closed tab?"), tr("Forget")))
            inkApp()->clearClosedTabs();
    });
    f->addRow(clearClosed);
    auto *resetAll = new QPushButton(tr("Restore default preferences"));
    connect(resetAll, &QPushButton::clicked, this, [this] {
        if (!dialogs::confirm(this, tr("Restore defaults"), tr("Reset every preference to its default value? Your notes are not affected."), tr("Restore")))
            return;
        const QStringList recent = cfg().recentFiles;
        cfg() = Settings();
        cfg().recentFiles = recent;
        changed();
        close();
    });
    f->addRow(resetAll);
    return w;
}
