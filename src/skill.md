---
name: quill
description: |
  Convert and inspect documents with Quill, the Omarchy text editor: plain text,
  Markdown, HTML, Word (.docx), OpenDocument (.odt), and PDF export. Use when
  asked to convert a document between these formats, to make a .docx or .odt or
  PDF from Markdown or text, or to open a file in the editor for the person.
---

# Quill

Quill is a text editor with a command line that needs no display.

## Commands

- `quill convert <input> <output>` converts a document. The output's extension
  picks the format (`.txt .md .html .docx .odt .pdf`); `--to <format>` says it
  when the extension doesn't. Quill refuses to overwrite an existing output
  unless you pass `--force`, and never writes over the input.
- `quill formats` lists what Quill reads and writes.
- `quill info <file>` reports format, encoding, line endings, lines, words, and
  headings, plus warnings (images an office file had that Quill can't keep).
- `quill <file...>` opens files in the editor for the person. It needs their
  desktop, so don't wait on it.

Every command takes `--json`, exits 0 on success and 1 on failure, and writes
errors to stderr.

## What converts how

- Markdown and HTML are rendered: headings, lists, emphasis, links, code, and
  tables carry over to .docx, .odt, and PDF.
- Converting to plain text keeps the words and list markers, not formatting.
- Converting rich formats to Markdown keeps structure but drops fonts, colors,
  and alignment, which Markdown can't hold.
- Images inside .docx and .odt files are not imported; `info` and `convert`
  warn when a file had them.

## Working with the person

Write source files (.md, .txt, .html) with your normal editing tools. If the
person has the file open in Quill, Quill reloads it on its own when they
haven't changed it there, and otherwise shows that it changed on disk.
