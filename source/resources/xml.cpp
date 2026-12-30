#include "resources/xml.h"

#include <cctype>
#include <utility>

namespace beamng {

namespace {

bool isSpace(char c)
{
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

}

std::string_view XmlNode::attribute(std::string_view key) const
{
    for (const auto& [name, value] : attributes) {
        if (name == key)
            return value;
    }
    return {};
}

const XmlNode* XmlNode::child(std::string_view childName) const
{
    for (const XmlNode& node : children) {
        if (node.name == childName)
            return &node;
    }
    return nullptr;
}

const XmlNode* XmlNode::path(std::initializer_list<std::string_view> names) const
{
    const XmlNode* node = this;
    for (std::string_view next : names) {
        node = node->child(next);
        if (!node)
            return nullptr;
    }
    return node;
}

XmlDocument::XmlDocument(std::string content)
    : content_(std::move(content))
{
    parseChildren(root_);
}

void XmlDocument::skipSpace()
{
    while (position_ < content_.size() && isSpace(content_[position_]))
        ++position_;
}

void XmlDocument::parseChildren(XmlNode& parent)
{
    const std::string_view source = content_;
    const std::size_t textStart = position_;
    while (position_ < source.size()) {
        const std::size_t open = source.find('<', position_);
        if (open == std::string_view::npos) {
            position_ = source.size();
            return;
        }
        if (parent.children.empty())
            parent.text = source.substr(textStart, open - textStart);
        position_ = open + 1;
        if (source.compare(position_, 3, "!--") == 0) {
            const std::size_t end = source.find("-->", position_);
            position_ = end == std::string_view::npos ? source.size() : end + 3;
            continue;
        }
        if (source[position_] == '?' || source[position_] == '!') {
            const std::size_t end = source.find('>', position_);
            position_ = end == std::string_view::npos ? source.size() : end + 1;
            continue;
        }
        if (source[position_] == '/') {
            const std::size_t end = source.find('>', position_);
            position_ = end == std::string_view::npos ? source.size() : end + 1;
            return;
        }

        XmlNode node;
        const std::size_t nameStart = position_;
        while (position_ < source.size() && !isSpace(source[position_]) && source[position_] != '>' && source[position_] != '/')
            ++position_;
        node.name = source.substr(nameStart, position_ - nameStart);
        for (;;) {
            skipSpace();
            if (position_ >= source.size() || source[position_] == '>' || source[position_] == '/')
                break;
            const std::size_t equals = source.find('=', position_);
            if (equals == std::string_view::npos || equals + 1 >= source.size())
                return;
            const std::string_view key = source.substr(position_, equals - position_);
            position_ = equals + 1;
            skipSpace();
            const char quote = source[position_++];
            const std::size_t end = source.find(quote, position_);
            if (end == std::string_view::npos)
                return;
            node.attributes.emplace_back(key, source.substr(position_, end - position_));
            position_ = end + 1;
        }
        const bool selfClosing = position_ < source.size() && source[position_] == '/';
        position_ += selfClosing ? 2 : 1;
        if (!selfClosing)
            parseChildren(node);
        parent.children.push_back(std::move(node));
    }
}

}
