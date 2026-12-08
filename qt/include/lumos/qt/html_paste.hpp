#pragma once

#include <optional>
#include <string_view>

#include <QString>

#include "lumos/commands.hpp"
#include "lumos/document.hpp"

namespace lumos::qt {

struct HtmlPasteOptions {
  bool keep_images = true;
};

std::optional<CommandResult> paste_html(const Document& doc, Selection sel, const QString& html,
                                        std::string_view newline, const HtmlPasteOptions& options = {});

}  
