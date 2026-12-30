#include "torque/interpreter.h"

#include "platform/file_system.h"
#include "platform/log.h"
#include "platform/wildcard.h"

#include <cmath>
#include <set>
#include <utility>

namespace beamng::torque {

namespace {

using Kind = Node::Kind;

std::string calculate(const std::string& symbol, const std::string& a, const std::string& b)
{
    const double x = toNumber(a);
    const double y = toNumber(b);
    const auto integer = [](double v) { return static_cast<long long>(v); };
    if (symbol == "+") return fromNumber(x + y);
    if (symbol == "-") return fromNumber(x - y);
    if (symbol == "*") return fromNumber(x * y);
    if (symbol == "/") return fromNumber(y == 0.0 ? 0.0 : x / y);
    if (symbol == "%") return fromNumber(integer(y) == 0 ? 0.0 : static_cast<double>(integer(x) % integer(y)));
    if (symbol == "|") return fromNumber(static_cast<double>(integer(x) | integer(y)));
    if (symbol == "&") return fromNumber(static_cast<double>(integer(x) & integer(y)));
    if (symbol == "^") return fromNumber(static_cast<double>(integer(x) ^ integer(y)));
    if (symbol == "<<") return fromNumber(static_cast<double>(integer(x) << integer(y)));
    if (symbol == ">>") return fromNumber(static_cast<double>(integer(x) >> integer(y)));
    if (symbol == "==") return x == y ? "1" : "0";
    if (symbol == "!=") return x != y ? "1" : "0";
    if (symbol == "<") return x < y ? "1" : "0";
    if (symbol == ">") return x > y ? "1" : "0";
    if (symbol == "<=") return x <= y ? "1" : "0";
    if (symbol == ">=") return x >= y ? "1" : "0";
    if (symbol == "$=") return sameText(a, b) ? "1" : "0";
    if (symbol == "!$=") return sameText(a, b) ? "0" : "1";
    if (symbol == "@") return a + b;
    if (symbol == "SPC") return a + " " + b;
    if (symbol == "TAB") return a + "\t" + b;
    if (symbol == "NL") return a + "\n" + b;
    return {};
}

std::string directoryOf(const std::string& path)
{
    const std::size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string{} : path.substr(0, slash + 1);
}

}

Interpreter::Interpreter()
{
    defineCoreFunctions();
}

bool Interpreter::runFile(const std::string& path)
{
    Frame frame;
    return runFile(path, frame);
}

bool Interpreter::runFile(const std::string& requested, Frame& frame)
{
    std::string path = requested;
    if (path.compare(0, 2, "./") == 0 && !fileStack_.empty())
        path = directoryOf(fileStack_.back()) + path.substr(2);
    const std::optional<std::string> source = files::readFile(path);
    if (!source) {
        log::error("script not found: " + path);
        return false;
    }
    fileStack_.push_back(path);
    bool succeeded = true;
    try {
        const NodePointer program = parse(*source);
        execute(*program, frame);
    } catch (const std::exception& error) {
        log::error(path + ": " + error.what());
        succeeded = false;
    }
    fileStack_.pop_back();
    return succeeded;
}

std::string Interpreter::evaluate(const std::string& source)
{
    Frame frame;
    return evaluate(source, frame);
}

std::string Interpreter::evaluate(const std::string& source, Frame& frame)
{
    try {
        const NodePointer program = parse(source);
        std::string last;
        for (const NodePointer& statement : program->children) {
            if (statement->kind == Kind::Call || statement->kind == Kind::MethodCall)
                last = value(*statement, frame);
            else if (execute(*statement, frame) == Flow::Return)
                return frame.result;
        }
        return last;
    } catch (const std::exception& error) {
        log::error("script '" + source.substr(0, 120) + "': " + error.what());
        return {};
    }
}

bool Interpreter::hasFunction(const std::string& name) const
{
    const std::string key = lowerCase(name);
    return functions_.count(key) != 0 || natives_.count(key) != 0;
}

void Interpreter::define(const std::string& name, NativeFunction function)
{
    natives_[lowerCase(name)] = std::move(function);
}

std::string Interpreter::global(const std::string& name) const
{
    const auto found = globals_.find(lowerCase(name));
    return found == globals_.end() ? std::string{} : found->second;
}

std::map<std::string, std::string> Interpreter::globalsNamed(const std::string& pattern) const
{
    std::map<std::string, std::string> found;
    for (const auto& [name, value] : globals_) {
        if (matchesWildcard(pattern, name))
            found[name] = value;
    }
    return found;
}

void Interpreter::setGlobal(const std::string& name, const std::string& value)
{
    globals_[lowerCase(name)] = value;
}

ObjectPointer Interpreter::findObject(const std::string& nameOrId) const
{
    if (nameOrId.empty())
        return nullptr;
    const auto byName = named_.find(lowerCase(nameOrId));
    if (byName != named_.end())
        return byName->second;
    const auto byId = objects_.find(static_cast<int>(toNumber(nameOrId)));
    return byId == objects_.end() ? nullptr : byId->second;
}

ObjectPointer Interpreter::createObject(const std::string& className, const std::string& name)
{
    const auto object = std::make_shared<SimObject>(nextId_++, className, name);
    if (!fileStack_.empty())
        object->sourceFile = fileStack_.back();
    objects_[object->id()] = object;
    if (!name.empty())
        named_[lowerCase(name)] = object;
    return object;
}

void Interpreter::removeObject(const ObjectPointer& object)
{
    if (!object)
        return;
    for (const ObjectPointer& child : object->children)
        removeObject(child);
    objects_.erase(object->id());
    const auto named = named_.find(lowerCase(object->name()));
    if (named != named_.end() && named->second == object)
        named_.erase(named);
}

std::vector<ObjectPointer> Interpreter::objectsOfClass(const std::string& className) const
{
    std::vector<ObjectPointer> result;
    for (const auto& [id, object] : objects_) {
        if (sameText(object->className(), className))
            result.push_back(object);
    }
    return result;
}

void Interpreter::schedule(double delayMilliseconds, std::string command)
{
    scheduled_.push_back({delayMilliseconds, std::move(command)});
}

void Interpreter::runScheduled(double elapsedMilliseconds)
{
    std::vector<std::string> due;
    for (auto entry = scheduled_.begin(); entry != scheduled_.end();) {
        entry->remaining -= elapsedMilliseconds;
        if (entry->remaining > 0.0) {
            ++entry;
            continue;
        }
        due.push_back(std::move(entry->command));
        entry = scheduled_.erase(entry);
    }
    for (const std::string& command : due)
        evaluate(command);
}

Interpreter::Flow Interpreter::executeBlock(const std::vector<NodePointer>& statements, Frame& frame)
{
    for (const NodePointer& statement : statements) {
        const Flow flow = execute(*statement, frame);
        if (flow != Flow::Normal)
            return flow;
    }
    return Flow::Normal;
}

Interpreter::Flow Interpreter::execute(const Node& node, Frame& frame)
{
    switch (node.kind) {
    case Kind::Block:
        return executeBlock(node.children, frame);
    case Kind::Function:
        functions_[lowerCase(node.text)] = std::make_shared<Node>(node);
        return Flow::Normal;
    case Kind::If:
        if (toBool(value(*node.children[0], frame)))
            return execute(*node.children[1], frame);
        return node.children.size() > 2 ? execute(*node.children[2], frame) : Flow::Normal;
    case Kind::Loop:
        return executeLoop(node, frame);
    case Kind::Each:
        return executeEach(node, frame);
    case Kind::Switch:
        return executeSwitch(node, frame);
    case Kind::Return:
        frame.result = node.children.empty() ? std::string{} : value(*node.children[0], frame);
        return Flow::Return;
    case Kind::Break:
        return Flow::Break;
    case Kind::Continue:
        return Flow::Continue;
    default:
        value(node, frame);
        return Flow::Normal;
    }
}

Interpreter::Flow Interpreter::executeLoop(const Node& node, Frame& frame)
{
    if (node.children[0])
        value(*node.children[0], frame);
    while (!node.children[1] || toBool(value(*node.children[1], frame))) {
        const Flow flow = execute(*node.children[3], frame);
        if (flow == Flow::Break)
            break;
        if (flow == Flow::Return)
            return flow;
        if (node.children[2])
            value(*node.children[2], frame);
    }
    return Flow::Normal;
}

Interpreter::Flow Interpreter::executeEach(const Node& node, Frame& frame)
{
    const std::string subject = value(*node.children[1], frame);
    std::vector<std::string> items;
    if (node.text == "$") {
        items = splitWords(subject);
    } else if (const ObjectPointer object = findObject(subject)) {
        for (const ObjectPointer& child : object->children)
            items.push_back(std::to_string(child->id()));
    }
    for (const std::string& item : items) {
        store(*node.children[0], item, frame);
        const Flow flow = execute(*node.children[2], frame);
        if (flow == Flow::Break)
            break;
        if (flow == Flow::Return)
            return flow;
    }
    return Flow::Normal;
}

Interpreter::Flow Interpreter::executeSwitch(const Node& node, Frame& frame)
{
    const std::string subject = value(*node.children[0], frame);
    const Node* fallback = nullptr;
    for (std::size_t i = 1; i < node.children.size(); ++i) {
        const Node& branch = *node.children[i];
        if (branch.fields.empty())
            fallback = &branch;
        for (const NodePointer& label : branch.fields) {
            if (toBool(calculate(node.text, subject, value(*label, frame))))
                return executeBlock(branch.children, frame);
        }
    }
    return fallback ? executeBlock(fallback->children, frame) : Flow::Normal;
}

std::string Interpreter::variableName(const Node& node, Frame& frame)
{
    std::string name = node.text;
    for (std::size_t i = 0; i < node.fields.size(); ++i)
        name += (i == 0 ? "" : "_") + lowerCase(value(*node.fields[i], frame));
    return name;
}

std::string Interpreter::value(const Node& node, Frame& frame)
{
    switch (node.kind) {
    case Kind::Literal:
        return node.text;
    case Kind::Variable: {
        const std::string name = variableName(node, frame);
        if (name[0] == '$')
            return global(name);
        const auto found = frame.locals.find(name);
        return found == frame.locals.end() ? std::string{} : found->second;
    }
    case Kind::Field: {
        const ObjectPointer object = findObject(value(*node.children[0], frame));
        return object ? object->get(variableName(node, frame)) : std::string{};
    }
    case Kind::Call:
        return callNode(node, frame);
    case Kind::MethodCall: {
        Arguments arguments;
        for (const NodePointer& child : node.children)
            arguments.push_back(value(*child, frame));
        return callMethod(node.text, std::move(arguments));
    }
    case Kind::Unary: {
        const std::string operand = value(*node.children[0], frame);
        if (node.text == "!")
            return toBool(operand) ? "0" : "1";
        if (node.text == "~")
            return fromNumber(static_cast<double>(~static_cast<long long>(toNumber(operand))));
        return fromNumber(node.text == "-" ? -toNumber(operand) : toNumber(operand));
    }
    case Kind::Binary: {
        const std::string left = value(*node.children[0], frame);
        if (node.text == "&&")
            return toBool(left) && toBool(value(*node.children[1], frame)) ? "1" : "0";
        if (node.text == "||")
            return toBool(left) || toBool(value(*node.children[1], frame)) ? "1" : "0";
        return calculate(node.text, left, value(*node.children[1], frame));
    }
    case Kind::Conditional:
        return value(*node.children[toBool(value(*node.children[0], frame)) ? 1 : 2], frame);
    case Kind::Assign:
        return assign(node, frame);
    case Kind::Step: {
        const double before = toNumber(value(*node.children[0], frame));
        const std::string after = fromNumber(node.text == "++" ? before + 1.0 : before - 1.0);
        store(*node.children[0], after, frame);
        return after;
    }
    case Kind::Child: {
        const ObjectPointer object = findObject(value(*node.children[0], frame));
        const ObjectPointer child = object ? object->childNamed(node.text) : nullptr;
        return child ? std::to_string(child->id()) : std::string{};
    }
    case Kind::NewObject: {
        const ObjectPointer object = declareObject(node, frame, nullptr);
        return std::to_string(object->id());
    }
    default:
        execute(node, frame);
        return {};
    }
}

std::string Interpreter::assign(const Node& node, Frame& frame)
{
    std::string result = value(*node.children[1], frame);
    if (!node.text.empty())
        result = calculate(node.text, value(*node.children[0], frame), result);
    store(*node.children[0], result, frame);
    return result;
}

void Interpreter::store(const Node& target, const std::string& newValue, Frame& frame)
{
    const std::string name = variableName(target, frame);
    if (target.kind == Kind::Field) {
        if (const ObjectPointer object = findObject(value(*target.children[0], frame)))
            object->set(name, newValue);
    } else if (target.kind == Kind::Variable) {
        if (name[0] == '$')
            setGlobal(name, newValue);
        else
            frame.locals[name] = newValue;
    }
}

std::string Interpreter::callScript(const Node& function, const Arguments& arguments)
{
    Frame frame;
    for (std::size_t i = 0; i < function.parameters.size(); ++i)
        frame.locals[lowerCase(function.parameters[i])] = i < arguments.size() ? arguments[i] : std::string{};
    const std::size_t separator = function.text.rfind("::");
    if (separator != std::string::npos)
        frame.nameSpace = function.text.substr(0, separator);
    execute(*function.children[0], frame);
    return frame.result;
}

std::string Interpreter::call(const std::string& function, const Arguments& arguments)
{
    const std::string key = lowerCase(function);
    const auto native = natives_.find(key);
    if (native != natives_.end())
        return native->second(arguments);
    const auto script = functions_.find(key);
    if (script != functions_.end()) {
        const NodePointer body = script->second;
        return callScript(*body, arguments);
    }
    static std::set<std::string> reported;
    if (reported.insert(key).second)
        log::warning("unknown script function: " + function);
    return {};
}

std::string Interpreter::callNode(const Node& node, Frame& frame)
{
    Arguments arguments;
    for (const NodePointer& child : node.children)
        arguments.push_back(value(*child, frame));
    if (sameText(node.text, "isObject"))
        return !arguments.empty() && findObject(arguments[0]) ? "1" : "0";
    if (sameText(node.text, "eval"))
        return arguments.empty() ? std::string{} : evaluate(arguments[0], frame);
    if (sameText(node.text, "exec"))
        return !arguments.empty() && runFile(arguments[0], frame) ? "1" : "0";
    return call(node.text, arguments);
}

std::string Interpreter::callMethod(const std::string& name, Arguments arguments)
{
    const ObjectPointer object = findObject(arguments[0]);
    if (!object)
        return {};
    arguments[0] = std::to_string(object->id());
    const std::string method = methodFor(*object, name);
    return call(method.empty() ? object->className() + "::" + name : method, arguments);
}

std::string Interpreter::methodFor(const SimObject& object, const std::string& name) const
{
    for (const std::string& nameSpace : {object.name(), object.get("class"), object.get("superClass"), object.className(), std::string("SimObject")}) {
        if (!nameSpace.empty() && hasFunction(nameSpace + "::" + name))
            return nameSpace + "::" + name;
    }
    return {};
}

ObjectPointer Interpreter::declareObject(const Node& node, Frame& frame, const ObjectPointer& parent)
{
    const std::string label = value(*node.children[0], frame);
    const std::string name = node.internalName ? std::string{} : label;
    const std::string className = node.className.empty() ? value(*node.children[1], frame) : node.className;
    if (node.datablock) {
        if (const ObjectPointer existing = findObject(name); existing && !name.empty() && existing->sourceFile != (fileStack_.empty() ? "" : fileStack_.back()))
            return existing;
    }
    const ObjectPointer object = createObject(className, name);
    if (!node.parentName.empty()) {
        if (const ObjectPointer base = findObject(node.parentName); base && base != object)
            object->inherit(*base);
    }
    if (node.internalName)
        object->set("internalName", label);
    if (parent) {
        parent->children.push_back(object);
        object->parent = parent;
    } else if (!node.datablock) {
        roots_.push_back(object);
    }

    for (const NodePointer& member : node.fields) {
        if (member->kind == Kind::NewObject) {
            declareObject(*member, frame, object);
            continue;
        }
        std::string field = member->text;
        if (member->children[1])
            field += value(*member->children[1], frame);
        const std::string fieldValue = value(*member->children[0], frame);
        if (member->children[1] && sameText(member->text, "key") && sameText(className, "ArrayObject")) {
            object->children.push_back(std::make_shared<SimObject>(0, fieldValue, value(*member->children[1], frame)));
            continue;
        }
        if (sameText(field, "Node"))
            object->append(field, fieldValue);
        else
            object->set(field, fieldValue);
    }
    if (const std::string added = methodFor(*object, "onAdd"); !added.empty())
        call(added, {std::to_string(object->id())});
    return object;
}

}
