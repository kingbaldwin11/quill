# Quill

A text editor for [Omarchy](https://omarchy.org). It opens plain text,
Markdown, HTML, Word (`.docx`), and OpenDocument (`.odt`) files, converts
between them, exports PDF, and follows your Omarchy theme as you switch it.

![Quill editing Markdown with the preview open](docs/screenshot.png)

## Install on Omarchy

Run these in a terminal:

```sh
git clone https://github.com/kingbaldwin11/quill.git
cd quill
bin/install
```

This builds Quill from source and installs it as an Arch package, so it shows up
in the app launcher. It asks for your password to install the package.

To update, run this from the `quill` folder:

```sh
git pull
bin/install
```

To uninstall:

```sh
sudo pacman -R quill
```

## What it does

- **Every text file.** `.txt`, `.md`, `.html`, `.docx`, `.odt`, plus source code,
  config, and logs, which open as plain text with syntax colors. Quill keeps
  each file's encoding (UTF-8, UTF-16, Latin-1), byte-order mark, and line
  endings when it saves.
- **Two ways to edit.** Markdown, HTML, and plain text are edited as source,
  with highlighting and an optional live preview (Ctrl+Shift+M). Word and
  OpenDocument files are edited as rich text: bold you see, not `**` you type.
  The same formatting commands work in both, writing markup in source and real
  formatting in rich text.
- **Conversion.** *Save As* into another format converts the document (Markdown
  saved as `.docx` keeps editing as rich text). *Export As* writes a copy and
  leaves the document alone. *Format → Convert Document To* switches in place.
  Headings, emphasis, lists, links, quotes, code blocks, and tables carry over;
  Quill asks before a save would drop formatting, as saving rich text as plain
  text does.
- **Menus you'd expect.** File (new, open, recent, save, save as, save all,
  export, reload), Edit (undo, cut/copy/paste, paste as plain text, find and
  replace with regular expressions, go to line, line tools, change case,
  date), Format (bold, italic, underline, strikethrough, code, headings,
  lists, quotes, indent, alignment, fonts, sizes, colors, highlight, links,
  tables, horizontal rules), View (toolbar, status bar, line numbers, word
  wrap, preview, zoom, tab width, focus mode, full screen), and Help.
- **Omarchy throughout.** The whole palette (paper, ink, selection, syntax
  colors), light and dark themes, and Hyprland's corner rounding follow the
  current theme live. Dialogs go through the desktop portal. Every string is
  ready for Omarchy's languages.
- **Careful with files.** Saves are atomic (written beside the file, then
  renamed). Quill never writes over the original on export or conversion,
  notices when a file changes on disk (reloading it if you haven't touched
  it), and asks before closing or quitting with unsaved work.

## Keyboard

| Key | Action |
| --- | --- |
| Ctrl+N / Ctrl+Shift+N | New document / new rich text document |
| Ctrl+O | Open |
| Ctrl+S / Ctrl+Shift+S | Save / save as (and convert) |
| Ctrl+Alt+S | Save all |
| Ctrl+E | Export a copy (PDF by default) |
| Ctrl+W | Close tab |
| Ctrl+Tab / Ctrl+Shift+Tab, Alt+1…9 | Switch tabs |
| Ctrl+Q | Quit (asks about unsaved changes) |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| Ctrl+Shift+V | Paste as plain text |
| Ctrl+F / Ctrl+H | Find / replace |
| F3 / Shift+F3 | Next / previous match |
| Ctrl+G | Go to line |
| Ctrl+Shift+D / Ctrl+Shift+K | Duplicate / delete line |
| Alt+↑ / Alt+↓ | Move line |
| Ctrl+J | Join lines |
| F5 | Insert date and time |
| Ctrl+B / Ctrl+I / Ctrl+U | Bold / italic / underline |
| Ctrl+Shift+X | Strikethrough |
| Ctrl+\` | Code |
| Ctrl+Alt+0…6 | Body text, heading 1–6 |
| Ctrl+Shift+8 / 7 / 9 | Bulleted list / numbered list / quote |
| Ctrl+] / Ctrl+[ | Indent / outdent |
| Ctrl+Shift+L / E / R / J | Align left / center / right / justify |
| Ctrl+T | Font |
| Ctrl+Shift+> / < | Bigger / smaller text |
| Ctrl+K | Insert link |
| Ctrl+\\ | Clear formatting |
| Ctrl+Shift+M | Preview |
| Alt+Z | Word wrap |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom in / out / reset |
| Ctrl+Shift+F | Focus mode (Esc leaves) |
| F11 | Full screen |
| F1 or Ctrl+/ | All shortcuts |

## Command line

The commands need no display, take `--json`, and exit 0 or 1 with errors on
stderr, so scripts and coding agents can use them.

```sh
quill notes.md report.docx        # open files in the editor
quill convert notes.md notes.docx # convert; the extension picks the format
quill convert page.html page.pdf
quill convert report.docx report.md --json
quill info report.docx            # format, encoding, lines, words
quill formats                     # what reads and writes
quill skill install               # teach your coding agents to use Quill
```

## Build

Quill is C++ and Qt Quick, built with qmake, like Omarchy's own apps. On
Omarchy everything it needs is already installed; elsewhere, install
`base-devel qt6-base qt6-declarative qt6-svg qt6-wayland`.

```sh
bin/build     # build/quill
bin/test      # unit tests, offscreen
bin/install   # build the package and install it, so Quill is in the launcher
```

## License

MIT. The theme, translator, and portal file picker follow Omacut and Hype by
David Heinemeier Hansson, also MIT.
