#include "lumos/tools.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <vector>

#include "lumos/log.hpp"
#include "md/link_resolve.hpp"
#include "md/unicode.hpp"

namespace lumos {
namespace {

constexpr std::string_view kComp = "tools";

std::string num(std::uint64_t v) { return std::to_string(v); }

bool is_cjk_word_char(char32_t cp) noexcept {
  return (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF) ||
         (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0x20000 && cp <= 0x3FFFF);
}

bool is_word_bearing(NodeKind kind) noexcept {
  return kind == NodeKind::text || kind == NodeKind::code_content || kind == NodeKind::entity ||
         kind == NodeKind::escape || kind == NodeKind::math;
}

void close_word(bool& in_word, std::size_t& words) {
  if (in_word) {
    ++words;
    in_word = false;
  }
}

void scan_word_text(const std::string& bytes, bool& in_word, std::size_t& words) {
  std::size_t i = 0;
  while (i < bytes.size()) {
    const md::Decoded d = md::decode_utf8(bytes, i);
    const std::size_t len = d.len > 0 ? d.len : 1;
    if (md::is_unicode_whitespace(d.cp)) {
      close_word(in_word, words);
    } else if (is_cjk_word_char(d.cp)) {
      close_word(in_word, words);
      ++words;
    } else {
      in_word = true;
    }
    i += len;
  }
}

std::size_t count_characters(const TextSource& text) {
  const std::size_t size = text.size();
  std::size_t count = 0;
  std::size_t offset = 0;
  while (offset < size) {
    const std::string_view chunk = text.chunk_at(offset);
    if (chunk.empty()) break;
    const bool last_chunk = offset + chunk.size() >= size;
    std::size_t i = 0;
    while (i < chunk.size()) {
      const auto b0 = static_cast<unsigned char>(chunk[i]);
      std::size_t need = 1;
      if (b0 >= 0xC2 && b0 <= 0xDF) need = 2;
      else if (b0 >= 0xE0 && b0 <= 0xEF) need = 3;
      else if (b0 >= 0xF0 && b0 <= 0xF4) need = 4;
      if (!last_chunk && chunk.size() - i < need) {
        const std::size_t avail = size - (offset + i);
        const std::string joined = text.slice(offset + i, std::min(need, avail));
        const md::Decoded d = md::decode_utf8(joined, 0);
        ++count;
        i += d.len > 0 ? d.len : 1;
        continue;
      }
      const md::Decoded d = md::decode_utf8(chunk, i);
      ++count;
      i += d.len > 0 ? d.len : 1;
    }
    offset += chunk.size();
  }
  return count;
}

bool drive_letter_colon(std::string_view s) noexcept {
  return s.size() >= 2 && std::isalpha(static_cast<unsigned char>(s[0])) != 0 && s[1] == ':';
}

bool is_scheme_char(char c) noexcept {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '+' || c == '.' || c == '-';
}

LinkTarget make_target(md::UrlKind kind, std::string url, const Node& node) {
  LinkTarget target;
  target.kind = kind;
  target.form = url_form(url);
  target.url = std::move(url);
  target.start = node.start;
  target.end = node.end;
  return target;
}

}  

UrlForm url_form(std::string_view url) noexcept {
  if (url.empty() || url.front() == '#' || url.front() == '?') return UrlForm::other;
  std::size_t i = 0;
  while (i < url.size() && is_scheme_char(url[i])) ++i;
  const bool has_scheme = i < url.size() && url[i] == ':' && i >= 1 && std::isalpha(static_cast<unsigned char>(url[0])) != 0;
  if (has_scheme) {
    if (i == 1) return UrlForm::absolute_path;  
    if (i == 4 && std::tolower(static_cast<unsigned char>(url[0])) == 'f' &&
        std::tolower(static_cast<unsigned char>(url[1])) == 'i' &&
        std::tolower(static_cast<unsigned char>(url[2])) == 'l' &&
        std::tolower(static_cast<unsigned char>(url[3])) == 'e') {
      return UrlForm::file_url;
    }
    return UrlForm::scheme_url;
  }
  if (url.size() >= 2 && url[0] == '/' && url[1] == '/') return UrlForm::scheme_url;  
  if (url.front() == '/' || url.front() == '\\') return UrlForm::absolute_path;
  if (drive_letter_colon(url)) return UrlForm::absolute_path;
  return UrlForm::relative_path;
}

Properties properties(const Document& document, const PropertiesOptions& options) {
  const SyntaxTree& tree = document.tree();
  const TextSource& text = document.buffer();
  Properties result;
  result.bytes = document.size();
  result.lines = text.line_count();
  result.characters = count_characters(text);

  const std::unordered_map<std::string, md::RefDef> ref_defs = md::build_ref_defs(tree, text);

  bool in_word = false;
  std::vector<NodeId> open_blocks;  
  const auto node_count = static_cast<NodeId>(tree.size());
  for (NodeId id = 0; id < node_count; ++id) {
    const Node& node = tree.node(id);
    while (!open_blocks.empty() && id >= open_blocks.back()) {
      open_blocks.pop_back();
      close_word(in_word, result.words);
    }
    if (is_block(node.kind)) {
      open_blocks.push_back(node.subtree_end);
      close_word(in_word, result.words);
    } else if (node_class(node.kind) == NodeClass::marker && node.kind != NodeKind::emphasis_delimiter) {
      close_word(in_word, result.words);
    } else if (is_word_bearing(node.kind)) {
      scan_word_text(md::raw_inline_text(tree, text, id, node.start, node.end), in_word, result.words);
    }

    switch (node.kind) {
      case NodeKind::heading: ++result.headings; break;
      case NodeKind::paragraph: ++result.paragraphs; break;
      case NodeKind::code_block: ++result.code_blocks; break;
      case NodeKind::table: ++result.tables; break;
      case NodeKind::task_marker:
        if (node.checked) ++result.tasks_done; else ++result.tasks_open;
        break;
      default: break;
    }

    if (node.kind == NodeKind::link || node.kind == NodeKind::image) {
      if (node.kind == NodeKind::image) ++result.images; else ++result.links;
      const md::Resolved r = md::resolve_reference(tree, text, id, ref_defs);
      if (r.wrap) {
        result.targets.push_back(
            make_target(node.kind == NodeKind::image ? md::UrlKind::image : md::UrlKind::link, r.href, node));
        if (node.variant != link_variant_inline) {
          std::uint64_t expansion = 0;
          if (r.destination_node != no_node) expansion += tree.node(r.destination_node).size();
          if (r.title_node != no_node) expansion += tree.node(r.title_node).size();
          result.link_expansion += expansion;
        }
      }
    } else if (node.kind == NodeKind::autolink) {
      ++result.links;
      result.targets.push_back(make_target(md::UrlKind::link, md::autolink_url(tree, text, id), node));
    }
  }
  close_word(in_word, result.words);  

  if (result.link_expansion > options.link_expansion_limit) {
    Diagnostic d;
    d.severity = Severity::warning;
    d.code = DiagnosticCode::link_expansion_large;
    d.value = result.link_expansion;
    result.diagnostics.push_back(d);
  }

  log(LogLevel::debug, kComp, "properties",
      {{"bytes", num(result.bytes)}, {"words", num(result.words)}, {"targets", num(result.targets.size())}});
  return result;
}

std::optional<LinkTarget> link_at(const Document& document, std::size_t offset) {
  const SyntaxTree& tree = document.tree();
  const TextSource& text = document.buffer();
  std::unordered_map<std::string, md::RefDef> ref_defs;
  bool ref_defs_built = false;
  for (NodeId id = tree.node_at(offset); id != no_node; id = tree.node(id).parent) {
    const Node& node = tree.node(id);
    if (node.kind == NodeKind::autolink) return make_target(md::UrlKind::link, md::autolink_url(tree, text, id), node);
    if (node.kind != NodeKind::link && node.kind != NodeKind::image) continue;
    if (node.variant != link_variant_inline && !ref_defs_built) {
      ref_defs = md::build_ref_defs(tree, text);
      ref_defs_built = true;
    }
    const md::Resolved r = md::resolve_reference(tree, text, id, ref_defs);
    if (r.wrap) return make_target(node.kind == NodeKind::image ? md::UrlKind::image : md::UrlKind::link, r.href, node);
  }
  return std::nullopt;
}

namespace {

void append_punct_escaped(std::string_view s, std::string& out) {
  for (char c : s) {
    if (md::is_ascii_punctuation(c)) out += '\\';
    out += c;
  }
}

std::string definitions_text(const SyntaxTree& tree, const TextSource& text) {
  std::string out;
  for (const auto& [label, def] : md::build_ref_defs(tree, text)) {
    if (label.size() > 999) continue;  
    out += '[';
    out += label;
    out += "]: <";
    append_punct_escaped(md::link_href(tree, text, def.destination), out);
    out += '>';
    if (def.title != no_node) {
      out += " \"";
      append_punct_escaped(md::link_title_text(tree, text, def.title), out);
      out += '"';
    }
    out += '\n';
  }
  if (!out.empty()) out += '\n';
  return out;
}

std::string dedent(std::string_view s) {
  const auto lines = [&](auto&& fn) {
    for (std::size_t pos = 0; pos < s.size();) {
      const std::size_t nl = s.find('\n', pos);
      const std::size_t end = nl == std::string_view::npos ? s.size() : nl + 1;
      fn(s.substr(pos, end - pos));
      pos = end;
    }
  };
  const auto indent = [](std::string_view line) {
    std::size_t n = 0;
    while (n < line.size() && md::is_space_or_tab(line[n])) ++n;
    return n;
  };
  const auto blank = [](std::string_view line) {
    return line.find_first_not_of(" \t\r\n") == std::string_view::npos;
  };
  std::optional<std::string_view> common;
  lines([&](std::string_view line) {
    if (blank(line)) return;
    std::string_view ws = line.substr(0, indent(line));
    if (common) {
      const auto diff = std::mismatch(ws.begin(), ws.end(), common->begin(), common->end()).first;
      ws = ws.substr(0, static_cast<std::size_t>(diff - ws.begin()));
    }
    common = ws;
  });
  if (!common || common->empty()) return std::string(s);
  std::string out;
  out.reserve(s.size());
  lines([&](std::string_view line) { out += line.substr(std::min(indent(line), common->size())); });
  return out;
}

}  

std::optional<std::string> selection_html(const Document& document, Selection selection,
                                          const md::HtmlOptions& options) {
  const SyntaxTree& tree = document.tree();
  const TextSource& text = document.buffer();
  std::size_t start = std::min(selection.anchor, selection.cursor);
  const std::size_t end = std::min(std::max(selection.anchor, selection.cursor), document.size());
  const NodeId first = tree.first_child(tree.root());
  if (first != no_node && tree.node(first).kind == NodeKind::front_matter) start = std::max(start, tree.node(first).end);
  if (start >= end) return std::string();

  std::string scratch;
  NodeId code = tree.node_at(start);
  while (code != no_node && tree.node(code).kind != NodeKind::code_block) code = tree.node(code).parent;
  NodeId content = no_node, info = no_node;
  if (code != no_node) {
    for (NodeId c : tree.children(code)) {
      if (tree.node(c).kind == NodeKind::code_content) content = c;
      if (tree.node(c).kind == NodeKind::info_string) info = c;
    }
  }
  if (content != no_node && tree.node(content).start <= start && end <= tree.node(content).end) {
    std::string body(start == tree.node(content).start ? tree.node(content).virtual_spaces : 0, ' ');
    md::walk_inline_bytes(tree, text, content, start, end, [&](char c) { body += c; });
    std::size_t run = 0, longest = 0;  
    for (char c : body) {
      run = c == '~' ? run + 1 : 0;
      longest = std::max(longest, run);
    }
    const std::string fence(std::max<std::size_t>(3, longest + 1), '~');
    scratch = fence;
    if (info != no_node) scratch += md::slice(text, tree.node(info).start, tree.node(info).end);
    scratch += '\n';
    scratch += body;
    if (body.empty() || body.back() != '\n') scratch += '\n';
    scratch += fence;
    scratch += '\n';
  } else {
    const std::size_t line_start = text.line_start(text.line_of(start));
    const std::string before = md::slice(text, line_start, start);
    if (std::all_of(before.begin(), before.end(), md::is_space_or_tab)) start = line_start;
    scratch = definitions_text(tree, text);
    scratch += dedent(md::slice(text, start, end));
  }

  Dialect dialect = document.dialect();
  dialect.front_matter = false;  
  const Document doc(std::move(scratch), dialect);
  std::string out;
  if (!md::render_html(doc.tree(), doc.buffer(), options, out)) {
    log(LogLevel::debug, kComp, "selection_html_over_cap", {{"bytes", num(end - start)}});
    return std::nullopt;
  }
  return out;
}

}  
