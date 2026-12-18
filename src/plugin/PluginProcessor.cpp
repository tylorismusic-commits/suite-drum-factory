/*
    PluginProcessor.cpp - JUCE plugin bridge using ParameterManager.
*/

#include "PluginProcessor.h"
#include "Config.h"
#include "DebugLog.h"
#include "KitScanner.h"
#include "PluginEditor.h"

#include <set>

namespace glorp
{

//==============================================================================
std::optional<juce::String> PluginProcessor::getNameForMidiNoteNumber(int note, int midiChannel)
{
    juce::ignoreUnused(midiChannel);

    if (note < 0 || note > 127)
        return std::nullopt;

    const int instrument = getMidiMap().instrumentForNote(note);

    if (instrument < 0 || instrument >= getMidiMapInstrumentCount())
        return std::nullopt;

    auto name = getMidiMapInstrumentName(instrument);

    if (name.isEmpty())
        return std::nullopt;

    return name;
}

namespace
{
juce::String normaliseRoutingName(const juce::String &name)
{
    return name.toLowerCase().removeCharacters(" .-_/\\");
}

bool micMatchesInstrument(const juce::String &micName, const juce::String &instrumentName)
{
    const auto mic = normaliseRoutingName(micName);
    const auto inst = normaliseRoutingName(instrumentName);

    if (mic.isEmpty() || inst.isEmpty())
        return false;

    if (inst.contains(mic) || mic.contains(inst))
        return true;

    if (mic.contains("kick") || mic.contains("kdrum") || mic.contains("bdrum"))
        return inst.contains("kick") || inst.contains("kdrum") || inst.contains("bdrum");

    if (mic.contains("snare"))
        return inst.contains("snare") || inst.contains("rim") || inst.contains("click") || inst.contains("cross")
               || inst.contains("stick");

    if (mic.contains("hat") || mic == "hh")
        return inst.contains("hat") || inst.contains("hh");

    for (int n = 1; n <= 4; ++n)
    {
        const auto key = "tom" + juce::String(n);

        if (mic.contains(key))
            return inst.contains(key);
    }

    if (mic.contains("floor") || mic.contains("ftom"))
        return inst.contains("floor") || inst.contains("ftom") || inst.contains("tom4");

    if (mic.contains("ride"))
        return inst.contains("ride");
    if (mic.contains("crash"))
        return inst.contains("crash");
    if (mic.contains("china"))
        return inst.contains("china");
    if (mic.contains("splash"))
        return inst.contains("splash");

    return false;
}
} // namespace

//==============================================================================
juce::AudioProcessor::BusesProperties PluginProcessor::createBusesProperties()
{
    BusesProperties bp;
    for (int i = 0; i < maxOutputBuses; ++i)
    {
        const auto busName = (i == 0) ? juce::String("Out 1/2 (Main)")
                                      : ("Out " + juce::String(i * 2 + 1) + "/" + juce::String(i * 2 + 2));
        bp = bp.withOutput(busName, juce::AudioChannelSet::stereo(), true);
    }
    return bp;
}

//==============================================================================
PluginProcessor::PluginProcessor() : juce::AudioProcessor(createBusesProperties())
{
    DebugLog::instance().setLogFile(settings.getConfigDirectory().getChildFile("suitedrumfactory_debug.log"));
    DebugLog::instance().logInfo("APP",
                                 "PluginProcessor init (Plugin, OS="
                                     + juce::SystemStats::getOperatingSystemName() + ")");

    parameterManager.createParameterLayout(*this);

    factorySelection.kickModule = settings.factoryKickModule.toStdString();
    factorySelection.snareModule = settings.factorySnareModule.toStdString();
    factorySelection.cymbalsModule = settings.factoryCymbalsModule.toStdString();
    for (int i = 0; i < factory::tomSlots; ++i)
        if (i < settings.factoryTomModules.size())
            factorySelection.tomModules[static_cast<size_t>(i)] = settings.factoryTomModules[i].toStdString();
    for (const auto &key : settings.factoryDisabledPieces)
        factorySelection.disabled.insert(key.toStdString());

    // New installs open on the Studio Mix. Upgrade untouched Naked defaults
    // once, while leaving any custom selection alone.
    if (!settings.factoryStudioDefaultApplied)
    {
        bool nakedDefaults = factorySelection.kickModule == "naked"
                             && factorySelection.snareModule == "naked"
                             && factorySelection.disabled.empty();
        for (const auto &id : factorySelection.tomModules)
            nakedDefaults = nakedDefaults && (id.empty() || id == "naked");

        // Only open on the Studio Mix when the three shell kits it uses are
        // actually installed. A Naked-only install must start on Naked.
        const bool studioAvailable = !factory::moduleKitPath("monster").empty()
                                     && !factory::moduleKitPath("crocell").empty()
                                     && !factory::moduleKitPath("drs").empty();
        if (nakedDefaults && studioAvailable)
        {
            factorySelection.kickModule = "monster";
            factorySelection.snareModule = "crocell";
            factorySelection.tomModules = {"drs", "drs", "drs", "", ""};
        }

        settings.factoryStudioDefaultApplied = true;
        saveFactorySelection();
    }

    // Older settings could put a Salamander/Monster low tom in visual Tom 2.
    // Those kits have no Tom 2; move that choice to Tom 3.
    for (int slot = 0; slot < factory::tomSlots; ++slot)
    {
        const auto &id = factorySelection.tomModules[static_cast<size_t>(slot)];
        if ((id == "salamander" || id == "monster") && slot == 1)
        {
            factorySelection.tomModules[2] = id;
            factorySelection.tomModules[1] = "";
        }
    }

    {
        const auto basePath = factory::baseKitPath();
        if (!basePath.empty())
        {
            factory::Catalog catalog;
            if (factory::readCatalog("naked", basePath, catalog))
                factoryCatalogs["naked"] = std::move(catalog);
        }
        for (const auto &module : factory::modules())
        {
            const auto path = factory::moduleKitPath(module.id);
            if (path.empty())
                continue;

            factory::Catalog catalog;
            if (factory::readCatalog(module.id, path, catalog))
                factoryCatalogs[module.id] = std::move(catalog);
        }
    }

    // Drop tom-slot choices the selected module cannot fill. This is what
    // previously let a Crocell/DRS Tom 5 fall back onto the kick anchor.
    bool tomSelectionChanged = false;
    for (int slot = 0; slot < factory::tomSlots; ++slot)
    {
        const auto &id = factorySelection.tomModules[static_cast<size_t>(slot)];
        if (id.empty())
            continue;

        const auto it = factoryCatalogs.find(id);
        const int ordinal = factory::tomOrdinalForSlot(id, slot);
        if (it == factoryCatalogs.end() || ordinal < 0
            || ordinal >= static_cast<int>(factory::tomsOf(it->second).size()))
        {
            factorySelection.tomModules[static_cast<size_t>(slot)].clear();
            tomSelectionChanged = true;
        }
    }
    if (tomSelectionChanged)
        saveFactorySelection();

    midiRouter.onMidiMapChanged = [this] { listeners.call(&Listener::parametersChanged); };

    audioEngine.getSampler().setSampleRateAndBlock(44100.0, 512);
    audioEngine.getSampler().setMultiOutMode(true);
    refreshKitList();

    for (auto &entry : midiThruMap)
        entry.store(0, std::memory_order_relaxed);
    midiThruEnabled.store(settings.midiThruEnabled, std::memory_order_relaxed);
    midiThruDestination = settings.midiThruDestination;
    rebuildMidiThruMap();

    if (settings.midiThruEnabled)
    {
        // No-kit mapper mode: start empty and let the MIDI output drive the
        // next instrument in the chain.
    }
    else if (settings.lastKitPath.isNotEmpty() && juce::File(settings.lastKitPath).existsAsFile())
    {
        loadKit(settings.lastKitPath);
    }
    else if (!kitList.empty())
    {
        for (const auto &entry : kitList)
        {
            if (entry.valid)
            {
                loadKit(juce::String(entry.drumkitPath));
                break;
            }
        }
    }

    if (!audioEngine.getSampler().isKitLoaded())
    {
        const auto homeDemo = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                  .getChildFile(config::CONFIG_DIR_NAME)
                                  .getChildFile("kits/GlorpDemoKit/drumkit.xml");
        const auto legacyDemo = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                                    .getChildFile(".config/GlorpDrums/kits/GlorpDemoKit/drumkit.xml");
        if (homeDemo.existsAsFile())
        {
            loadKit(homeDemo.getFullPathName());
        }
        else if (legacyDemo.existsAsFile())
        {
            loadKit(legacyDemo.getFullPathName());
        }
        else
        {
            const auto localDemo =
                juce::File::getCurrentWorkingDirectory().getChildFile("test/kits/GlorpDemoKit/drumkit.xml");
            if (localDemo.existsAsFile())
                loadKit(localDemo.getFullPathName());
        }
    }

    // The factory is the product: start on the chosen shell modules, even if
    // the generic startup above found another kit.
    if (!settings.midiThruEnabled && !factory::baseKitPath().empty())
    {
        loadFactoryKit();

        // A light console mix gives a new session something musical to jam to.
        // Host project state, when present, replaces this during restore.
        if (audioEngine.getSampler().isFactoryPieceMode())
            audioEngine.getSampler().applyFactoryMix(4, getMixPieces());
    }
}

PluginProcessor::~PluginProcessor()
{
    settings.saveIfChanged();
}

//==============================================================================
void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    audioEngine.prepareToPlay(sampleRate, samplesPerBlock);
    midiThruSampleRate.store(sampleRate, std::memory_order_relaxed);
    midiThruCollector.reset(sampleRate);
}

void PluginProcessor::releaseResources()
{
    audioEngine.releaseResources();
}

void PluginProcessor::sampleRateChanged(double newRate)
{
    audioEngine.sampleRateChanged(newRate);
}

void PluginProcessor::blockSizeChanged(int)
{
    audioEngine.blockSizeChanged(0); // blockSize parameter not used in current implementation
}

double PluginProcessor::getTailLengthSeconds() const
{
    // Long enough for a ring-out to finish once the tuner has flushed.
    return 4.0;
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    // Suite Drums Glorp has no audio inputs
    if (!layouts.getMainInputChannelSet().isDisabled())
        return false;

    // Main output bus (Bus 1) must be stereo
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // Additional output buses (Buses 2..16) must be stereo or disabled
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto &set = layouts.outputBuses[i];
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

double PluginProcessor::getCurrentHostBpm() const
{
    if (auto *playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 1.0)
                return *bpm;
        }
    }

    return hostBpm.load(std::memory_order_relaxed);
}

double PluginProcessor::getCurrentHostPpqPosition() const
{
    if (auto *playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto ppq = position->getPpqPosition(); ppq.hasValue())
                return *ppq;
        }
    }

    return hostPpqPosition.load(std::memory_order_relaxed);
}

bool PluginProcessor::getCurrentHostIsPlaying() const
{
    if (auto *playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
            return position->getIsPlaying();
    }

    return hostIsPlaying.load(std::memory_order_relaxed);
}

//==============================================================================
void PluginProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto *playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 1.0)
                hostBpm.store(*bpm, std::memory_order_relaxed);

            if (const auto ppq = position->getPpqPosition(); ppq.hasValue())
                hostPpqPosition.store(*ppq, std::memory_order_relaxed);

            hostIsPlaying.store(position->getIsPlaying(), std::memory_order_relaxed);
        }
    }

    const auto numSamples = buffer.getNumSamples();
    const juce::MidiBuffer inputMidi = midi;

    // Map host output buses to stereo write pointers for the full bus layout.
    std::array<float *, maxOutputBuses * 2> busOutputs {};
    busOutputs.fill(nullptr);

    const int busCount = getBusCount(false);
    const int usableBuses = std::min({maxOutputBuses, busCount, buffer.getNumChannels() / 2});
    for (int b = 0; b < usableBuses; ++b)
    {
        auto busBuffer = getBusBuffer(buffer, false, b);
        if (busBuffer.getNumChannels() >= 2)
        {
            busOutputs[static_cast<size_t>(b * 2)] = busBuffer.getWritePointer(0);
            busOutputs[static_cast<size_t>(b * 2 + 1)] = busBuffer.getWritePointer(1);
        }
    }

    // Fallback for flat buffers or unit tests where buses aren't configured in the host
    if (busOutputs[0] == nullptr && buffer.getNumChannels() >= 2)
    {
        const int available = std::min(buffer.getNumChannels(), maxOutputBuses * 2);
        for (int c = 0; c < available; ++c)
            busOutputs[static_cast<size_t>(c)] = buffer.getWritePointer(c);
    }

    // Delegate core audio processing to AudioEngine (parameters, MIDI, sampler rendering)
    audioEngine.render(busOutputs.data(),
                       maxOutputBuses * 2,
                       numSamples,
                       midi,
                       parameterManager,
                       midiRouter,
                       lastHiHatCC4,
                       lastSnareCC16);

    // Update latency if needed
    const int samplerLatency = audioEngine.getSampler().latencySamples();
    if (getLatencySamples() != samplerLatency)
        setLatencySamples(samplerLatency);

    // MIDI output: remap the incoming notes to the selected destination profile
    // so the plugin can drive another instrument. The local kit has already
    // received the original events above.
    midi.clear();

    if (!midiThruEnabled.load(std::memory_order_relaxed))
        return;

    // Notes queued by the loop browser (or any message-thread MIDI source)
    // join the same output stream as the host's input remap.
    midiThruCollector.removeNextBlockOfMessages(midi, numSamples);

    for (const auto metadata : inputMidi)
    {
        const auto message = metadata.getMessage();
        const int offset = metadata.samplePosition;
        const int status = message.getRawData()[0] & 0xf0;

        if (status == 0x90 && message.getVelocity() > 0)
        {
            const int note = message.getNoteNumber();
            const int mapped = midiThruMap[static_cast<size_t>(juce::jlimit(0, 127, note))].load(
                std::memory_order_relaxed);
            const int outNote = mapped > 0 ? mapped - 1 : note;
            midiThruActive[(message.getChannel() << 8) | note] = outNote;
            midi.addEvent(juce::MidiMessage::noteOn(message.getChannel(), outNote, message.getVelocity()), offset);
        }
        else if (status == 0x80 || (status == 0x90 && message.getVelocity() == 0))
        {
            const int note = message.getNoteNumber();
            const int key = (message.getChannel() << 8) | note;
            const auto it = midiThruActive.find(key);
            const int outNote = it != midiThruActive.end() ? it->second : note;
            if (it != midiThruActive.end())
                midiThruActive.erase(it);
            midi.addEvent(juce::MidiMessage::noteOff(message.getChannel(), outNote), offset);
        }
        else
        {
            if (message.isAllNotesOff() || message.isAllSoundOff())
                midiThruActive.clear();
            midi.addEvent(message, offset);
        }
    }
}

//==============================================================================
juce::String PluginProcessor::controlIdForInstrument(const juce::String &suffix, int index)
{
    return ParameterManager::controlIdForInstrument(suffix, index);
}

juce::AudioProcessorParameter *PluginProcessor::getParameterForMidiControl(int cc, int channel)
{
    // Only note input for a drum plugin: CCs are routed through the learn map
    // instead, because the same CC may drive several instruments.
    juce::ignoreUnused(cc, channel);
    return nullptr;
}

juce::AudioProcessorParameter *PluginProcessor::findParameter(const juce::String &paramID) const
{
    for (auto *p : getParameters())
        if (auto *pWithId = dynamic_cast<juce::AudioProcessorParameterWithID *>(p))
            if (pWithId->paramID == paramID)
                return p;

    return nullptr;
}

//==============================================================================
void PluginProcessor::refreshKitList()
{
    kitList = KitScanner::scan(settings.allSearchPaths());
    refreshFactoryModules();
}

void PluginProcessor::loadKit(const juce::String &drumkitPath)
{
    try
    {
        loadKitImpl(drumkitPath);
    }
    catch (const std::exception &e)
    {
        lastKitError = juce::String("Could not load kit: ") + e.what();
        audioEngine.getSampler().unloadKit();
        currentKit = {};
        currentKitPath.clear();
        DebugLog::instance().logInfo("KIT", lastKitError);
    }
    catch (...)
    {
        lastKitError = "Could not load kit: unknown error";
        audioEngine.getSampler().unloadKit();
        currentKit = {};
        currentKitPath.clear();
        DebugLog::instance().logInfo("KIT", lastKitError);
    }
}

bool PluginProcessor::loadFactoryKit()
{
    lastKitError.clear();

    const auto basePath = factory::baseKitPath();
    if (basePath.empty())
    {
        lastKitError = "Naked Drums is not installed. Add Naked Drums.glorpkit to the kit folder.";
        DebugLog::instance().logInfo("FACTORY", lastKitError);
        return false;
    }

    // A removed or incomplete module must not leave the kit unloadable. The
    // Naked kit is the guaranteed base, so missing shell/cymbal modules fall
    // back to it and missing tom modules disable only their slot.
    bool selectionChanged = false;
    const auto fallbackMissingModule = [&](std::string &moduleId, const juce::String &slot)
    {
        if (moduleId.empty() || moduleId == "naked" || moduleId == "naked2")
            return;
        if (!factory::moduleKitPath(moduleId).empty())
            return;

        DebugLog::instance().logInfo(
            "FACTORY", "Module '" + juce::String(moduleId) + "' used by " + slot
                           + " is not installed; falling back to Naked Drums.");
        moduleId = "naked";
        selectionChanged = true;
    };

    fallbackMissingModule(factorySelection.kickModule, "the kick");
    fallbackMissingModule(factorySelection.snareModule, "the snare");
    fallbackMissingModule(factorySelection.cymbalsModule, "the cymbal group");
    for (auto &tomModule : factorySelection.tomModules)
    {
        if (tomModule.empty() || tomModule == "naked" || tomModule == "naked2")
            continue;
        if (!factory::moduleKitPath(tomModule).empty())
            continue;

        DebugLog::instance().logInfo(
            "FACTORY", "Tom module '" + juce::String(tomModule)
                           + "' is not installed; disabling that tom slot.");
        tomModule.clear();
        selectionChanged = true;
    }

    if (selectionChanged)
        saveFactorySelection();

    try
    {
        auto result = factory::buildFromDisk(factorySelection);
        factoryPieces = std::move(result.pieces);

        if (!result.error.empty())
        {
            lastKitError = juce::String(result.error);
            DebugLog::instance().logInfo("FACTORY", "Assembly failed: " + lastKitError);
            return false;
        }

        DebugLog::instance().logInfo("FACTORY",
                                     "Assembled " + juce::String(result.kit.title) + " with "
                                         + juce::String(result.kit.instruments.size()) + " instruments");
        loadAssembledKit(std::move(result.kit), juce::String(basePath));
        return audioEngine.getSampler().isKitLoaded();
    }
    catch (const std::exception &e)
    {
        lastKitError = juce::String("Could not assemble kit: ") + e.what();
        DebugLog::instance().logInfo("FACTORY", lastKitError);
    }
    catch (...)
    {
        lastKitError = "Could not assemble kit: unknown error";
        DebugLog::instance().logInfo("FACTORY", lastKitError);
    }
    return false;
}

bool PluginProcessor::applyFactorySelection(const factory::Selection &candidate)
{
    const auto previous = factorySelection;
    factorySelection = candidate;

    if (!loadFactoryKit())
    {
        factorySelection = previous;
        loadFactoryKit();
        return false;
    }

    saveFactorySelection();
    return true;
}

void PluginProcessor::setFactoryKickModule(const juce::String &moduleId)
{
    const auto id = moduleId.trim().toStdString();
    if (id == factorySelection.kickModule)
        return;

    auto candidate = factorySelection;
    candidate.kickModule = id;
    applyFactorySelection(candidate);
}

void PluginProcessor::setFactorySnareModule(const juce::String &moduleId)
{
    const auto id = moduleId.trim().toStdString();
    if (id == factorySelection.snareModule)
        return;

    auto candidate = factorySelection;
    candidate.snareModule = id;
    applyFactorySelection(candidate);
}

void PluginProcessor::setFactoryCymbalsModule(const juce::String &moduleId)
{
    const auto id = moduleId.trim().toStdString();
    if (id == factorySelection.cymbalsModule)
        return;

    auto candidate = factorySelection;
    candidate.cymbalsModule = id;
    applyFactorySelection(candidate);
}

void PluginProcessor::refreshFactoryModules()
{
    factory::refreshModuleRegistry();
    factoryCatalogs.clear();

    const auto basePath = factory::baseKitPath();
    if (!basePath.empty())
    {
        factory::Catalog catalog;
        if (factory::readCatalog("naked", basePath, catalog))
            factoryCatalogs["naked"] = std::move(catalog);
    }

    for (const auto &module : factory::modules())
    {
        const auto path = factory::moduleKitPath(module.id);
        if (path.empty())
            continue;
        factory::Catalog catalog;
        if (factory::readCatalog(module.id, path, catalog))
            factoryCatalogs[module.id] = std::move(catalog);
    }
}

void PluginProcessor::setFactoryTomModule(int slot, const juce::String &moduleId)
{
    if (slot < 0 || slot >= factory::tomSlots)
        return;

    const auto id = moduleId.trim().toStdString();
    auto &target = factorySelection.tomModules[static_cast<size_t>(slot)];
    if (id == target)
        return;

    auto candidate = factorySelection;
    candidate.tomModules[static_cast<size_t>(slot)] = id;
    applyFactorySelection(candidate);
}

juce::String PluginProcessor::getFactoryTomModule(int slot) const
{
    if (slot < 0 || slot >= factory::tomSlots)
        return {};
    return juce::String(factorySelection.tomModules[static_cast<size_t>(slot)]);
}

bool PluginProcessor::isFactoryPieceEnabled(const juce::String &moduleId, const juce::String &pieceId) const
{
    return factorySelection.disabled.count(factory::pieceKey(moduleId.toStdString(), pieceId.toStdString())) == 0;
}

void PluginProcessor::setFactoryPieceEnabled(const juce::String &moduleId,
                                             const juce::String &pieceId,
                                             bool enabled)
{
    const auto key = factory::pieceKey(moduleId.toStdString(), pieceId.toStdString());
    const bool currentlyEnabled = factorySelection.disabled.count(key) == 0;
    if (currentlyEnabled == enabled)
        return;

    auto candidate = factorySelection;
    if (enabled)
        candidate.disabled.erase(key);
    else
        candidate.disabled.insert(key);
    applyFactorySelection(candidate);
}

std::vector<PluginProcessor::FactoryConfiguration> PluginProcessor::getFactoryConfigurations() const
{
    std::vector<FactoryConfiguration> list;

    for (const auto &builtin : factory::factoryConfigurations())
    {
        FactoryConfiguration c;
        c.id = juce::String(builtin.id);
        c.name = juce::String(builtin.name);
        c.factory = true;
        c.selection = builtin.selection;
        list.push_back(std::move(c));
    }

    const auto dir = settings.getConfigDirectory().getChildFile("factory_configs");
    if (dir.isDirectory())
    {
        for (const auto &file : dir.findChildFiles(juce::File::findFiles, false, "*.factoryconfig"))
        {
            auto xml = juce::XmlDocument::parse(file);
            if (xml == nullptr || !xml->hasTagName("FactoryConfiguration"))
                continue;

            FactoryConfiguration c;
            c.id = "user:" + file.getFileNameWithoutExtension();
            c.name = xml->getStringAttribute("name", file.getFileNameWithoutExtension());
            c.file = file;
            c.factory = false;
            c.selection.kickModule = xml->getStringAttribute("kick", "naked").toStdString();
            c.selection.snareModule = xml->getStringAttribute("snare", "naked").toStdString();
            c.selection.cymbalsModule = xml->getStringAttribute("cymbals", "naked").toStdString();
            c.selection.tomModules = {"", "", "", "", ""};
            for (auto *tom : xml->getChildWithTagNameIterator("tom"))
            {
                const int slot = tom->getIntAttribute("slot", -1);
                if (slot >= 0 && slot < factory::tomSlots)
                    c.selection.tomModules[static_cast<size_t>(slot)] = tom->getStringAttribute("module").toStdString();
            }
            for (auto *piece : xml->getChildWithTagNameIterator("disabled"))
            {
                const auto key = piece->getStringAttribute("key");
                if (key.isNotEmpty())
                    c.selection.disabled.insert(key.toStdString());
            }
            list.push_back(std::move(c));
        }
    }

    // Keep the built-in order (Naked first) and sort only the user section.
    const auto userStart = std::find_if(list.begin(), list.end(),
                                        [](const FactoryConfiguration &c) { return !c.factory; });
    std::sort(userStart, list.end(), [](const FactoryConfiguration &a, const FactoryConfiguration &b)
    {
        return a.name.compareIgnoreCase(b.name) < 0;
    });

    return list;
}

std::vector<MixPieceInfo> PluginProcessor::getMixPieces() const
{
    const auto moduleForRole = [this](const juce::String &role) -> juce::String
    {
        if (role.startsWithIgnoreCase("kick."))
            return juce::String(factorySelection.kickModule);
        if (role.startsWithIgnoreCase("snare."))
            return juce::String(factorySelection.snareModule);
        if (role.startsWithIgnoreCase("tom."))
        {
            const int number = juce::jlimit(1, factory::tomSlots,
                                            role.fromFirstOccurrenceOf(".", false, false).getIntValue());
            return juce::String(factorySelection.tomModules[static_cast<size_t>(number - 1)]);
        }
        if (role.startsWithIgnoreCase("base."))
            return juce::String(factorySelection.cymbalsModule);
        return "naked";
    };

    std::vector<MixPieceInfo> pieces;
    const int count = audioEngine.getSampler().numMicStrips();
    pieces.reserve(static_cast<size_t>(count));

    for (int i = 0; i < count; ++i)
    {
        const auto role = audioEngine.getSampler().micStripRole(i);
        pieces.push_back({audioEngine.getSampler().micStripTitle(i), role, moduleForRole(role)});
    }

    return pieces;
}

void PluginProcessor::applyFactoryConfiguration(const FactoryConfiguration &configuration)
{
    applyFactorySelection(configuration.selection);
}

juce::String PluginProcessor::saveFactoryConfiguration(const juce::String &name)
{
    auto trimmed = name.trim();
    if (trimmed.isEmpty())
        return {};

    auto safe = trimmed.retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_");
    safe = safe.trim().replaceCharacter(' ', '_');
    if (safe.isEmpty())
        safe = "Configuration";

    const auto dir = settings.getConfigDirectory().getChildFile("factory_configs");
    dir.createDirectory();
    const auto file = dir.getChildFile(safe + ".factoryconfig");

    juce::XmlElement xml("FactoryConfiguration");
    xml.setAttribute("name", trimmed);
    xml.setAttribute("kick", juce::String(factorySelection.kickModule));
    xml.setAttribute("snare", juce::String(factorySelection.snareModule));
    xml.setAttribute("cymbals", juce::String(factorySelection.cymbalsModule));
    for (int i = 0; i < factory::tomSlots; ++i)
    {
        auto *tom = xml.createNewChildElement("tom");
        tom->setAttribute("slot", i);
        tom->setAttribute("module", juce::String(factorySelection.tomModules[static_cast<size_t>(i)]));
    }
    for (const auto &key : factorySelection.disabled)
    {
        auto *piece = xml.createNewChildElement("disabled");
        piece->setAttribute("key", juce::String(key));
    }

    if (!xml.writeTo(file))
        return {};

    return file.getFullPathName();
}

void PluginProcessor::saveFactorySelection()
{
    settings.factoryKickModule = juce::String(factorySelection.kickModule);
    settings.factorySnareModule = juce::String(factorySelection.snareModule);
    settings.factoryCymbalsModule = juce::String(factorySelection.cymbalsModule);
    settings.factoryTomModules.clear();
    for (const auto &id : factorySelection.tomModules)
        settings.factoryTomModules.add(juce::String(id));

    settings.factoryDisabledPieces.clear();
    for (const auto &key : factorySelection.disabled)
        settings.factoryDisabledPieces.add(juce::String(key));
    settings.markDirty();
    settings.saveIfChanged();
}

void PluginProcessor::loadKitImpl(const juce::String &drumkitPath)
{
    lastKitError.clear();

    if (drumkitPath.isEmpty())
        return;

    loadAssembledKit(DrumKit::load(drumkitPath.toStdString()), drumkitPath);
}

void PluginProcessor::loadAssembledKit(DrumKit kit, const juce::String &kitPath)
{
    // Keep the current note map across factory piece swaps. Notes are stored by
    // a stable role ("kick.main", "snare.main", "tom.1", ...), so replacing a
    // Crocell snare with a DRS snare does not move note 38.
    std::map<int, std::string> previousRoles;
    if (currentKit.isFactoryAssembly && audioEngine.getSampler().isKitLoaded())
    {
        for (const auto &[note, instrument] : midiRouter.getMidiMap().noteAssignments())
        {
            const auto role = audioEngine.getSampler().instrumentRole(instrument).toStdString();
            if (!role.empty())
                previousRoles[note] = role;
        }
    }

    const bool factorySwap = kit.isFactoryAssembly && !previousRoles.empty();
    const bool preserveMapPreset = !previousRoles.empty();

    currentKit = std::move(kit);

    if (!currentKit.error.empty())
        lastKitError = juce::String(currentKit.error);
    else if (!currentKit.warnings.empty())
        lastKitError = juce::String(currentKit.warnings.front());

    // Keep the suggested map before the kit is passed to the sampler.
    const auto suggestedMap = currentKit.suggestedMap;

    juce::String error;

    if (!audioEngine.getSampler().loadKit(currentKit, error))
    {
        lastKitError = error;
        DebugLog::instance().logInfo("KIT", "Failed to load kit '" + kitPath + "': " + error);
        audioEngine.getSampler().unloadKit();
        currentKit = {};
        return;
    }

    currentKitPath = kitPath;
    settings.pushRecentKit(kitPath);
    settings.saveIfChanged();
    audioEngine.invalidateParamCache();

    DebugLog::instance().logInfo("KIT",
                                 "Loaded kit '" + kitPath + "' ("
                                     + juce::String(audioEngine.getSampler().numInstruments()) + " instruments)");

    // The audio callback reads the note map while rendering. Rebuild it under
    // the sampler lock so a live loop cannot observe a half-cleared map.
    {
    const juce::ScopedLock mapLock(audioEngine.getSampler().getKitLock());

    // Delegate note mapping to MidiRouter (handles kit midimap, GM fallback, and default assignments)
    if (factorySwap)
    {
        auto &map = midiRouter.getMidiMap();
        map.clearAssignments();

        for (const auto &[note, role] : previousRoles)
        {
            for (int i = 0; i < audioEngine.getSampler().numInstruments(); ++i)
            {
                if (audioEngine.getSampler().instrumentRole(i).toStdString() == role)
                {
                    map.addNote(note, i, false);
                    break;
                }
            }
        }

        // Fill roles that are new in this configuration from the canonical map.
        for (const auto &[note, instrumentName] : currentKit.suggestedMap)
        {
            if (map.instrumentForNote(note) >= 0)
                continue;

            const auto target = juce::String(instrumentName).toLowerCase().removeCharacters(" .-_/\\");
            for (int i = 0; i < audioEngine.getSampler().numInstruments(); ++i)
            {
                const auto candidate =
                    audioEngine.getSampler().instrumentName(i).toLowerCase().removeCharacters(" .-_/\\");
                if (candidate == target)
                {
                    map.addNote(note, i, false);
                    break;
                }
            }
        }

        // Anything still unmapped (for example a module-only articulation)
        // gets the next free note so it remains playable.
        for (int i = 0; i < audioEngine.getSampler().numInstruments(); ++i)
        {
            if (map.noteForInstrument(i) >= 0)
                continue;

            for (int note = 35; note <= 81; ++note)
            {
                if (map.instrumentForNote(note) < 0)
                {
                    map.addNote(note, i, false);
                    break;
                }
            }
        }
    }
    else
    {
        // A normal kit may have left stale assignments behind. Factory maps are
        // rebuilt from scratch the first time a configuration is loaded.
        if (currentKit.isFactoryAssembly)
            midiRouter.getMidiMap().clearAssignments();
        midiRouter.setupNoteMappingFromKit(currentKit, audioEngine.getSampler());
    }

    // Preserve the user's selected MIDI map preset (e.g. "Custom" or e-drum preset) across restarts / kit switches
    if (!preserveMapPreset && settings.lastMapPreset.isNotEmpty())
    {
        for (const auto &preset : MidiMap::availablePresets())
        {
            if (preset.name == settings.lastMapPreset)
            {
                midiRouter.applyMapPreset(settings.lastMapPreset, audioEngine.getSampler());
                break;
            }
        }
    }
    } // mapLock

    // A kit is present again, so the virtual MIDI Thru map no longer applies.
    rebuildMidiThruMap();

    // Reset per-instrument controls for the new kit.
    audioEngine.getSampler().resetInstrumentParams();

    for (int i = 0; i < maxSupportedInstruments; ++i)
    {
        float levelNorm = 0.5f; // default 1.0f (0.5 * 2.0f)
        float panNorm = 0.5f;   // default 0.0f (0.5 * 2.0f - 1.0f)
        int busIdx = (i < audioEngine.getSampler().numInstruments()) ? audioEngine.getSampler().getInstrumentBus(i)
                                                                     : std::min(i, 15);

        if (currentKit.isNativeGlorpKit && i < static_cast<int>(currentKit.instruments.size()))
        {
            const auto &inst = currentKit.instruments[static_cast<size_t>(i)];
            busIdx = std::clamp(inst.outputBus, 0, config::MAX_OUTPUT_BUSES - 1);

            auto itL = currentKit.factoryInstrumentLevels.find(inst.logicalName);
            if (itL == currentKit.factoryInstrumentLevels.end())
                itL = currentKit.factoryInstrumentLevels.find(inst.name);
            if (itL != currentKit.factoryInstrumentLevels.end())
                levelNorm = std::clamp(itL->second / 2.0f, 0.0f, 1.0f);

            auto itP = currentKit.factoryInstrumentPans.find(inst.logicalName);
            if (itP == currentKit.factoryInstrumentPans.end())
                itP = currentKit.factoryInstrumentPans.find(inst.name);
            if (itP != currentKit.factoryInstrumentPans.end())
                panNorm = std::clamp((itP->second + 1.0f) * 0.5f, 0.0f, 1.0f);
        }

        if (i < static_cast<int>(parameterManager.instrumentLevelParams.size()))
            parameterManager.instrumentLevelParams[static_cast<size_t>(i)]->setValueNotifyingHost(levelNorm);
        if (i < static_cast<int>(parameterManager.instrumentPanParams.size()))
            parameterManager.instrumentPanParams[static_cast<size_t>(i)]->setValueNotifyingHost(panNorm);
        if (i < static_cast<int>(parameterManager.instrumentPitchParams.size()))
            parameterManager.instrumentPitchParams[static_cast<size_t>(i)]->setValueNotifyingHost(0.5f);
        if (i < static_cast<int>(parameterManager.instrumentDynamicsParams.size()))
            parameterManager.instrumentDynamicsParams[static_cast<size_t>(i)]->setValueNotifyingHost(0.5f);
        if (i < static_cast<int>(parameterManager.instrumentBusParams.size()))
            parameterManager.instrumentBusParams[static_cast<size_t>(i)]->setValueNotifyingHost(busIdx / static_cast<float>(config::MAX_OUTPUT_BUSES - 1));
    }

    listeners.call(&Listener::kitChanged);
}

void PluginProcessor::setMicOutputBus(int micStripIndex, int bus)
{
    bus = juce::jlimit(0, config::MAX_OUTPUT_BUSES - 1, bus);

    if (micStripIndex < 0 || micStripIndex >= audioEngine.getSampler().numMicStrips())
        return;

    audioEngine.getSampler().setMicOutputBus(micStripIndex, bus);

    const auto micName = audioEngine.getSampler().micStripName(micStripIndex);
    bool changed = false;

    for (int i = 0; i < audioEngine.getSampler().numInstruments(); ++i)
    {
        if (!micMatchesInstrument(micName, audioEngine.getSampler().instrumentName(i)))
            continue;

        audioEngine.getSampler().setInstrumentBus(i, bus);

        if (i < static_cast<int>(parameterManager.instrumentBusParams.size()))
            parameterManager.instrumentBusParams[static_cast<size_t>(i)]->setValueNotifyingHost(
                static_cast<float>(bus) / static_cast<float>(config::MAX_OUTPUT_BUSES - 1));

        changed = true;
    }

    if (changed)
        listeners.call(&Listener::busRoutingChanged);
}

void PluginProcessor::setInstrumentOutputBus(int instrumentIndex, int bus)
{
    bus = juce::jlimit(0, config::MAX_OUTPUT_BUSES - 1, bus);

    if (instrumentIndex < 0 || instrumentIndex >= audioEngine.getSampler().numInstruments())
        return;

    audioEngine.getSampler().setInstrumentBus(instrumentIndex, bus);

    if (instrumentIndex < static_cast<int>(parameterManager.instrumentBusParams.size()))
        parameterManager.instrumentBusParams[static_cast<size_t>(instrumentIndex)]->setValueNotifyingHost(
            static_cast<float>(bus) / static_cast<float>(config::MAX_OUTPUT_BUSES - 1));

    const auto instrumentName = audioEngine.getSampler().instrumentName(instrumentIndex);

    for (int i = 0; i < audioEngine.getSampler().numMicStrips(); ++i)
        if (micMatchesInstrument(audioEngine.getSampler().micStripName(i), instrumentName))
            audioEngine.getSampler().setMicOutputBus(i, bus);

    listeners.call(&Listener::busRoutingChanged);
}

void PluginProcessor::applyMapPreset(const juce::String &presetName)
{
    midiRouter.applyMapPreset(presetName, audioEngine.getSampler());

    DebugLog::instance().logInfo("MIDI",
                                 "Applied map preset '" + presetName + "' (mapped notes="
                                     + juce::String(static_cast<int>(midiRouter.getMidiMap().noteAssignments().size()))
                                     + ")");

    settings.lastMapPreset = presetName;
    settings.markDirty();
    settings.saveIfChanged();
    notifyParametersChanged();
}

namespace
{
juce::String canonicalNoteName(const juce::String &name)
{
    return name.toLowerCase().removeCharacters(" _-");
}

int destinationNoteFor(const juce::String &sourceName, const std::map<juce::String, int> &destination)
{
    const auto key = canonicalNoteName(sourceName);
    const auto exact = destination.find(key);
    if (exact != destination.end())
        return exact->second;

    // Names that differ between GM-style maps and drum-module maps.
    static const std::pair<const char *, const char *> aliases[] = {
        {"crash", "crash1"},
        {"crash1", "crash"},
        {"hightom", "tom1"},
        {"lowfloortom", "tom4"},
        {"lowtom", "tom4"},
        {"midtom", "tom2"},
        {"floortom", "floortom"},
    };

    for (const auto &[from, to] : aliases)
    {
        if (key == from)
        {
            const auto it = destination.find(to);
            if (it != destination.end())
                return it->second;
        }
    }

    return -1;
}
} // namespace

void PluginProcessor::rebuildMidiThruMap()
{
    for (auto &entry : midiThruMap)
        entry.store(0, std::memory_order_relaxed);

    const auto presets = MidiMap::availablePresets();

    auto findPreset = [&](const juce::String &name) -> const MapPreset *
    {
        for (const auto &preset : presets)
            if (preset.name.equalsIgnoreCase(name))
                return &preset;
        return nullptr;
    };

    const MapPreset *source = findPreset(settings.midiSourceProfile);
    if (source == nullptr)
        source = findPreset("General MIDI (extended)");
    if (source == nullptr && !presets.empty())
        source = &presets.front();

    const MapPreset *destination = findPreset(midiThruDestination);
    if (destination == nullptr)
        destination = findPreset("General MIDI (extended)");
    if (destination == nullptr && !presets.empty())
        destination = &presets.front();

    if (source == nullptr || destination == nullptr)
        return;

    const auto resolvePreset = [](const MapPreset &preset, MapPreset &out)
    {
        out = preset;
        if (preset.fileName.isEmpty())
            return true;

        juce::String error;
        return MidiMap::loadPresetFile(juce::File(preset.fileName), out, error);
    };

    MapPreset sourceData;
    MapPreset destinationData;
    if (!resolvePreset(*source, sourceData) || !resolvePreset(*destination, destinationData))
        return;

    std::map<juce::String, int> destinationNotes;
    for (const auto &[note, name] : destinationData.noteToInstrumentName)
    {
        const auto key = canonicalNoteName(name);
        const auto it = destinationNotes.find(key);
        if (it == destinationNotes.end() || note < it->second)
            destinationNotes[key] = note;
    }

    for (const auto &[note, name] : sourceData.noteToInstrumentName)
    {
        if (note < 0 || note > 127)
            continue;

        const int destNote = destinationNoteFor(name, destinationNotes);
        midiThruMap[static_cast<size_t>(note)].store(destNote >= 0 ? destNote + 1 : 0,
                                                     std::memory_order_relaxed);
    }

    // With no sample kit, give the MIDI editor a real map to display: the
    // destination profile is what the downstream instrument expects. Without
    // this the page has zero rows and the host receives no note names.
    if (midiThruEnabled.load(std::memory_order_relaxed)
        && audioEngine.getSampler().numInstruments() == 0)
    {
        std::vector<juce::String> names;
        std::set<juce::String> seen;
        for (const auto &[note, name] : destinationData.noteToInstrumentName)
        {
            juce::ignoreUnused(note);
            if (seen.insert(name).second)
                names.push_back(name);
        }

        midiThruVirtualInstrumentNames = names;
        if (!names.empty())
            getMidiMap().applyPreset(destinationData, names);
    }
    else
    {
        midiThruVirtualInstrumentNames.clear();
    }
}

int PluginProcessor::getMidiMapInstrumentCount() const noexcept
{
    const int kitCount = audioEngine.getSampler().numInstruments();
    if (kitCount > 0)
        return kitCount;
    return static_cast<int>(midiThruVirtualInstrumentNames.size());
}

juce::String PluginProcessor::getMidiMapInstrumentName(int index) const
{
    const int kitCount = audioEngine.getSampler().numInstruments();
    if (index >= 0 && index < kitCount)
        return audioEngine.getSampler().instrumentName(index);
    if (index >= 0 && index < static_cast<int>(midiThruVirtualInstrumentNames.size()))
        return midiThruVirtualInstrumentNames[static_cast<size_t>(index)];
    return {};
}

std::vector<juce::String> PluginProcessor::getMidiMapInstrumentNames() const
{
    std::vector<juce::String> names;
    const int kitCount = audioEngine.getSampler().numInstruments();
    if (kitCount > 0)
    {
        names.reserve(static_cast<size_t>(kitCount));
        for (int i = 0; i < kitCount; ++i)
            names.push_back(audioEngine.getSampler().instrumentName(i));
        return names;
    }

    return midiThruVirtualInstrumentNames;
}

int PluginProcessor::getMidiThruMappedNote(int sourceNote) const noexcept
{
    if (sourceNote < 0 || sourceNote > 127)
        return -1;

    const int mapped = midiThruMap[static_cast<size_t>(sourceNote)].load(std::memory_order_relaxed);
    return mapped > 0 ? mapped - 1 : -1;
}

void PluginProcessor::queueMidiThruNote(int note, float velocity, bool noteOn, int channel)
{
    if (note < 0 || note > 127
        || midiThruSampleRate.load(std::memory_order_relaxed) <= 0.0)
        return;

    const int midiChannel = juce::jlimit(1, 16, channel);
    auto message = noteOn ? juce::MidiMessage::noteOn(midiChannel, note, juce::jlimit(0.0f, 1.0f, velocity))
                          : juce::MidiMessage::noteOff(midiChannel, note);
    message.setTimeStamp(juce::Time::getMillisecondCounterHiRes() * 0.001);
    midiThruCollector.addMessageToQueue(message);
}

void PluginProcessor::queueMidiThruAllNotesOff()
{
    if (midiThruSampleRate.load(std::memory_order_relaxed) <= 0.0)
        return;

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

    for (int channel = 1; channel <= 16; ++channel)
    {
        auto message = juce::MidiMessage::allNotesOff(channel);
        message.setTimeStamp(now);
        midiThruCollector.addMessageToQueue(message);
    }
}

void PluginProcessor::setMidiThruEnabled(bool enabled)
{
    midiThruEnabled.store(enabled, std::memory_order_relaxed);
    settings.midiThruEnabled = enabled;
    settings.markDirty();
    settings.saveIfChanged();

    if (!enabled)
    {
        midiThruVirtualInstrumentNames.clear();
        if (midiThruSampleRate.load(std::memory_order_relaxed) > 0.0)
            midiThruCollector.reset(midiThruSampleRate.load(std::memory_order_relaxed));
    }

    rebuildMidiThruMap();
    notifyParametersChanged();
}

void PluginProcessor::setMidiThruDestination(const juce::String &presetName)
{
    midiThruDestination = presetName;
    settings.midiThruDestination = presetName;
    settings.markDirty();
    settings.saveIfChanged();
    rebuildMidiThruMap();
}

void PluginProcessor::closeKit()
{
    audioEngine.getSampler().unloadKit();
    currentKit = {};
    currentKitPath.clear();
    rebuildMidiThruMap();
    notifyParametersChanged();
}

juce::String PluginProcessor::saveCustomMapPreset(const juce::String &presetName)
{
    auto trimmed = presetName.trim();
    if (trimmed.isEmpty())
        trimmed = "Custom";

    const juce::String canonicalName = trimmed.equalsIgnoreCase("Custom") ? juce::String("Custom") : trimmed;

    const auto names = getMidiMapInstrumentNames();

    juce::File savedFile;
    if (!getMidiMap().saveUserPreset(canonicalName, names, &savedFile))
        return {};

    DebugLog::instance().logInfo("MIDI", "Saved map preset '" + canonicalName + "' -> " + savedFile.getFullPathName());

    settings.lastMapPreset = canonicalName;
    settings.markDirty();
    settings.saveIfChanged();
    notifyParametersChanged();
    return savedFile.getFullPathName();
}

juce::String PluginProcessor::suggestedPresetSaveName() const
{
    const auto &last = settings.lastMapPreset;
    if (last.isEmpty() || last.equalsIgnoreCase("Custom"))
        return "My Pad Map";

    for (const auto &p : MidiMap::availablePresets())
    {
        if (p.name == last && p.isBuiltIn)
            return "My Pad Map";
    }

    return last;
}

void PluginProcessor::notifyParametersChanged()
{
    listeners.call(&Listener::parametersChanged);
}

//==============================================================================
void PluginProcessor::setControlValue(const juce::String &controlId, float normalised)
{
    parameterManager.setMasterParameterValue(controlId, normalised);

    int index = 0;
    juce::String field;

    if (parameterManager.parseControlId(controlId, index, field))
        parameterManager.setInstrumentParameterValue(index, field, normalised);
}

void PluginProcessor::drainControlQueue()
{
    parameterManager.drainControlQueue();
}

//==============================================================================
void PluginProcessor::getStateInformation(juce::MemoryBlock &destination)
{
    juce::XmlElement state("SuiteDrumsGlorpState");
    state.setAttribute("version", 1);
    state.setAttribute("kit", currentKitPath);
    state.setAttribute("hiHatMode", static_cast<int>(audioEngine.getSampler().getHiHatMode()));
    state.setAttribute("outputMode", static_cast<int>(audioEngine.getSampler().getOutputMode()));

    // Project state must carry the factory piece selection. Settings are a
    // user default, not a song setting; without this, reopening a project after
    // changing the global selection would load different shells and cymbals.
    if (currentKit.isFactoryAssembly)
    {
        if (auto *factory = state.createNewChildElement("FactorySelection"))
        {
            factory->setAttribute("kick", juce::String(factorySelection.kickModule));
            factory->setAttribute("snare", juce::String(factorySelection.snareModule));
            factory->setAttribute("cymbals", juce::String(factorySelection.cymbalsModule));
            for (int i = 0; i < factory::tomSlots; ++i)
            {
                auto *tom = factory->createNewChildElement("tom");
                tom->setAttribute("slot", i);
                tom->setAttribute("module",
                                  juce::String(factorySelection.tomModules[static_cast<size_t>(i)]));
            }
            for (const auto &key : factorySelection.disabled)
            {
                auto *piece = factory->createNewChildElement("disabled");
                piece->setAttribute("key", juce::String(key));
            }
        }
    }

    const auto mixerPreset = audioEngine.getSampler().getCurrentMixerPreset("CurrentMix");
    if (auto mixerXml = juce::XmlDocument::parse(mixerPreset.toXmlString()))
    {
        mixerXml->setTagName("MixerState");
        state.addChildElement(mixerXml.release());
    }

    if (auto *buses = state.createNewChildElement("FactoryBuses"))
    {
        for (int b = 0; b < audioEngine.getSampler().numFactoryBuses(); ++b)
        {
            const auto p = audioEngine.getSampler().getFactoryBusParams(b);
            auto *node = buses->createNewChildElement("Bus");
            node->setAttribute("index", b);
            node->setAttribute("level", static_cast<double>(p.level));
            node->setAttribute("pan", static_cast<double>(p.pan));
            node->setAttribute("mute", p.mute ? 1 : 0);
            node->setAttribute("solo", p.solo ? 1 : 0);
        }
    }

    if (auto *racks = state.createNewChildElement("InsertRacks"))
    {
        auto addRack = [&](bool bus, int channel)
        {
            auto *rack = racks->createNewChildElement("Rack");
            rack->setAttribute("bus", bus ? 1 : 0);
            rack->setAttribute("channel", channel);
            for (int slot = 0; slot < Sampler::insertSlots; ++slot)
            {
                const auto s = audioEngine.getSampler().getInsertState(bus, channel, slot);
                if (s.type == InsertType::none)
                    continue;
                auto *node = rack->createNewChildElement("Slot");
                node->setAttribute("index", slot);
                node->setAttribute("type", static_cast<int>(s.type));
                node->setAttribute("bypass", s.bypass ? 1 : 0);
                const int valueCount = insertParamCount(s.type);
                node->setAttribute("count", valueCount);
                for (int v = 0; v < valueCount; ++v)
                    node->setAttribute("v" + juce::String(v), static_cast<double>(s.values[static_cast<size_t>(v)]));
            }
        };

        for (int b = 0; b < audioEngine.getSampler().numFactoryBuses(); ++b)
            addRack(true, b);
        addRack(true, 5); // Mix bus
        for (int ch = 0; ch < audioEngine.getSampler().numMicStrips(); ++ch)
            addRack(false, ch);
    }

    audioEngine.getSampler().getBleedMatrix().writeXml(state);

    auto *parameters = state.createNewChildElement("Parameters");

    for (const auto *parameter : getParameters())
    {
        if (auto *pWithId = dynamic_cast<const juce::AudioProcessorParameterWithID *>(parameter))
        {
            auto *p = parameters->createNewChildElement("P");
            p->setAttribute("id", pWithId->paramID);
            p->setAttribute("v", parameter->getValue());
        }
    }

    auto *curves = state.createNewChildElement("VelocityCurves");

    for (int i = 0; i < audioEngine.getSampler().numInstruments(); ++i)
    {
        const auto params = audioEngine.getSampler().getInstrumentParams(i);

        if (!params.useCustomVelocityCurve)
            continue;

        auto *curve = curves->createNewChildElement("curve");
        curve->setAttribute("instrument", i);

        for (size_t point = 0; point < params.customVelocityCurve.size(); ++point)
            curve->setAttribute("p" + juce::String(static_cast<int>(point)),
                                static_cast<double>(params.customVelocityCurve[point]));
    }

    auto *tweaks = state.createNewChildElement("InstrumentTweaks");

    for (int i = 0; i < audioEngine.getSampler().numInstruments(); ++i)
    {
        const auto params = audioEngine.getSampler().getInstrumentParams(i);

        if (std::abs(params.attackAmount) <= 0.001f && params.attackMs <= 0.001f && params.damping <= 0.001f
            && params.velocityHumanize <= 0.001f && params.timingHumanizeMs <= 0.001f
            && params.retriggerMode == 0 && std::abs(params.tuneSpread) <= 0.001f)
            continue;

        auto *tweak = tweaks->createNewChildElement("instrument");
        tweak->setAttribute("index", i);
        tweak->setAttribute("attackAmount", static_cast<double>(params.attackAmount));
        tweak->setAttribute("attackMs", static_cast<double>(params.attackMs));
        tweak->setAttribute("damping", static_cast<double>(params.damping));
        tweak->setAttribute("velocityHumanize", static_cast<double>(params.velocityHumanize));
        tweak->setAttribute("timingHumanizeMs", static_cast<double>(params.timingHumanizeMs));
        tweak->setAttribute("retriggerMode", params.retriggerMode);
        tweak->setAttribute("tuneSpread", static_cast<double>(params.tuneSpread));
    }

    if (auto *map = getMidiMap().exportXml())
    {
        map->setTagName("MidiMap");
        state.addChildElement(map);
    }

    if (auto *layers = state.createNewChildElement("UserLayers"))
    {
        for (int slot = 0; slot < 2; ++slot)
        {
            if (!audioEngine.getSampler().isUserLayerLoaded(slot)
                && !audioEngine.getSampler().isUserLayerMissing(slot))
                continue;

            const auto params = audioEngine.getSampler().getUserLayerParams(slot);
            auto *layer = layers->createNewChildElement("Layer");
            layer->setAttribute("slot", slot);
            layer->setAttribute("path", audioEngine.getSampler().getUserLayerPath(slot));
            layer->setAttribute("blend", static_cast<double>(params.blend));
            layer->setAttribute("attackMs", static_cast<double>(params.attackMs));
            layer->setAttribute("decayMs", static_cast<double>(params.decayMs));
            layer->setAttribute("sustain", static_cast<double>(params.sustain));
            layer->setAttribute("releaseMs", static_cast<double>(params.releaseMs));
            layer->setAttribute("invert", params.polarityInvert ? 1 : 0);
            layer->setAttribute("delayMs", static_cast<double>(params.delayMs));
            layer->setAttribute("trimMs", static_cast<double>(params.trimMs));
            layer->setAttribute("pitchSemitones", static_cast<double>(params.pitchSemitones));
            layer->setAttribute("level", static_cast<double>(params.level));
            layer->setAttribute("pan", static_cast<double>(params.pan));
        }
    }

    copyXmlToBinary(state, destination);
}

void PluginProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    auto xml = getXmlFromBinary(data, sizeInBytes);

    if (xml == nullptr
        || (!xml->hasTagName("SuiteDrumsGlorpState") && !xml->hasTagName("GlorpDrumsState")))
        return;

    auto kitPath = xml->getStringAttribute("kit");

    bool restoredFactory = false;
    factory::Selection restoredSelection;
    if (auto *factory = xml->getChildByName("FactorySelection"))
    {
        restoredFactory = true;
        restoredSelection.kickModule = factory->getStringAttribute("kick", "naked").toStdString();
        restoredSelection.snareModule = factory->getStringAttribute("snare", "naked").toStdString();
        restoredSelection.cymbalsModule = factory->getStringAttribute("cymbals", "naked").toStdString();
        restoredSelection.tomModules = {"", "", "", "", ""};
        for (auto *tom : factory->getChildWithTagNameIterator("tom"))
        {
            const int slot = tom->getIntAttribute("slot", -1);
            if (slot >= 0 && slot < factory::tomSlots)
                restoredSelection.tomModules[static_cast<size_t>(slot)] =
                    tom->getStringAttribute("module").toStdString();
        }
        for (auto *piece : factory->getChildWithTagNameIterator("disabled"))
        {
            const auto key = piece->getStringAttribute("key");
            if (key.isNotEmpty())
                restoredSelection.disabled.insert(key.toStdString());
        }
    }

    struct StoredRackSlot
    {
        int slot = 0;
        InsertType type = InsertType::none;
        bool bypass = false;
        int count = 0;
        bool legacyEq = false;
        std::array<float, maxInsertParams> values {};
    };
    struct StoredRack
    {
        bool bus = false;
        int channel = 0;
        std::vector<StoredRackSlot> slots;
    };
    std::vector<StoredRack> storedRacks;

    if (auto *racks = xml->getChildByName("InsertRacks"))
    {
        for (auto *rackNode : racks->getChildIterator())
        {
            StoredRack rack;
            rack.bus = rackNode->getIntAttribute("bus", 0) != 0;
            rack.channel = rackNode->getIntAttribute("channel", 0);
            for (auto *slotNode : rackNode->getChildIterator())
            {
                StoredRackSlot s;
                s.slot = slotNode->getIntAttribute("index", 0);
                s.type = static_cast<InsertType>(slotNode->getIntAttribute("type", 0));
                s.bypass = slotNode->getIntAttribute("bypass", 0) != 0;
                s.legacyEq = s.type == InsertType::eq && !slotNode->hasAttribute("count");
                s.count = juce::jlimit(0, maxInsertParams,
                                       slotNode->getIntAttribute("count", s.legacyEq ? 6 : insertParamCount(s.type)));
                for (int v = 0; v < s.count; ++v)
                    s.values[static_cast<size_t>(v)] = static_cast<float>(
                        slotNode->getDoubleAttribute("v" + juce::String(v),
                                                     static_cast<double>(insertParamInfo(s.type, v).defaultValue)));
                rack.slots.push_back(s);
            }
            storedRacks.push_back(std::move(rack));
        }
    }

    struct StoredBus
    {
        int index = 0;
        MicStripParams params;
    };
    std::vector<StoredBus> storedBuses;
    if (auto *buses = xml->getChildByName("FactoryBuses"))
    {
        for (auto *busNode : buses->getChildIterator())
        {
            StoredBus b;
            b.index = busNode->getIntAttribute("index", -1);
            b.params.level = static_cast<float>(busNode->getDoubleAttribute("level", 1.0));
            b.params.pan = static_cast<float>(busNode->getDoubleAttribute("pan", 0.0));
            b.params.mute = busNode->getIntAttribute("mute", 0) != 0;
            b.params.solo = busNode->getIntAttribute("solo", 0) != 0;
            if (b.index >= 0)
                storedBuses.push_back(b);
        }
    }

    if (xml->hasAttribute("hiHatMode"))
    {
        const int modeInt = xml->getIntAttribute("hiHatMode", 0);
        audioEngine.getSampler().setHiHatMode(modeInt == 1 ? HiHatMode::discreteNotes : HiHatMode::continuousCC4);
    }

    MixerPreset storedMixer;
    bool hasStoredMixer = false;

    if (auto *mixerXml = xml->getChildByName("MixerState"))
        hasStoredMixer = MixerPreset::fromXmlString(mixerXml->toString(), storedMixer);

    audioEngine.getSampler().getBleedMatrix().readXml(*xml);

    if (auto *parameters = xml->getChildByName("Parameters"))
    {
        for (auto *p : parameters->getChildIterator())
        {
            const auto id = p->getStringAttribute("id");

            if (auto *parameter = findParameter(id))
                parameter->setValueNotifyingHost(
                    juce::jlimit(0.0f, 1.0f, static_cast<float>(p->getDoubleAttribute("v", 0.0))));
        }
    }

    struct StoredCurve
    {
        int instrument = -1;
        std::array<float, 8> points {};
    };

    std::vector<StoredCurve> storedCurves;

    if (auto *curves = xml->getChildByName("VelocityCurves"))
    {
        for (auto *curve : curves->getChildIterator())
        {
            StoredCurve stored;
            stored.instrument = curve->getIntAttribute("instrument", -1);

            if (stored.instrument < 0)
                continue;

            for (size_t point = 0; point < stored.points.size(); ++point)
                stored.points[point] = static_cast<float>(
                    curve->getDoubleAttribute("p" + juce::String(static_cast<int>(point)), 0.0));

            storedCurves.push_back(stored);
        }
    }

    if (restoredFactory)
    {
        factorySelection = restoredSelection;
        saveFactorySelection();
    }

    if ((kitPath.isNotEmpty() && kitPath != currentKitPath) || restoredFactory)
    {
        if (restoredFactory || kitPath == juce::String(factory::baseKitPath()))
            loadFactoryKit();
        else
            loadKit(kitPath);
        if (auto *map = xml->getChildByName("MidiMap"))
            getMidiMap().importXml(*map);
        listeners.call(&Listener::kitChanged);
        listeners.call(&Listener::parametersChanged);
    }
    else
    {
        if (auto *map = xml->getChildByName("MidiMap"))
            getMidiMap().importXml(*map);
        listeners.call(&Listener::kitChanged);
        listeners.call(&Listener::parametersChanged);
    }

    audioEngine.getSampler().setOutputMode(
        static_cast<OutputMode>(xml->getIntAttribute("outputMode", 0)));

    for (const auto &bus : storedBuses)
    {
        if (bus.index >= 0 && bus.index < audioEngine.getSampler().numFactoryBuses())
            audioEngine.getSampler().setFactoryBusParams(bus.index, bus.params);
    }

    for (const auto &rack : storedRacks)
    {
        for (const auto &s : rack.slots)
        {
            if (s.slot < 0 || s.slot >= Sampler::insertSlots)
                continue;
            audioEngine.getSampler().setInsertType(rack.bus, rack.channel, s.slot, s.type);
            audioEngine.getSampler().setInsertBypass(rack.bus, rack.channel, s.slot, s.bypass);

            if (s.legacyEq)
            {
                // Old three-band EQ state: LOW, MID, MID FREQ, HIGH, HPF, LPF.
                const float low = s.values[0];
                const float mid = s.values[1];
                const float midFreq = s.values[2];
                const float high = s.values[3];
                const float hpf = s.values[4];
                const float lpf = s.values[5];

                auto setValue = [&](int param, float value)
                {
                    audioEngine.getSampler().setInsertValue(rack.bus, rack.channel, s.slot, param, value);
                };

                setValue(eqParamFreq(0), juce::jlimit(20.0f, 300.0f, hpf));
                setValue(eqParamGain(1), juce::jlimit(-18.0f, 18.0f, low));
                setValue(eqParamFreq(3), juce::jlimit(20.0f, 20000.0f, midFreq));
                setValue(eqParamGain(3), juce::jlimit(-18.0f, 18.0f, mid));
                setValue(eqParamGain(6), juce::jlimit(-18.0f, 18.0f, high));
                setValue(eqParamFreq(7), juce::jlimit(1000.0f, 20000.0f, lpf));
            }
            else
            {
                for (int v = 0; v < s.count; ++v)
                    audioEngine.getSampler().setInsertValue(rack.bus, rack.channel, s.slot, v,
                                                            s.values[static_cast<size_t>(v)]);
            }
        }
    }

    for (const auto &stored : storedCurves)
    {
        if (stored.instrument >= audioEngine.getSampler().numInstruments())
            continue;

        auto params = audioEngine.getSampler().getInstrumentParams(stored.instrument);
        params.useCustomVelocityCurve = true;
        params.customVelocityCurve = stored.points;
        audioEngine.getSampler().setInstrumentParams(stored.instrument, params);
    }

    if (auto *tweaks = xml->getChildByName("InstrumentTweaks"))
    {
        for (auto *tweak : tweaks->getChildIterator())
        {
            const int index = tweak->getIntAttribute("index", -1);
            if (index < 0 || index >= audioEngine.getSampler().numInstruments())
                continue;

            auto params = audioEngine.getSampler().getInstrumentParams(index);
            const auto legacyAttackMs = static_cast<float>(tweak->getDoubleAttribute("attackMs", 0.0));

            if (tweak->hasAttribute("attackAmount"))
            {
                params.attackAmount = static_cast<float>(tweak->getDoubleAttribute("attackAmount", 0.0));
                params.attackMs = 0.0f;
            }
            else
            {
                // Alpha 37 exposed a fade-in attack as attackMs. Map it to the
                // new bipolar control as a softened attack instead of leaving a
                // hidden fade applied to the piece.
                params.attackAmount = juce::jlimit(-1.0f, 1.0f, -legacyAttackMs / 200.0f);
                params.attackMs = 0.0f;
            }

            params.damping = static_cast<float>(tweak->getDoubleAttribute("damping", 0.0));
            params.velocityHumanize = static_cast<float>(tweak->getDoubleAttribute("velocityHumanize", 0.0));
            params.timingHumanizeMs = static_cast<float>(tweak->getDoubleAttribute("timingHumanizeMs", 0.0));
            params.retriggerMode = tweak->getIntAttribute("retriggerMode", 0);
            params.tuneSpread = static_cast<float>(tweak->getDoubleAttribute("tuneSpread", params.tuneSpread));
            audioEngine.getSampler().setInstrumentParams(index, params);
        }
    }

    bool layersRestored = false;

    if (auto *layers = xml->getChildByName("UserLayers"))
    {
        const auto layerDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                  .getChildFile(config::CONFIG_DIR_NAME)
                                  .getChildFile("user_layers");

        for (auto *layer : layers->getChildIterator())
        {
            const int slot = layer->getIntAttribute("slot", -1);
            if (slot < 0 || slot > 1)
                continue;

            auto file = juce::File(layer->getStringAttribute("path"));
            if (!file.existsAsFile())
                file = layerDir.getChildFile(file.getFileName());

            UserLayerParams params;
            params.blend = static_cast<float>(layer->getDoubleAttribute("blend", 0.5));
            params.attackMs = static_cast<float>(layer->getDoubleAttribute("attackMs", 0.0));
            params.decayMs = static_cast<float>(layer->getDoubleAttribute("decayMs", 120.0));
            params.sustain = static_cast<float>(layer->getDoubleAttribute("sustain", 1.0));
            params.releaseMs = static_cast<float>(layer->getDoubleAttribute("releaseMs", 80.0));
            params.polarityInvert = layer->getIntAttribute("invert", 0) != 0;
            params.delayMs = static_cast<float>(layer->getDoubleAttribute("delayMs", 0.0));
            params.trimMs = static_cast<float>(layer->getDoubleAttribute("trimMs", 0.0));
            params.pitchSemitones = static_cast<float>(layer->getDoubleAttribute("pitchSemitones", 0.0));
            params.level = static_cast<float>(layer->getDoubleAttribute("level", 1.0));
            params.pan = static_cast<float>(layer->getDoubleAttribute("pan", 0.0));

            if (!file.existsAsFile())
            {
                audioEngine.getSampler().markUserLayerMissing(slot, file.getFullPathName(), params);
                layersRestored = true;
                continue;
            }

            juce::String error;
            if (audioEngine.getSampler().loadUserLayer(slot, file.getFullPathName(), params, error))
                layersRestored = true;
        }
    }

    // Layer strips are appended after the kit mics, so the mixer state has to
    // be applied after the layers are restored to reach their channels.
    if (hasStoredMixer)
        audioEngine.getSampler().applyMixerPreset(storedMixer);

    if (hasStoredMixer || layersRestored)
    {
        listeners.call(&Listener::kitChanged);
        listeners.call(&Listener::parametersChanged);
    }
}

//==============================================================================
juce::AudioProcessorEditor *PluginProcessor::createEditor()
{
    return new PluginEditor(*this);
}

} // namespace glorp

//==============================================================================
// Global filter creator
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new glorp::PluginProcessor();
}