#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace beamng {

struct XmlNode {
    std::string_view name;
    std::string_view text;
    std::vector<std::pair<std::string_view, std::string_view>> attributes;
    std::vector<XmlNode> children;

    std::string_view attribute(std::string_view key) const;
    const XmlNode* child(std::string_view childName) const;
    const XmlNode* path(std::initializer_list<std::string_view> names) const;
};

class XmlDocument {
public:
    explicit XmlDocument(std::string content);

    const XmlNode& root() const { return root_; }

private:
    void parseChildren(XmlNode& parent);
    void skipSpace();

    std::string content_;
    std::size_t position_ = 0;
    XmlNode root_;
};

}
