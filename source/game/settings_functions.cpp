#include "game/settings_functions.h"

#include "platform/file_system.h"
#include "platform/log.h"

#include <algorithm>

namespace beamng {

namespace {

constexpr const char* kSettingsFile = "settings/game-settings.cs";
constexpr const char* kAudioProvider = "CoreAudio";
constexpr const char* kMasterChannel = "AudioChannelMaster";
constexpr const char* kTestDescription = "AudioTestDescription";
constexpr const char* kSoundBuffers = "64";

std::string argument(const torque::Arguments& arguments, std::size_t index)
{
    return index < arguments.size() ? arguments[index] : std::string{};
}

int integer(const std::string& text)
{
    return static_cast<int>(torque::toNumber(text));
}

}

void SettingsFunctions::defineAll()
{
    defineVideo();
    defineEffects();
    defineAudio();
}

void SettingsFunctions::load()
{
    for (const auto& [name, value] : std::map<std::string, std::string>{
             {"$platform", "win32"}, {"$WORD::RES_X", "0"}, {"$WORD::RES_Y", "1"}, {"$WORD::FULLSCREEN", "2"}, {"$WORD::BITDEPTH", "3"},
             {"$WORD::REFRESH", "4"}, {"$WORD::AA", "5"}, {"$pref::Video::mode", modeText(window_.videoMode()) + " 4"}})
        scripts_.setGlobal(name, value);
    scripts_.createObject("GuiControl", "PostFXManager");
    scripts_.createObject("RenderFormatToken", "AL_FormatToken");
    scripts_.createObject("SFXDescription", kTestDescription)->set("sourceGroup", kMasterChannel);
    scripts_.setGlobal("$AudioTestDescription", kTestDescription);
    scripts_.runFile("core/scripts/client/defaults.cs");
    scripts_.setGlobal("$pref::Video::displayOutputDevice", window_.displays().empty() ? std::string{} : window_.displays().front());
    scripts_.setGlobal("$pref::Video::disableVerticalSync", "0");
    if (files::fileExists(kSettingsFile))
        scripts_.runFile(kSettingsFile);
    for (const char* file : {"core/scripts/client/audio.cs", "core/scripts/client/postFx.cs"})
        scripts_.runFile(file);
    for (const char* effect : {"ssao", "hdr", "GammaPostFX", "lightRay", "dof", "postFxManager.gui", "postFxManager.gui.settings", "postFxManager.persistance"})
        scripts_.runFile(std::string("core/scripts/client/postFx/") + effect + ".cs");
    scripts_.evaluate("PostFXManager.settingsApplyDefaultPreset();");
    if (torque::toBool(scripts_.global("$pref::Video::autoDetect")))
        scripts_.evaluate("GraphicsQualityAutodetect();");
    scripts_.runFile("scripts/client/optionsHelper.cs");
    scripts_.evaluate("sfxStartup();");
    scripts_.evaluate("applyOptions_Graphic();");
}

void SettingsFunctions::save()
{
    scripts_.call("export", {"$pref::*", kSettingsFile, "0"});
    scripts_.evaluate("PostFXManager.settingsApplyAll();");
    scripts_.call("export", {"$PostFXManager::Settings::*", scripts_.global("$PostFXManager::defaultPreset"), "0"});
}

std::string SettingsFunctions::modeText(const VideoMode& mode) const
{
    return std::to_string(mode.width) + " " + std::to_string(mode.height) + (mode.fullscreen ? " true 32 " : " false 32 ") + std::to_string(mode.refreshRate);
}

void SettingsFunctions::applyVideoMode(const torque::Arguments& arguments)
{
    VideoMode mode;
    mode.width = integer(argument(arguments, 1));
    mode.height = integer(argument(arguments, 2));
    mode.fullscreen = torque::toBool(argument(arguments, 3));
    mode.refreshRate = integer(argument(arguments, 5));
    mode.verticalSync = !torque::toBool(scripts_.global("$pref::Video::disableVerticalSync"));
    mode.display = scripts_.global("$pref::Video::displayOutputDevice");
    window_.setVideoMode(mode);
}

void SettingsFunctions::defineVideo()
{
    const auto modes = [this] { return window_.videoModes(scripts_.global("$pref::Video::displayOutputDevice")); };
    scripts_.define("GFXInit::getAdapterCount", [this](const torque::Arguments&) { return std::to_string(window_.displays().size()); });
    scripts_.define("GFXInit::getAdapterName", [this](const torque::Arguments& a) {
        const std::vector<std::string> names = window_.displays();
        const auto index = static_cast<std::size_t>(std::max(integer(argument(a, 0)), 0));
        return index < names.size() ? names[index] : std::string{};
    });
    scripts_.define("Canvas::getModeCount", [modes](const torque::Arguments&) { return std::to_string(modes().size()); });
    scripts_.define("Canvas::getMode", [this, modes](const torque::Arguments& a) {
        const std::vector<VideoMode> available = modes();
        const auto index = static_cast<std::size_t>(std::max(integer(argument(a, 1)), 0));
        return index < available.size() ? modeText(available[index]) + " 4" : std::string{};
    });
    scripts_.define("Canvas::getVideoMode", [this](const torque::Arguments&) { return modeText(window_.videoMode()) + " 4"; });
    scripts_.define("getDesktopResolution", [this](const torque::Arguments&) { return modeText(window_.videoMode()); });
    scripts_.define("Canvas::setVideoMode", [this](const torque::Arguments& a) {
        applyVideoMode(a);
        return std::string{};
    });
    scripts_.define("reloadTextures", [this](const torque::Arguments&) {
        ++textureVersion_;
        return std::string{};
    });
    scripts_.define("getPixelShaderVersion", [](const torque::Arguments&) { return std::string("3"); });
    scripts_.define("getDisplayDeviceInformation", [this](const torque::Arguments&) { return window_.displays().empty() ? std::string{} : window_.displays().front(); });
    scripts_.define("GFXCardProfilerAPI::getVideoMemoryMB", [this](const torque::Arguments&) { return std::to_string(window_.videoMemory()); });
    scripts_.define("getBestHDRFormat", [](const torque::Arguments&) { return std::string("GFXFormatR10G10B10A2"); });
    for (const char* name : {"setLightManager", "resetLightManager", "setReflectFormat", "addGlobalShaderMacro", "removeGlobalShaderMacro"})
        scripts_.define(name, [](const torque::Arguments&) { return std::string{}; });
}

std::string SettingsFunctions::setEffectEnabled(const std::string& name, bool enabled)
{
    const torque::ObjectPointer effect = scripts_.findObject(name);
    if (!effect || effect->flag("isEnabled", false) == enabled)
        return {};
    if (enabled && !torque::toBool(scripts_.callMethod("onEnabled", {name})))
        return {};
    effect->set("isEnabled", enabled ? "1" : "0");
    if (!enabled)
        scripts_.callMethod("onDisabled", {name});
    return {};
}

void SettingsFunctions::defineEffects()
{
    scripts_.define("PostEffect::enable", [this](const torque::Arguments& a) { return setEffectEnabled(argument(a, 0), true); });
    scripts_.define("PostEffect::disable", [this](const torque::Arguments& a) { return setEffectEnabled(argument(a, 0), false); });
    scripts_.define("PostEffect::isEnabled", [this](const torque::Arguments& a) {
        return scripts_.findObject(argument(a, 0))->flag("isEnabled", false) ? "1" : "0";
    });
    scripts_.define("PostEffect::toggle", [this](const torque::Arguments& a) {
        return setEffectEnabled(argument(a, 0), !scripts_.findObject(argument(a, 0))->flag("isEnabled", false));
    });
    scripts_.define("GuiControl::isAwake", [](const torque::Arguments&) { return "0"; });
    for (const char* name : {"PostEffect::setTexture", "PostEffect::setShaderConst", "PostEffect::setShaderMacro", "PostEffect::reload", "PostEffect::onDisabled"})
        scripts_.define(name, [](const torque::Arguments&) { return std::string{}; });
    scripts_.define("makeRelativePath", [](const torque::Arguments& a) { return argument(a, 0); });
    scripts_.define("getMainDotCsDir", [](const torque::Arguments&) { return std::string{}; });
    scripts_.define("postVerbose", [](const torque::Arguments&) { return std::string{}; });
}

void SettingsFunctions::updateVolume(const std::string& channel)
{
    const float volume = volumes_[torque::lowerCase(channel)];
    if (torque::sameText(channel, kMasterChannel))
        audio_.setMasterVolume(volume);
    else
        audio_.setGroupVolume(torque::lowerCase(channel), volume);
}

std::string SettingsFunctions::channelOf(const std::string& description) const
{
    const torque::ObjectPointer object = scripts_.findObject(description);
    const torque::ObjectPointer group = object ? scripts_.findObject(object->get("sourceGroup")) : nullptr;
    return group ? torque::lowerCase(group->name()) : std::string{};
}

bool SettingsFunctions::selectDevice(const std::string& name)
{
    const std::vector<std::string> devices = audio_.devices();
    if (devices.empty())
        return false;
    const bool known = std::find(devices.begin(), devices.end(), name) != devices.end();
    device_ = known ? name : devices.front();
    return audio_.selectDevice(device_);
}

void SettingsFunctions::defineAudio()
{
    scripts_.define("sfxGetAvailableDevices", [this](const torque::Arguments&) {
        std::string result;
        for (const std::string& device : audio_.devices())
            result += (result.empty() ? "" : "\n") + std::string(kAudioProvider) + "\t" + device + "\t0\t" + kSoundBuffers;
        return result;
    });
    scripts_.define("sfxCreateDevice", [this](const torque::Arguments& a) { return selectDevice(argument(a, 1)) ? "1" : "0"; });
    scripts_.define("sfxDeleteDevice", [this](const torque::Arguments&) {
        device_.clear();
        return std::string{};
    });
    scripts_.define("sfxGetDeviceInfo", [this](const torque::Arguments&) {
        return device_.empty() ? std::string{} : std::string(kAudioProvider) + "\t" + device_ + "\t0\t" + kSoundBuffers;
    });
    for (const char* name : {"SFXSource::play", "SFXSource::stop", "SFXSource::pause"})
        scripts_.define(name, [](const torque::Arguments&) { return std::string{}; });
    scripts_.define("SFXSource::setVolume", [this](const torque::Arguments& a) {
        const std::string channel = scripts_.findObject(argument(a, 0))->name();
        volumes_[torque::lowerCase(channel)] = static_cast<float>(torque::toNumber(argument(a, 1)));
        updateVolume(channel);
        return std::string{};
    });
    scripts_.define("SFXSource::getVolume", [this](const torque::Arguments& a) {
        const auto found = volumes_.find(torque::lowerCase(scripts_.findObject(argument(a, 0))->name()));
        return found == volumes_.end() ? std::string("1") : torque::fromNumber(static_cast<double>(found->second));
    });
    scripts_.define("sfxPlayOnce", [this](const torque::Arguments& a) {
        SoundProfile profile;
        if (a.size() > 1 && !argument(a, 1).empty()) {
            const torque::ObjectPointer description = scripts_.findObject(argument(a, 0));
            profile.file = argument(a, 1);
            profile.volume = description ? description->number("volume", 1.0f) : 1.0f;
            profile.group = channelOf(argument(a, 0));
        } else if (findProfile) {
            profile = findProfile(argument(a, 0));
            profile.positional = false;
        }
        audio_.playOnce(profile, {}, 1.0f, 1.0f);
        return std::string{};
    });
    for (const auto& [setting, description] : std::map<std::string, std::string>{{"interface", "AudioGui"}, {"effects", "AudioEffect"}, {"music", "AudioMusic"}}) {
        scripts_.define("Settings_Audio_" + setting + "_vol_setValue", [this, description = description](const torque::Arguments& a) {
            return scripts_.call("OptAudioUpdateChannelVolume", {description, argument(a, 0)});
        });
    }
}

}
