// Preferences window. Every control applies immediately; there is no OK button.
#pragma once

#include "framedialog.h"

class QListWidget;
class QStackedWidget;
class QTableWidget;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;

class PreferencesDialog : public FramedDialog
{
    Q_OBJECT
public:
    explicit PreferencesDialog(QWidget *parent);
    void showPage(int index);
    int currentPage() const;
    enum Page { General, Appearance, EditorPage, Spelling, Files, Shortcuts, Advanced };

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    QWidget *buildGeneral();
    QWidget *buildAppearance();
    QWidget *buildEditor();
    QWidget *buildSpelling();
    QWidget *buildFiles();
    QWidget *buildShortcuts();
    QWidget *buildAdvanced();
    void fillShortcuts();
    void changed();
    QWidget *buildPage(int page);
    void resetSection(int page);
    void addReset(class QFormLayout *form, int page);
    void guardWheel(QWidget *page);

    QListWidget *m_nav;
    QStackedWidget *m_pages;
    QTableWidget *m_keys = nullptr;
    QKeySequenceEdit *m_keyEdit = nullptr;
    QLabel *m_keyConflict = nullptr;
    QLineEdit *m_keyFilter = nullptr;
};
