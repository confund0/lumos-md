# lumos

A Markdown editor library in C++20, with a Qt 6 editor widget.

lumos keeps the Markdown source as the only truth: every edit is a text
edit, and the syntax tree follows it. The parser is incremental: after an
edit it parses only the changed blocks again, and the result is the same
tree as a full parse.

## Features

- Own CommonMark 0.31.2 and GitHub Flavored Markdown parser. All 703
  examples of the CommonMark spec, the GFM spec extensions and the GFM
  extension tests pass. The HTML output is byte-equal to cmark and
  cmark-gfm.
- Edit commands as pure functions (document and selection in, edits
  out): lists and quotes on Enter, list indent and outdent, bold, italic,
  strikethrough and code toggles, links, headings, block quotes, code
  blocks, GFM tables with Word-like Tab and Enter keys, automatic
  renumbering of ordered lists.
- Find and replace: literal or regex, Unicode case folding, whole words,
  replace all as one undo step.
- Document tools: counts, link targets, diagnostics.
- HTML renderer with host hooks for URLs and nodes, an output cap and
  source offset anchors.
- Qt 6 widget `SourceEditor`: source mode with syntax highlighting, own
  text layout, IME, bidi text, drag and drop, find marks, line numbers,
  a centred text column, pictures below their Markdown images, Ctrl+click
  on links.
- No toolkit types in the core library. Strings are UTF-8, positions are
  byte offsets.
- The core logs to a sink that the host sets, one `key=value` line per
  event. Log lines never contain document text.

## Build

See [docs/BUILD.md](docs/BUILD.md). In short:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

The editor app is `build/app/lumos-md [file.md]`. It opens files in
tabs of one window: a second start opens its files there. A few seconds
after an edit, the unsaved text goes to a draft file; after a crash, the
next start offers to recover it. A file that changes on disk loads
again as one undo step; a tab with unsaved changes asks first. Edit ->
Paste from HTML (Ctrl+Alt+V) pastes a copy from a web page as Markdown;
Copy puts the selection as text and as HTML.
View -> Show Preview shows the current tab as HTML next to the editor;
View -> Theme picks the colours. AI agents can read the open files, with
unsaved changes, and show a file or a line in it to the user, through MCP
(Tools -> Enable MCP Server; off by default): add the command `lumos-md --mcp` as a stdio MCP server in the
agent's settings. Agents get only the files in the folders that the user
adds in Tools -> MCP Allowed Folders; with no folder they get no file. An agent's change to an open file shows as a change
on disk, so the user accepts it or picks parts of it. lumos-md logs to
`~/.local/state/lumos-md/lumos-md.log`. For debug lines, add
`debug=true` under `[log]` in `~/.config/lumos-md/lumos-md.ini`.

## Use

See [docs/API.md](docs/API.md). The public headers in `include/lumos/`
and `qt/include/lumos/qt/` describe every function.

## License

GNU Affero General Public License v3.0 (AGPL-3.0-only); see
[LICENSE](LICENSE). Third-party data: [THIRD_PARTY.md](THIRD_PARTY.md).

A commercial license for use in closed-source products is available.
Open an issue titled "Commercial license" and you will get a private
contact.
