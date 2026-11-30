# Quill devlog

Newest session first.

## 2026-11-30: First version

Built Quill from nothing: a Qt Quick text editor for Omarchy, made the way
Omarchy's own apps are (qmake, flat `src/`, Material style, portal dialogs,
`Theme` and `Translator` from the omarchy-app templates).

**Done**
- Format layer (`formats.cpp`): txt/md/html/docx/odt read and write, PDF
  export, text encoding and line-ending detection, atomic saves via
  `QSaveFile`.
- Own `.docx` reader/writer (`docx.cpp`) and `.odt` reader/writer (`odt.cpp`)
  over a small zlib zip (`ziparchive.cpp`). Both readers parse into
  `richmodel` and share one builder.
- Own Markdown and HTML writers (`markdownwriter.cpp`, `htmlwriter.cpp`).
- `Document`: one tab's content and every edit command. Four kinds: Plain,
  Markdown, Html (edited as source) and Rich (edited as formatted text).
- `Backend`: document model, open/save dialog flow, recent files, settings
  (QSettings at `~/.config/quill/quill.conf`).
- QML UI: menus, toolbar, tabs, find/replace bar, status bar, live preview,
  line-number gutter (`linenumbers.cpp`, painted from the text layout),
  dialogs, shortcut overlay.
- CLI: `convert`, `formats`, `info`, `skill [install]`.
- 28 unit tests (`bin/test`).

**Decisions**
- Office files are kept as a `QTextDocument` after loading, not as HTML:
  a trip through Qt's HTML lost quotes and code blocks.
- Wrote our own ODT writer: Qt's `QTextDocumentWriter("ODF")` drops heading
  levels and puts a stray cell in Markdown-imported tables.
- Wrote our own Markdown writer: Qt's `toMarkdown()` left code fences open
  across tables.
- Save As into a different kind converts the tab (it now *is* that file);
  Export writes a copy and changes nothing. Converting in place clears the
  path, so the next Save asks where, and the original stays untouched.
- Links get the theme's color through the application palette, since
  TextEdit has no link color of its own; Markdown import's baked-in link
  color is stripped.
- `bottomPadding` on the editor must not depend on the viewport height:
  TextEdit stops drawing lines below the old viewport when it changes.
- The selection request from find doesn't take focus, or typing in the
  find field lands in the document.

**Testing notes**
- `quill --screenshot out.png file.md` (hidden option) saves the window
  offscreen with `QT_QPA_PLATFORM=offscreen`.
- A scripted harness (keys, clicks, eval, screenshots) was used in the
  session scratchpad; worth checking in under `tests/` if UI work continues.

**Next**
- Translations: only English ships (`src/i18n/en.json` has plural forms).
  Strings are all `qsTr`, so adding `src/i18n/<code>.json` files is all it takes.
- Images in docx/odt are reported but not imported.
- Spell checking, session restore, and printing (PDF export covers it today).
