#include "torque/lexer.h"
#include "torque/sim_object.h"
#include "torque/syntax.h"

#include <initializer_list>
#include <string_view>
#include <utility>

namespace beamng::torque {

namespace {

using Kind = Node::Kind;

class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    NodePointer program()
    {
        const NodePointer block = make(Kind::Block);
        while (peek().kind != Token::Kind::End)
            block->children.push_back(statement());
        return block;
    }

private:
    const Token& peek(std::size_t ahead = 0) const { return tokens_[std::min(at_ + ahead, tokens_.size() - 1)]; }
    const Token& next() { return tokens_[std::min(at_++, tokens_.size() - 1)]; }
    bool isSymbol(std::string_view text) const { return peek().kind == Token::Kind::Symbol && peek().text == text; }
    bool isWord(std::string_view text) const { return peek().kind == Token::Kind::Word && sameText(peek().text, std::string(text)); }

    bool acceptSymbol(std::string_view text)
    {
        if (!isSymbol(text))
            return false;
        ++at_;
        return true;
    }

    bool acceptWord(std::string_view text)
    {
        if (!isWord(text))
            return false;
        ++at_;
        return true;
    }

    void expect(std::string_view text)
    {
        if (!acceptSymbol(text))
            throw SyntaxError("line " + std::to_string(peek().line) + ": expected '" + std::string(text) + "' before '" + peek().text + "'");
    }

    NodePointer make(Kind kind, std::string text = {}, std::vector<NodePointer> children = {}) const
    {
        auto node = std::make_shared<Node>();
        node->kind = kind;
        node->text = std::move(text);
        node->children = std::move(children);
        node->line = peek().line;
        return node;
    }

    NodePointer block()
    {
        if (!acceptSymbol("{"))
            return statement();
        const NodePointer result = make(Kind::Block);
        while (!acceptSymbol("}")) {
            if (peek().kind == Token::Kind::End)
                throw SyntaxError("unexpected end of file");
            result->children.push_back(statement());
        }
        return result;
    }

    NodePointer statement()
    {
        if (acceptSymbol(";"))
            return make(Kind::Block);
        if (isSymbol("{"))
            return block();
        if (acceptWord("package")) {
            next();
            const NodePointer body = block();
            acceptSymbol(";");
            return body;
        }
        if (acceptWord("function"))
            return function();
        if (acceptWord("if"))
            return conditionalStatement();
        if (acceptWord("while")) {
            expect("(");
            const NodePointer condition = expression();
            expect(")");
            return make(Kind::Loop, {}, {nullptr, condition, nullptr, block()});
        }
        if (acceptWord("for"))
            return forStatement();
        if (acceptWord("foreach"))
            return eachStatement();
        if (isSymbol("$=") || isWord("switch"))
            return switchStatement();
        if (acceptWord("return")) {
            const NodePointer result = make(Kind::Return);
            if (!isSymbol(";"))
                result->children.push_back(expression());
            expect(";");
            return result;
        }
        if (acceptWord("break")) {
            expect(";");
            return make(Kind::Break);
        }
        if (acceptWord("continue")) {
            expect(";");
            return make(Kind::Continue);
        }
        const NodePointer result = expression();
        expect(";");
        return result;
    }

    NodePointer function()
    {
        const NodePointer result = make(Kind::Function, next().text);
        expect("(");
        while (!acceptSymbol(")")) {
            result->parameters.push_back(next().text);
            acceptSymbol(",");
        }
        result->children.push_back(block());
        return result;
    }

    NodePointer conditionalStatement()
    {
        expect("(");
        const NodePointer condition = expression();
        expect(")");
        const NodePointer result = make(Kind::If, {}, {condition, block()});
        if (acceptWord("else"))
            result->children.push_back(block());
        return result;
    }

    NodePointer forStatement()
    {
        expect("(");
        const NodePointer first = isSymbol(";") ? nullptr : expression();
        expect(";");
        const NodePointer condition = isSymbol(";") ? nullptr : expression();
        expect(";");
        const NodePointer step = isSymbol(")") ? nullptr : expression();
        expect(")");
        return make(Kind::Loop, {}, {first, condition, step, block()});
    }

    NodePointer eachStatement()
    {
        const bool words = acceptSymbol("$");
        expect("(");
        const NodePointer result = make(Kind::Each, words ? "$" : "", {make(Kind::Variable, lowerCase(next().text))});
        if (!acceptWord("in"))
            throw SyntaxError("line " + std::to_string(peek().line) + ": expected in");
        result->children.push_back(expression());
        expect(")");
        result->children.push_back(block());
        return result;
    }

    NodePointer switchStatement()
    {
        next();
        const bool text = acceptSymbol("$");
        expect("(");
        const NodePointer result = make(Kind::Switch, text ? "$=" : "==", {expression()});
        expect(")");
        expect("{");
        while (!acceptSymbol("}")) {
            const NodePointer branch = make(Kind::Case);
            if (!acceptWord("default")) {
                if (!acceptWord("case"))
                    throw SyntaxError("line " + std::to_string(peek().line) + ": expected case");
                do
                    branch->fields.push_back(expression());
                while (acceptWord("or"));
            }
            expect(":");
            while (!isWord("case") && !isWord("default") && !isSymbol("}"))
                branch->children.push_back(statement());
            result->children.push_back(branch);
        }
        return result;
    }

    NodePointer objectDeclaration(bool datablock)
    {
        const NodePointer result = make(Kind::NewObject);
        result->datablock = datablock;
        if (acceptSymbol("(")) {
            result->children.push_back(expression());
            expect(")");
        } else {
            result->className = next().text;
        }
        expect("(");
        NodePointer name = make(Kind::Literal);
        if (acceptSymbol("[")) {
            name = expression();
            expect("]");
            result->internalName = true;
        } else if (!isSymbol(")") && !isSymbol(":")) {
            name = expression();
        }
        if (acceptSymbol(":"))
            result->parentName = next().text;
        while (!acceptSymbol(")"))
            next();
        result->children.insert(result->children.begin(), name);
        if (!acceptSymbol("{"))
            return result;
        while (!acceptSymbol("}")) {
            if (peek().kind == Token::Kind::End)
                throw SyntaxError("unexpected end of object");
            result->fields.push_back(objectMember());
            acceptSymbol(";");
        }
        return result;
    }

    NodePointer objectMember()
    {
        if (acceptWord("new"))
            return objectDeclaration(false);
        if (acceptWord("singleton"))
            return objectDeclaration(true);
        const NodePointer field = make(Kind::Assign, next().text);
        NodePointer index;
        if (acceptSymbol("[")) {
            index = expression();
            expect("]");
        }
        expect("=");
        field->children = {expression(), index};
        return field;
    }

    NodePointer expression()
    {
        const NodePointer target = conditional();
        if (peek().kind != Token::Kind::Symbol)
            return target;
        for (const char* symbol : {"=", "+=", "-=", "*=", "/=", "%=", "|=", "&=", "^=", "<<=", ">>="}) {
            if (acceptSymbol(symbol))
                return make(Kind::Assign, std::string(symbol, std::string_view(symbol).size() - 1), {target, expression()});
        }
        return target;
    }

    NodePointer conditional()
    {
        const NodePointer condition = binary(0);
        if (!acceptSymbol("?"))
            return condition;
        const NodePointer yes = expression();
        expect(":");
        return make(Kind::Conditional, {}, {condition, yes, expression()});
    }

    static int precedence(const Token& token)
    {
        static const std::initializer_list<std::pair<std::string_view, int>> levels{
            {"||", 1}, {"&&", 2}, {"|", 3}, {"^", 4}, {"&", 5}, {"==", 6}, {"!=", 6}, {"$=", 6}, {"!$=", 6},
            {"<", 7},  {">", 7},  {"<=", 7}, {">=", 7}, {"@", 8}, {"<<", 9}, {">>", 9}, {"+", 10}, {"-", 10},
            {"*", 11}, {"/", 11}, {"%", 11}};
        if (token.kind == Token::Kind::Word)
            return token.text == "SPC" || token.text == "TAB" || token.text == "NL" ? 8 : 0;
        if (token.kind != Token::Kind::Symbol)
            return 0;
        for (const auto& [symbol, level] : levels) {
            if (symbol == token.text)
                return level;
        }
        return 0;
    }

    NodePointer binary(int minimum)
    {
        NodePointer left = unary();
        while (true) {
            const int level = precedence(peek());
            if (level == 0 || level <= minimum)
                return left;
            const std::string symbol = next().text;
            left = make(Kind::Binary, symbol, {left, binary(level)});
        }
    }

    NodePointer unary()
    {
        for (const char* symbol : {"!", "-", "~", "+"}) {
            if (acceptSymbol(symbol))
                return make(Kind::Unary, symbol, {unary()});
        }
        return postfix(primary());
    }

    std::vector<NodePointer> arguments()
    {
        std::vector<NodePointer> values;
        while (!acceptSymbol(")")) {
            values.push_back(expression());
            if (!isSymbol(")"))
                expect(",");
        }
        return values;
    }

    NodePointer subscript(NodePointer base)
    {
        if (!acceptSymbol("["))
            return base;
        do
            base->fields.push_back(expression());
        while (acceptSymbol(","));
        expect("]");
        return base;
    }

    NodePointer primary()
    {
        if (acceptSymbol("(")) {
            const NodePointer inner = expression();
            expect(")");
            return inner;
        }
        if (acceptWord("new"))
            return objectDeclaration(false);
        if (acceptWord("datablock") || acceptWord("singleton"))
            return objectDeclaration(true);
        const Token token = next();
        switch (token.kind) {
        case Token::Kind::Variable:
            return subscript(make(Kind::Variable, lowerCase(token.text)));
        case Token::Kind::Word:
            if (acceptSymbol("("))
                return make(Kind::Call, token.text, arguments());
            return make(Kind::Literal, token.text);
        case Token::Kind::Number:
        case Token::Kind::Text:
            return make(Kind::Literal, token.text);
        default:
            throw SyntaxError("line " + std::to_string(token.line) + ": unexpected '" + token.text + "'");
        }
    }

    NodePointer postfix(NodePointer value)
    {
        while (true) {
            if (acceptSymbol(".")) {
                const std::string name = next().text;
                if (acceptSymbol("(")) {
                    std::vector<NodePointer> values = arguments();
                    values.insert(values.begin(), value);
                    value = make(Kind::MethodCall, name, std::move(values));
                } else {
                    value = subscript(make(Kind::Field, name, {value}));
                }
            } else if (acceptSymbol("-->") || acceptSymbol("->")) {
                value = make(Kind::Child, next().text, {value});
            } else if (isSymbol("++") || isSymbol("--")) {
                value = make(Kind::Step, next().text, {value});
            } else {
                return value;
            }
        }
    }

    std::vector<Token> tokens_;
    std::size_t at_ = 0;
};

}

NodePointer parse(const std::string& source)
{
    return Parser(tokenize(source)).program();
}

}
