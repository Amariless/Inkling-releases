<p align="center">
  <img src="docs/icon.png" width="96" alt="Inkling icon">
</p>

<h1 align="center">Inkling</h1>

<p align="center">
  A fast, lightweight notepad that formats as you type and never loses what you write.
</p>

<p align="center">
  <a href="https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Windows-Setup.exe"><img src="https://img.shields.io/badge/Windows-Installer_.exe-17161c?style=for-the-badge&labelColor=4f7cff&logo=data:image/svg%2bxml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCI+PHBhdGggZmlsbD0id2hpdGUiIGQ9Ik0wIDMuNCA5LjggMnY5LjRIMHpNMTEgMS44IDI0IDB2MTEuM0gxMXpNMCAxMi42aDkuOFYyMkwwIDIwLjZ6TTExIDEyLjZoMTNWMjRsLTEzLTEuOHoiLz48L3N2Zz4=" alt="Download for Windows"></a>
  <a href="https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Linux-x86_64.AppImage"><img src="https://img.shields.io/badge/Linux-AppImage-17161c?style=for-the-badge&labelColor=4f7cff&logo=linux&logoColor=white" alt="Download for Linux"></a>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-4f7cff" alt="MIT license"></a>
  <a href="source"><img src="https://img.shields.io/badge/source-C%2B%2B20_%2F_Qt_6-4f7cff" alt="Source code"></a>
</p>

<p align="center">
  <img src="docs/screenshot.png" width="820" alt="A note in Inkling with headings, a task list and a Python code block">
</p>

## What it is

Inkling opens in an instant and stays light, even with dozens of tabs and huge files. Write as you would in any notepad and the formatting appears on its own. Your notes are saved as regular Markdown (`.md`) or plain text (`.txt`) files, so any other program can open them.

<table>
  <tr>
    <td width="33%" valign="top">
      <h3>Fast and light</h3>
      <p>Opens before you can blink and uses very little memory. Even a file with hundreds of thousands of lines opens in about a second.</p>
    </td>
    <td width="33%" valign="top">
      <h3>Markdown or plain text</h3>
      <p>Write formatted notes in Markdown, or plain <code>.txt</code> files that still continue your lists and keep your indentation.</p>
    </td>
    <td width="33%" valign="top">
      <h3>Nothing gets lost</h3>
      <p>Every note is saved as you type, even if you never saved it as a file. Close the app and everything comes back exactly as it was.</p>
    </td>
  </tr>
</table>

## Markdown, as you type

| Type this | You get |
|---|---|
| `# ` to `###### ` | Headings, from large to small |
| `**bold**`, `*italic*`, `~~strike~~` | **Bold**, *italic* and ~~strikethrough~~ text |
| `` `code` `` | Inline `code` |
| `- `, `1. ` | Bulleted and numbered lists, nested with <kbd>Tab</kbd> |
| `[ ] ` | Task lists with checkboxes you can click |
| `> ` | Quotes |
| `---` | A divider line |
| `[text](link)` | Links. Web addresses also turn into links on their own. |
| ```` ``` ```` | A code block |
| `\| a \| b \|` + <kbd>Enter</kbd> | A table. <kbd>Tab</kbd> moves between cells and adds rows. |

**Code blocks** highlight 28 languages, including Python, JavaScript, TypeScript, C, C++, C#, Java, Rust, Go, Kotlin, Swift, PHP, SQL, HTML, CSS, JSON, YAML and Bash. Pick the language in the corner of the block or by typing it after the backticks (```` ```python ````), and copy the whole block with one button.

**Notes from other apps stay intact.** Front matter (`---` at the top), footnotes (`[^1]`), links between notes (`[[another note]]`) and math (`$x^2$`, `$$` blocks) are kept exactly as written, so notes from Obsidian, Jekyll or Pandoc can be edited safely. <kbd>Ctrl</kbd>+click a `[[link]]` to open that note (or create it), or a footnote to jump to it.

Changed your mind? <kbd>Ctrl</kbd>+<kbd>Z</kbd> turns the formatting back into plain text. Pasting from a website keeps only what Markdown can show, and <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>V</kbd> pastes with no formatting at all.

## Everything else

<details>
<summary><b>Tabs and windows</b></summary>
<br>

- Drag a tab out to turn it into its own window, or onto another window to move it there.
- Pin, rename and reorder tabs. New notes name themselves after their first line.
- Reopen closed tabs with <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>T</kbd>, even days later.
- Opening a file from your file manager adds it to the window you already have open.
- **Split view**: two tabs side by side (<kbd>Ctrl</kbd>+<kbd>\\</kbd>, or right-click a tab).

</details>

<details>
<summary><b>Never lose a thing</b></summary>
<br>

- Notes are saved a moment after you stop typing, whether or not they're saved as a file.
- Windows, tabs, cursor position, scroll and zoom come back after closing the app, logging out or shutting down.
- A version history for every note (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>H</kbd>) that shows what changed since each version, line by line.
- If another program changes a file you have open, Inkling reloads it, or asks you first if you have unsaved changes.

</details>

<details>
<summary><b>Editing tools</b></summary>
<br>

- **Multiple cursors**: <kbd>Alt</kbd>+drag selects a column, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>↑</kbd>/<kbd>↓</kbd> adds cursors, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>L</kbd> selects every occurrence of a word.
- Find and replace with highlighting, whole words and regular expressions.
- Duplicate, delete, move and sort lines, remove repeated lines and change case.
- Insert the date and time with <kbd>F5</kbd>.
- A command palette (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>) and an outline of your headings.
- Tables: add or remove rows and columns and align each column from the right-click menu.
- Line numbers for plain text files.
- Spell checking with suggestions, with dictionaries for English, Spanish, Portuguese, French, German and Italian included.
- Print, export to PDF or HTML, and to Word, OpenDocument, EPUB and LaTeX when [Pandoc](https://pandoc.org) is installed.

</details>

<details>
<summary><b>Make it yours</b></summary>
<br>

- Eight themes (light, dark, paper, solarized, mint, nordic, sunset and midnight) that can follow your system and use any accent color.
- Text in a centered column or across the full width, with your choice of font, size and line spacing.
- Focus mode, full screen and always on top. **Focused writing**: dim everything but the current sentence or paragraph, and typewriter scrolling that keeps your line in the middle.
- Words written this session and reading time, next to the word count.
- Export your settings and take them to another computer.
- Zoom for each tab, and keyboard shortcuts you can change.
- Interface in English, Spanish, Portuguese, French, German and Italian.
- A quiet notice in the title bar when a new version is out (you can turn it off).

</details>

## Download

| System | Download | Notes |
|---|---|---|
| **Windows** | [Installer (.exe)](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Windows-Setup.exe) | Windows 10 or 11. If SmartScreen shows up, choose *More info → Run anyway*. The installer isn't signed with a paid certificate. |
| **Windows, portable** | [Zip](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Windows-portable.zip) | Nothing to install. Put an empty file named `portable` next to `inkling.exe` and your notes are saved in that same folder. |
| **Windows on ARM** | [Installer (.exe)](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Windows-ARM64-Setup.exe) | Snapdragon and other ARM64 PCs. |
| **Linux** | [AppImage](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Linux-x86_64.AppImage) | 64-bit PCs, practically any distribution. Make it executable (`chmod +x`) and open it; it updates itself. |
| **Linux, ARM64** | [AppImage](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Linux-aarch64.AppImage) | Raspberry Pi 4/5 and ARM laptops, with Ubuntu 24.04, Debian 13, Raspberry Pi OS (Debian 13) or newer. |
| **Debian, Ubuntu** | [.deb](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Debian-Ubuntu-amd64.deb) | Debian 13, Ubuntu 25.04 or newer. |
| **Fedora** | [.rpm](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Fedora-x86_64.rpm) | Fedora 44 or newer. |
| **Flatpak** | [Bundle](https://github.com/Amariless/Inkling-releases/releases/download/v1.3.0/Inkling-1.3.0-Linux-x86_64.flatpak) | `flatpak install --user Inkling-*.flatpak` (the KDE runtime comes from Flathub). |

Every file is listed with its SHA-256 in `SHA256SUMS.txt` on the release page. There's no macOS version yet. Older versions and release notes are on the [Releases](https://github.com/Amariless/Inkling-releases/releases) page.

## Source code

Inkling is free software under the [MIT license](LICENSE). The code is in [`source/`](source): C++20 and Qt 6 Widgets, no web view. Each release also has it as `Inkling-X.Y.Z-source.tar.gz`. How to build it for Linux and Windows is in [source/README.md](source/README.md) (in Spanish).

```bash
cmake -S source -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build && ./build/inkling
```

## Feedback

Found a bug, have an idea or just want to say something? Each button opens a short form.

<p>
  <a href="https://github.com/Amariless/Inkling-releases/issues/new?template=bug.yml"><img src="https://img.shields.io/badge/Report_a_bug-4f7cff?style=for-the-badge" alt="Report a bug"></a>
  <a href="https://github.com/Amariless/Inkling-releases/issues/new?template=idea.yml"><img src="https://img.shields.io/badge/Suggest_an_idea-4f7cff?style=for-the-badge" alt="Suggest an idea"></a>
  <a href="https://github.com/Amariless/Inkling-releases/issues/new?template=comment.yml"><img src="https://img.shields.io/badge/Leave_a_comment-4f7cff?style=for-the-badge" alt="Leave a comment"></a>
</p>

---

<sub>Downloads, the source code of each release and feedback live in this repository.</sub>
