#include "transcript.h"
#include "rendering/highlight/codeformat_p.h"
#include <QUrl>

#ifdef RELAY_HAS_CMARK
#include <cmark-gfm-core-extensions.h>
#include <cmark-gfm.h>
#include <memory>
#include <mutex>
#else
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#endif

namespace {
QString webLink(const QString &value) {
    const QUrl url(value, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "http" && url.scheme() != "https"))
        return {};
    return url.toString(QUrl::FullyEncoded);
}

// Avoid Qt's additional point-size adjustment for native heading tags.
int headingSize(int level) {
    return 19 - qBound(1, level, 3);
}

#ifdef RELAY_HAS_CMARK
constexpr auto style = R"(<html><head><style>
body { font-family:'Inter'; font-size:15px; color:#1c1c20; }
p { margin:0 0 14px 0; line-height:140%; }
ul, ol { margin:0 0 10px 0; }
li { margin:0 0 4px 0; line-height:140%; }
blockquote { margin:0 0 10px 16px; color:#63636e; }
pre, code { font-family:'JetBrains Mono'; font-size:13px; background-color:#f4f4f5; white-space:pre-wrap; }
pre { margin:8px 0 14px 0; line-height:140%; }
a { color:#3b61b8; }
table { border-collapse:collapse; border-color:#dadde3; margin:8px 0; }
th { background-color:#f4f4f5; }
</style></head><body>)";

QString codeBlock(cmark_node *node) {
    QString code = QString::fromUtf8(cmark_node_get_literal(node));
    if (code.endsWith(u'\n'))
        code.chop(1);
    const auto info = QString::fromUtf8(cmark_node_get_fence_info(node));
    const auto hint = info.section(' ', 0, 0).section('\t', 0, 0);
    return "<pre>" + CodeFormat::html(code, hint) + "</pre>";
}

QString extension(cmark_node *node, bool enter) {
    const QByteArrayView type(cmark_node_get_type_string(node));
    if (type == "strikethrough")
        return enter ? "<s>" : "</s>";
    if (type == "table")
        return enter ? "<table border=\"1\" cellspacing=\"0\" cellpadding=\"6\">" : "</table>";
    if (type == "table_row" || type == "table_header")
        return enter ? "<tr>" : "</tr>";
    if (type == "table_cell") {
        if (cmark_gfm_extensions_get_table_row_is_header(cmark_node_parent(node)))
            return enter ? "<th>" : "</th>";
        return enter ? "<td>" : "</td>";
    }
    return {};
}

// Only emit our own subset of Qt rich text. Raw HTML becomes literal text,
// and images contribute their alt text through the normal child traversal.
QString render(cmark_node *node, bool enter) {
    switch (cmark_node_get_type(node)) {
    case CMARK_NODE_DOCUMENT: return enter ? style : "</body></html>";
    case CMARK_NODE_TEXT:
    case CMARK_NODE_HTML_INLINE:
    case CMARK_NODE_HTML_BLOCK:
        return QString::fromUtf8(cmark_node_get_literal(node)).toHtmlEscaped();
    case CMARK_NODE_PARAGRAPH: {
        auto parent = cmark_node_parent(node);
        if (cmark_node_get_type(parent) == CMARK_NODE_ITEM && cmark_node_get_list_tight(cmark_node_parent(parent)))
            return {};
        return enter ? "<p>" : "</p>";
    }
    case CMARK_NODE_HEADING: {
        const int size = headingSize(cmark_node_get_heading_level(node));
        return enter ? QString("<p style=\"font-size:%1px;font-weight:600;margin:8px 0;\">").arg(size) : "</p>";
    }
    case CMARK_NODE_BLOCK_QUOTE: return enter ? "<blockquote>" : "</blockquote>";
    case CMARK_NODE_EMPH: return enter ? "<i>" : "</i>";
    case CMARK_NODE_STRONG: return enter ? "<b>" : "</b>";
    case CMARK_NODE_THEMATIC_BREAK: return "<hr>";
    case CMARK_NODE_SOFTBREAK: return " ";
    case CMARK_NODE_LINEBREAK: return "<br>";
    case CMARK_NODE_CODE_BLOCK: return codeBlock(node);
    case CMARK_NODE_CODE:
        return "<code>" + QString::fromUtf8(cmark_node_get_literal(node)).toHtmlEscaped() + "</code>";
    case CMARK_NODE_LIST:
        if (cmark_node_get_list_type(node) == CMARK_ORDERED_LIST)
            return enter ? QString("<ol start=\"%1\">").arg(cmark_node_get_list_start(node)) : "</ol>";
        return enter ? "<ul>" : "</ul>";
    case CMARK_NODE_ITEM:
        if (!enter)
            return "</li>";
        if (QByteArrayView(cmark_node_get_type_string(node)) == "tasklist")
            return cmark_gfm_extensions_get_tasklist_item_checked(node)
                ? "<li class=\"checked\">" : "<li class=\"unchecked\">";
        return "<li>";
    case CMARK_NODE_LINK: {
        const auto href = webLink(QString::fromUtf8(cmark_node_get_url(node)));
        if (href.isEmpty())
            return {};
        return enter ? "<a href=\"" + href.toHtmlEscaped() + "\">" : "</a>";
    }
    default: return extension(node, enter);
    }
}

template<typename T>
auto owned(T *object, void (*release)(T *)) {
    return std::unique_ptr<T, decltype(release)>(object, release);
}

QString renderMarkdown(const QString &text) {
    static std::once_flag registration;
    std::call_once(registration, cmark_gfm_core_extensions_ensure_registered);
    auto parser = owned(cmark_parser_new(CMARK_OPT_DEFAULT), cmark_parser_free);
    for (const auto name : {"table", "tasklist", "strikethrough", "autolink"}) {
        if (auto extension = cmark_find_syntax_extension(name))
            cmark_parser_attach_syntax_extension(parser.get(), extension);
    }
    const QByteArray utf8 = text.toUtf8();
    cmark_parser_feed(parser.get(), utf8.constData(), utf8.size());
    auto document = owned(cmark_parser_finish(parser.get()), cmark_node_free);
    auto iter = owned(cmark_iter_new(document.get()), cmark_iter_free);
    QString html;
    html.reserve(text.size() + 1024);
    cmark_event_type event;
    while ((event = cmark_iter_next(iter.get())) != CMARK_EVENT_DONE)
        html += render(cmark_iter_get_node(iter.get()), event == CMARK_EVENT_ENTER);
    return html;
}

#else
// Qt's importer can represent local images even with MarkdownNoHTML set.
// Prevent resource access during import as well as in the resulting markup.
class OfflineDocument final : public QTextDocument {
    QVariant loadResource(int, const QUrl &) override { return QByteArray(); }
};

void formatBlock(QTextBlock block) {
    auto style = block.blockFormat();
    const auto heading = style.headingLevel();
    const bool code = style.nonBreakableLines();
    style.setLineHeight(140, QTextBlockFormat::ProportionalHeight);
    style.setBottomMargin(block.textList() ? 4 : 14);
    if (style.intProperty(QTextFormat::BlockQuoteLevel)) {
        style.setLeftMargin(16);
        style.setRightMargin(0);
    }
    if (heading) {
        style.clearProperty(QTextFormat::HeadingLevel);
        style.setTopMargin(8);
        style.setBottomMargin(8);
    }
    if (code) {
        style.setBackground(QColor("#f4f4f5"));
        style.setNonBreakableLines(false);
        if (block.next().isValid() && block.next().blockFormat().nonBreakableLines())
            style.setBottomMargin(0);
    }
    QTextCursor cursor(block);
    cursor.setBlockFormat(style);
    if (code) {
        const auto html = CodeFormat::html(block.text(), style.stringProperty(QTextFormat::BlockCodeLanguage));
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        cursor.insertHtml("<span style=\"font-family:'JetBrains Mono';font-size:13px;white-space:pre-wrap;\">"
                          + html + "</span>");
        return;
    }

    // Reverse order keeps every earlier range valid when replacing images.
    QList<QTextFragment> fragments;
    for (auto it = block.begin(); !it.atEnd(); ++it)
        fragments.append(it.fragment());
    for (auto it = fragments.crbegin(); it != fragments.crend(); ++it) {
        const auto &part = *it;
        auto format = part.charFormat();
        if (!format.isImageFormat() && !format.isAnchor() && !format.fontFixedPitch() && !heading)
            continue;
        cursor.setPosition(part.position());
        cursor.setPosition(part.position() + part.length(), QTextCursor::KeepAnchor);
        if (format.isImageFormat()) {
            cursor.insertText(format.stringProperty(QTextFormat::ImageAltText), QTextCharFormat());
            continue;
        }
        if (format.isAnchor()) {
            const auto href = webLink(format.anchorHref());
            format.setAnchorHref(href);
            format.setAnchor(!href.isEmpty());
            if (href.isEmpty())
                format.clearForeground();
            else
                format.setForeground(QColor("#3b61b8"));
        }
        if (format.fontFixedPitch()) {
            format.setFontFamilies({"JetBrains Mono"});
            format.setProperty(QTextFormat::FontPixelSize, 13);
            format.setBackground(QColor("#f4f4f5"));
        } else if (heading) {
            format.clearProperty(QTextFormat::FontSizeAdjustment);
            format.setProperty(QTextFormat::FontPixelSize, headingSize(heading));
            format.setFontWeight(QFont::DemiBold);
        }
        cursor.setCharFormat(format);
    }
}

QString renderMarkdown(const QString &text) {
    OfflineDocument document;
    document.setUndoRedoEnabled(false);
    QFont body("Inter");
    body.setPixelSize(15);
    document.setDefaultFont(body);
    document.setMarkdown(text, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub)
                                  | QTextDocument::MarkdownNoHTML);
    for (auto block = document.begin(); block.isValid(); block = block.next())
        formatBlock(block);
    return document.toHtml();
}
#endif
}

QString Transcript::markdown(const QString &text) {
    return text.isEmpty() ? QString() : renderMarkdown(text);
}
