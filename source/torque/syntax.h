#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace beamng::torque {

struct Node;
using NodePointer = std::shared_ptr<Node>;

struct Node {
    enum class Kind {
        Literal,
        Variable,
        Field,
        Call,
        MethodCall,
        Unary,
        Binary,
        Conditional,
        Assign,
        Step,
        NewObject,
        Block,
        If,
        Loop,
        Switch,
        Case,
        Return,
        Break,
        Continue,
        Function,
        Child,
        Each,
    };

    Kind kind = Kind::Literal;
    std::string text;
    std::string className;
    std::string parentName;
    std::vector<std::string> parameters;
    std::vector<NodePointer> children;
    std::vector<NodePointer> fields;
    bool datablock = false;
    bool internalName = false;
    int line = 0;
};

class SyntaxError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

NodePointer parse(const std::string& source);

}
