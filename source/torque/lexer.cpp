#include "torque/lexer.h"

#include <array>
#include <cctype>
#include <string_view>

namespace beamng::torque {

namespace {

constexpr std::array<std::string_view, 25> kLongSymbols{
    "-->", "!$=", "<<=", ">>=", "$=", "==", "!=", "<=", ">=", "&&", "||", "++", "--",
    "+=",  "-=",  "*=",  "/=", "%=", "&=", "|=", "^=", "<<", ">>", "::", "->"};

bool startsName(char c)
{
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool continuesName(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

class Lexer {
public:
    explicit Lexer(const std::string& source) : source_(source) {}

    std::vector<Token> run()
    {
        while (skipBlanks())
            readToken();
        add(Token::Kind::End, {});
        return std::move(tokens_);
    }

private:
    char peek(std::size_t ahead = 0) const { return at_ + ahead < source_.size() ? source_[at_ + ahead] : '\0'; }
    void add(Token::Kind kind, std::string text) { tokens_.push_back({kind, std::move(text), line_}); }

    bool skipBlanks()
    {
        while (at_ < source_.size()) {
            if (peek() == '\n')
                ++line_;
            if (std::isspace(static_cast<unsigned char>(peek())) || static_cast<unsigned char>(peek()) >= 0x80) {
                ++at_;
            } else if (peek() == '/' && peek(1) == '/') {
                while (at_ < source_.size() && peek() != '\n')
                    ++at_;
            } else if (peek() == '/' && peek(1) == '*') {
                at_ += 2;
                while (at_ < source_.size() && !(peek() == '*' && peek(1) == '/')) {
                    if (peek() == '\n')
                        ++line_;
                    ++at_;
                }
                at_ += 2;
            } else {
                return true;
            }
        }
        return false;
    }

    std::string readName()
    {
        const std::size_t start = at_;
        while (continuesName(peek()) || (peek() == ':' && peek(1) == ':' && startsName(peek(2))))
            at_ += peek() == ':' ? 2 : 1;
        return source_.substr(start, at_ - start);
    }

    void readToken()
    {
        const char c = peek();
        if ((c == '%' || c == '$') && startsName(peek(1))) {
            ++at_;
            add(Token::Kind::Variable, c + readName());
        } else if (startsName(c)) {
            add(Token::Kind::Word, readName());
        } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && std::isdigit(static_cast<unsigned char>(peek(1))))) {
            readNumber();
        } else if (c == '"' || c == '\'') {
            readText(c);
        } else {
            readSymbol();
        }
    }

    void readNumber()
    {
        const std::size_t start = at_;
        if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
            at_ += 2;
            while (std::isxdigit(static_cast<unsigned char>(peek())))
                ++at_;
            add(Token::Kind::Number, std::to_string(std::stoul(source_.substr(start, at_ - start), nullptr, 16)));
            return;
        }
        while (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '.'
               || ((peek() == 'e' || peek() == 'E') && (std::isdigit(static_cast<unsigned char>(peek(1))) || peek(1) == '-'))
               || (peek() == '-' && (source_[at_ - 1] == 'e' || source_[at_ - 1] == 'E')))
            ++at_;
        add(Token::Kind::Number, source_.substr(start, at_ - start));
    }

    void readText(char quote)
    {
        std::string text;
        ++at_;
        while (at_ < source_.size() && peek() != quote) {
            if (peek() != '\\') {
                text += source_[at_++];
                continue;
            }
            const char escaped = peek(1);
            at_ += 2;
            switch (escaped) {
            case 'n': text += '\n'; break;
            case 'r': text += '\r'; break;
            case 't': text += '\t'; break;
            case 'c': ++at_; break;
            default: text += escaped; break;
            }
        }
        ++at_;
        add(Token::Kind::Text, std::move(text));
    }

    void readSymbol()
    {
        const std::string_view rest(source_.data() + at_, source_.size() - at_);
        for (const std::string_view symbol : kLongSymbols) {
            if (rest.substr(0, symbol.size()) == symbol) {
                at_ += symbol.size();
                add(Token::Kind::Symbol, std::string(symbol));
                return;
            }
        }
        add(Token::Kind::Symbol, std::string(1, source_[at_++]));
    }

    const std::string& source_;
    std::size_t at_ = 0;
    int line_ = 1;
    std::vector<Token> tokens_;
};

}

std::vector<Token> tokenize(const std::string& source)
{
    return Lexer(source).run();
}

}
