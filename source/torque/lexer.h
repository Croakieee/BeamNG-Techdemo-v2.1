#pragma once

#include <string>
#include <vector>

namespace beamng::torque {

struct Token {
    enum class Kind { Word, Variable, Number, Text, Symbol, End };

    Kind kind = Kind::End;
    std::string text;
    int line = 0;
};

std::vector<Token> tokenize(const std::string& source);

}
