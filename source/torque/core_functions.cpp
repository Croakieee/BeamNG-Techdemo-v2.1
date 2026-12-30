#include "torque/interpreter.h"

#include "platform/file_system.h"
#include "platform/log.h"
#include "platform/wildcard.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace beamng::torque {

namespace {

const std::string& argument(const Arguments& arguments, std::size_t index)
{
    static const std::string empty;
    return index < arguments.size() ? arguments[index] : empty;
}

double numberArgument(const Arguments& arguments, std::size_t index)
{
    return toNumber(argument(arguments, index));
}

std::vector<std::string> split(const std::string& text, const std::string& separators)
{
    std::vector<std::string> parts;
    if (text.empty())
        return parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = text.find_first_of(separators, start);
        parts.push_back(text.substr(start, end - start));
        if (end == std::string::npos)
            return parts;
        start = end + 1;
    }
}

std::string replaceAll(std::string text, const std::string& from, const std::string& to)
{
    for (std::size_t at = 0; !from.empty() && (at = text.find(from, at)) != std::string::npos; at += to.size())
        text.replace(at, from.size(), to);
    return text;
}

std::string trimmed(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? std::string{} : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string joined(const Arguments& arguments)
{
    std::string text;
    for (const std::string& part : arguments)
        text += part;
    return text;
}

std::string quoted(const std::string& text)
{
    return "\"" + replaceAll(replaceAll(text, "\\", "\\\\"), "\"", "\\\"") + "\"";
}

Vector3 vectorArgument(const Arguments& arguments, std::size_t index)
{
    std::vector<float> values = toFloats(argument(arguments, index));
    values.resize(3);
    return {values[0], values[1], values[2]};
}

void collectFiles(const std::string& directory, const std::string& pattern, std::vector<std::string>& found)
{
    std::vector<std::string> names = files::listDirectory(directory.empty() ? "." : directory);
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        if (name.empty() || name[0] == '.')
            continue;
        const std::string path = directory + name;
        if (files::directoryExists(path))
            collectFiles(path + "/", pattern, found);
        else if (matchesWildcard(pattern, path))
            found.push_back(path);
    }
}

std::vector<std::string> findFiles(const std::string& pattern)
{
    const std::size_t wildcard = pattern.find_first_of("*?");
    const std::size_t slash = pattern.rfind('/', wildcard);
    std::vector<std::string> found;
    collectFiles(slash == std::string::npos ? std::string{} : pattern.substr(0, slash + 1), pattern, found);
    return found;
}

std::string fileName(const std::string& path)
{
    return path.substr(path.rfind('/') + 1);
}

struct OpenFile {
    std::vector<std::string> lines;
    std::size_t next = 0;
};

}

void Interpreter::defineCoreFunctions()
{
    define("echo", [](const Arguments& a) { log::info(joined(a)); return std::string{}; });
    define("warn", [](const Arguments& a) { log::warning(joined(a)); return std::string{}; });
    define("error", [](const Arguments& a) { log::error(joined(a)); return std::string{}; });
    define("exec", [this](const Arguments& a) { return runFile(argument(a, 0)) ? "1" : "0"; });
    define("eval", [this](const Arguments& a) { return evaluate(argument(a, 0)); });
    define("isFunction", [this](const Arguments& a) { return hasFunction(argument(a, 0)) ? "1" : "0"; });
    define("isFile", [](const Arguments& a) { return files::fileExists(argument(a, 0)) ? "1" : "0"; });

    define("schedule", [this](const Arguments& a) {
        std::string command = argument(a, 2) + "(";
        for (std::size_t i = 3; i < a.size(); ++i)
            command += (i == 3 ? "\"" : ", \"") + replaceAll(a[i], "\"", "\\\"") + "\"";
        const std::string prefix = toBool(argument(a, 1)) || findObject(argument(a, 1)) ? argument(a, 1) + "." : std::string{};
        schedule(numberArgument(a, 0), prefix + command + ");");
        return std::string("1");
    });

    const auto matches = std::make_shared<std::vector<std::string>>();
    const auto nextMatch = [matches] {
        if (matches->empty())
            return std::string{};
        const std::string path = matches->front();
        matches->erase(matches->begin());
        return path;
    };
    define("findFirstFile", [matches, nextMatch](const Arguments& a) {
        *matches = findFiles(argument(a, 0));
        return nextMatch();
    });
    define("findNextFile", [nextMatch](const Arguments&) { return nextMatch(); });
    define("getDirectoryList", [](const Arguments& a) {
        std::string directory = argument(a, 0);
        if (!directory.empty() && directory.back() != '/')
            directory += '/';
        std::vector<std::string> names = files::listDirectory(directory);
        std::sort(names.begin(), names.end());
        std::string result;
        for (const std::string& name : names) {
            if (name[0] != '.' && files::directoryExists(directory + name))
                result += (result.empty() ? "" : "\t") + name;
        }
        return result;
    });
    define("fileName", [](const Arguments& a) { return fileName(argument(a, 0)); });
    define("fileBase", [](const Arguments& a) {
        const std::string name = fileName(argument(a, 0));
        return name.substr(0, name.rfind('.'));
    });
    define("filePath", [](const Arguments& a) {
        const std::string& path = argument(a, 0);
        return path.substr(0, path.rfind('/') == std::string::npos ? 0 : path.rfind('/'));
    });
    define("expandFilename", [](const Arguments& a) { return argument(a, 0); });

    define("strlen", [](const Arguments& a) { return std::to_string(argument(a, 0).size()); });
    define("strstr", [](const Arguments& a) {
        const std::size_t at = argument(a, 0).find(argument(a, 1));
        return at == std::string::npos ? std::string("-1") : std::to_string(at);
    });
    define("strpos", natives_["strstr"]);
    define("getSubStr", [](const Arguments& a) {
        const auto start = static_cast<std::size_t>(std::max(numberArgument(a, 1), 0.0));
        const std::size_t count = a.size() > 2 ? static_cast<std::size_t>(std::max(numberArgument(a, 2), 0.0)) : std::string::npos;
        return start >= argument(a, 0).size() ? std::string{} : argument(a, 0).substr(start, count);
    });
    define("strlwr", [](const Arguments& a) { return lowerCase(argument(a, 0)); });
    define("strupr", [](const Arguments& a) {
        std::string text = argument(a, 0);
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return text;
    });
    define("strreplace", [](const Arguments& a) { return replaceAll(argument(a, 0), argument(a, 1), argument(a, 2)); });
    define("stripChars", [](const Arguments& a) {
        std::string text = argument(a, 0);
        const std::string& removed = argument(a, 1);
        text.erase(std::remove_if(text.begin(), text.end(), [&](char c) { return removed.find(c) != std::string::npos; }), text.end());
        return text;
    });
    define("trim", [](const Arguments& a) { return trimmed(argument(a, 0)); });

    for (const auto& [suffix, separators] : std::map<std::string, std::string>{{"Word", " \t\n"}, {"Field", "\t\n"}, {"Record", "\n"}}) {
        define("get" + suffix, [separators = separators](const Arguments& a) {
            const std::vector<std::string> parts = split(argument(a, 0), separators);
            const double index = numberArgument(a, 1);
            return index >= 0.0 && index < static_cast<double>(parts.size()) ? parts[static_cast<std::size_t>(index)] : std::string{};
        });
        define("get" + suffix + "Count", [separators = separators](const Arguments& a) {
            return std::to_string(split(argument(a, 0), separators).size());
        });
    }

    define("setWord", [](const Arguments& a) {
        std::vector<std::string> words = splitWords(argument(a, 0));
        const auto index = static_cast<std::size_t>(std::max(numberArgument(a, 1), 0.0));
        if (words.size() <= index)
            words.resize(index + 1, "0");
        words[index] = argument(a, 2);
        std::string result;
        for (const std::string& word : words)
            result += (result.empty() ? "" : " ") + word;
        return result;
    });
    define("stricmp", [](const Arguments& a) { return std::to_string(lowerCase(argument(a, 0)).compare(lowerCase(argument(a, 1)))); });

    define("mAbs", [](const Arguments& a) { return fromNumber(std::fabs(numberArgument(a, 0))); });
    define("mFloor", [](const Arguments& a) { return fromNumber(std::floor(numberArgument(a, 0))); });
    define("mCeil", [](const Arguments& a) { return fromNumber(std::ceil(numberArgument(a, 0))); });
    define("mRound", [](const Arguments& a) { return fromNumber(std::floor(numberArgument(a, 0) + 0.5)); });
    define("mSqrt", [](const Arguments& a) { return fromNumber(std::sqrt(numberArgument(a, 0))); });
    define("mSin", [](const Arguments& a) { return fromNumber(std::sin(numberArgument(a, 0))); });
    define("mCos", [](const Arguments& a) { return fromNumber(std::cos(numberArgument(a, 0))); });
    define("mPi", [](const Arguments&) { return fromNumber(3.14159265358979); });
    define("m2Pi", [](const Arguments&) { return fromNumber(6.28318530717959); });
    define("mClamp", [](const Arguments& a) {
        return fromNumber(std::min(std::max(numberArgument(a, 0), numberArgument(a, 1)), numberArgument(a, 2)));
    });
    define("mLerp", [](const Arguments& a) {
        return fromNumber(numberArgument(a, 0) + (numberArgument(a, 1) - numberArgument(a, 0)) * numberArgument(a, 2));
    });
    define("getMax", [](const Arguments& a) { return fromNumber(std::max(numberArgument(a, 0), numberArgument(a, 1))); });
    define("getMin", [](const Arguments& a) { return fromNumber(std::min(numberArgument(a, 0), numberArgument(a, 1))); });
    define("getWords", [](const Arguments& a) {
        const std::vector<std::string> words = splitWords(argument(a, 0));
        const auto first = static_cast<std::size_t>(std::max(numberArgument(a, 1), 0.0));
        const std::size_t last = a.size() > 2 ? static_cast<std::size_t>(std::max(numberArgument(a, 2), 0.0)) : words.size();
        std::string result;
        for (std::size_t i = first; i < words.size() && i <= last; ++i)
            result += (result.empty() ? "" : " ") + words[i];
        return result;
    });
    define("VectorAdd", [](const Arguments& a) { return fromVector(vectorArgument(a, 0) + vectorArgument(a, 1)); });
    define("VectorSub", [](const Arguments& a) { return fromVector(vectorArgument(a, 0) - vectorArgument(a, 1)); });
    define("VectorScale", [](const Arguments& a) { return fromVector(vectorArgument(a, 0) * static_cast<float>(numberArgument(a, 1))); });
    define("VectorDist", [](const Arguments& a) { return fromNumber(static_cast<double>(length(vectorArgument(a, 0) - vectorArgument(a, 1)))); });

    define("getVariable", [this](const Arguments& a) { return global(argument(a, 0)); });
    define("setVariable", [this](const Arguments& a) { setGlobal(argument(a, 0), argument(a, 1)); return std::string{}; });
    define("isDefined", [this](const Arguments& a) { return globals_.count(lowerCase(argument(a, 0))) != 0 ? "1" : "0"; });
    define("isScriptFile", [](const Arguments& a) { return files::fileExists(argument(a, 0)) ? "1" : "0"; });
    define("export", [this](const Arguments& a) {
        std::string content;
        for (const auto& [name, value] : globalsNamed(argument(a, 0)))
            content += name + " = " + quoted(value) + ";\n";
        return files::writeFile(argument(a, 1), content) ? "1" : "0";
    });

    define("SimObject::delete", [this](const Arguments& a) { removeObject(findObject(argument(a, 0))); return std::string{}; });
    define("SimObject::getName", [this](const Arguments& a) { return findObject(argument(a, 0))->name(); });
    define("SimObject::getId", [](const Arguments& a) { return argument(a, 0); });
    define("SimObject::getClassName", [this](const Arguments& a) { return findObject(argument(a, 0))->className(); });
    define("SimObject::setName", [this](const Arguments& a) {
        const ObjectPointer object = findObject(argument(a, 0));
        object->rename(argument(a, 1));
        named_[lowerCase(argument(a, 1))] = object;
        return std::string{};
    });
    define("SimObject::isMethod", [this](const Arguments& a) {
        return methodFor(*findObject(argument(a, 0)), argument(a, 1)).empty() ? "0" : "1";
    });
    define("SimObject::isInNamespaceHierarchy", [this](const Arguments& a) {
        return sameText(findObject(argument(a, 0))->className(), argument(a, 1)) ? "1" : "0";
    });
    define("SimObject::add", [this](const Arguments& a) {
        if (const ObjectPointer child = findObject(argument(a, 1))) {
            const ObjectPointer group = findObject(argument(a, 0));
            group->children.push_back(child);
            child->parent = group;
        }
        return std::string{};
    });
    define("SimObject::getCount", [this](const Arguments& a) { return std::to_string(findObject(argument(a, 0))->children.size()); });
    define("SimObject::getObject", [this](const Arguments& a) {
        const ObjectPointer object = findObject(argument(a, 0));
        const auto index = static_cast<std::size_t>(numberArgument(a, 1));
        return index < object->children.size() ? std::to_string(object->children[index]->id()) : std::string("-1");
    });

    define("SimObject::getGroup", [this](const Arguments& a) {
        const ObjectPointer group = findObject(argument(a, 0))->parent.lock();
        return group ? std::to_string(group->id()) : std::string{};
    });
    define("SimObject::getInternalName", [this](const Arguments& a) { return findObject(argument(a, 0))->get("internalName"); });

    define("ArrayObject::add", [this](const Arguments& a) {
        findObject(argument(a, 0))->children.push_back(std::make_shared<SimObject>(0, argument(a, 2), argument(a, 1)));
        return std::string{};
    });
    define("ArrayObject::push_back", natives_["arrayobject::add"]);
    define("ArrayObject::sortfkd", [this](const Arguments& a) {
        std::vector<ObjectPointer>& entries = findObject(argument(a, 0))->children;
        std::stable_sort(entries.begin(), entries.end(), [&](const ObjectPointer& left, const ObjectPointer& right) {
            return toNumber(call(argument(a, 1), {right->name(), left->name()})) < 0.0;
        });
        return std::string{};
    });
    define("ArrayObject::count", natives_["simobject::getcount"]);
    define("ArrayObject::getKey", [this](const Arguments& a) {
        const ObjectPointer object = findObject(argument(a, 0));
        const auto index = static_cast<std::size_t>(numberArgument(a, 1));
        return index < object->children.size() ? object->children[index]->name() : std::string{};
    });
    define("ArrayObject::getValue", [this](const Arguments& a) {
        const ObjectPointer object = findObject(argument(a, 0));
        const auto index = static_cast<std::size_t>(numberArgument(a, 1));
        return index < object->children.size() ? object->children[index]->className() : std::string{};
    });

    const auto openFiles = std::make_shared<std::map<std::string, OpenFile>>();
    define("FileObject::openForRead", [openFiles](const Arguments& a) {
        const std::optional<std::string> content = files::readFile(argument(a, 1));
        if (!content)
            return "0";
        (*openFiles)[a[0]] = {split(*content, "\n"), 0};
        return "1";
    });
    define("FileObject::isEOF", [openFiles](const Arguments& a) {
        const OpenFile& file = (*openFiles)[a[0]];
        return file.next >= file.lines.size() ? "1" : "0";
    });
    define("FileObject::readLine", [openFiles](const Arguments& a) {
        OpenFile& file = (*openFiles)[a[0]];
        return file.next < file.lines.size() ? file.lines[file.next++] : std::string{};
    });
    define("FileObject::close", [openFiles](const Arguments& a) { openFiles->erase(a[0]); return std::string{}; });
}

}
