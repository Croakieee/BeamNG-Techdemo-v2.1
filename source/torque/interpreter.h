#pragma once

#include "torque/sim_object.h"
#include "torque/syntax.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng::torque {

using Arguments = std::vector<std::string>;
using NativeFunction = std::function<std::string(const Arguments&)>;
using ObjectPointer = std::shared_ptr<SimObject>;

class Interpreter {
public:
    Interpreter();

    bool runFile(const std::string& path);
    std::string evaluate(const std::string& source);
    std::string call(const std::string& function, const Arguments& arguments);
    std::string callMethod(const std::string& name, Arguments arguments);
    bool hasFunction(const std::string& name) const;

    void define(const std::string& name, NativeFunction function);
    std::string global(const std::string& name) const;
    std::map<std::string, std::string> globalsNamed(const std::string& pattern) const;
    void setGlobal(const std::string& name, const std::string& value);

    ObjectPointer findObject(const std::string& nameOrId) const;
    ObjectPointer createObject(const std::string& className, const std::string& name);
    void removeObject(const ObjectPointer& object);
    std::vector<ObjectPointer> objectsOfClass(const std::string& className) const;
    const std::vector<ObjectPointer>& lastCreatedRoots() const { return roots_; }
    void clearRoots() { roots_.clear(); }

    void schedule(double delayMilliseconds, std::string command);
    void runScheduled(double elapsedMilliseconds);

private:
    enum class Flow { Normal, Break, Continue, Return };

    struct Frame {
        std::map<std::string, std::string> locals;
        std::string result;
        std::string nameSpace;
    };

    struct ScheduledCommand {
        double remaining = 0.0;
        std::string command;
    };

    bool runFile(const std::string& path, Frame& frame);
    std::string evaluate(const std::string& source, Frame& frame);
    Flow execute(const Node& node, Frame& frame);
    Flow executeBlock(const std::vector<NodePointer>& statements, Frame& frame);
    Flow executeLoop(const Node& node, Frame& frame);
    Flow executeEach(const Node& node, Frame& frame);
    Flow executeSwitch(const Node& node, Frame& frame);
    std::string value(const Node& node, Frame& frame);
    std::string callNode(const Node& node, Frame& frame);
    std::string methodFor(const SimObject& object, const std::string& name) const;
    std::string callScript(const Node& function, const Arguments& arguments);
    std::string assign(const Node& node, Frame& frame);
    void store(const Node& target, const std::string& value, Frame& frame);
    std::string variableName(const Node& node, Frame& frame);
    ObjectPointer declareObject(const Node& node, Frame& frame, const ObjectPointer& parent);
    void defineCoreFunctions();

    std::map<std::string, NodePointer> functions_;
    std::map<std::string, NativeFunction> natives_;
    std::map<std::string, std::string> globals_;
    std::map<int, ObjectPointer> objects_;
    std::map<std::string, ObjectPointer> named_;
    std::vector<ObjectPointer> roots_;
    std::vector<ScheduledCommand> scheduled_;
    std::vector<std::string> fileStack_;
    int nextId_ = 1000;
};

}
