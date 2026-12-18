#include "Editor.h"
#include "Config.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include "DebugLog.h"

#include <cstdlib>
#include <cstring>

namespace glorp
{

namespace
{
class FeelPanel : public juce::Component
{
  public:
    FeelPanel(PluginProcessor &processorIn, int samplerIdxIn)
        : processor(processorIn), samplerIdx(samplerIdxIn)
    {
        const auto p = processor.getSampler().getInstrumentParams(samplerIdx);

        setupSlider(velSlider, "VEL HUMAN", 0.0, 100.0, p.velocityHumanize * 100.0, "%");
        setupSlider(timeSlider, "TIME HUMAN", 0.0, 30.0, p.timingHumanizeMs, "ms");
        setupSlider(tuneSlider, "TUNE SPREAD", 0.0, 0.6, p.tuneSpread, "st");
        tuneSlider.setRange(0.0, 0.6, 0.01);

        globalButton.setButtonText("Apply to whole kit (Global)");
        globalButton.onClick = [this]
        {
            if (!globalButton.getToggleState())
                return;
            auto selected = processor.getSampler().getInstrumentParams(samplerIdx);
            const int count = processor.getSampler().numInstruments();
            for (int i = 0; i < count; ++i)
            {
                auto q = processor.getSampler().getInstrumentParams(i);
                q.velocityHumanize = selected.velocityHumanize;
                q.timingHumanizeMs = selected.timingHumanizeMs;
                q.tuneSpread = selected.tuneSpread;
                q.retriggerMode = selected.retriggerMode;
                processor.getSampler().setInstrumentParams(i, q);
            }
        };

        retriggerBox.addItem("Poly (stack tails)", 1);
        retriggerBox.addItem("Retrigger (fast crossfade)", 2);
        retriggerBox.addItem("Choke previous", 3);
        retriggerBox.setSelectedId(juce::jlimit(1, 3, p.retriggerMode + 1), juce::dontSendNotification);
        retriggerBox.onChange = [this]
        {
            const int mode = juce::jlimit(0, 2, retriggerBox.getSelectedId() - 1);
            applyToTargets([mode](InstrumentParams &q) { q.retriggerMode = mode; });
        };

        addAndMakeVisible(velLabel);
        addAndMakeVisible(timeLabel);
        addAndMakeVisible(tuneLabel);
        addAndMakeVisible(velSlider);
        addAndMakeVisible(timeSlider);
        addAndMakeVisible(tuneSlider);
        addAndMakeVisible(globalButton);
        addAndMakeVisible(retriggerLabel);
        addAndMakeVisible(retriggerBox);
        setSize(360, 260);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(14);
        r.removeFromTop(14); // room for the FEEL / HUMANIZE heading
        auto row = [&](juce::Label &label, juce::Component &control, int h)
        {
            auto line = r.removeFromTop(h);
            label.setBounds(line.removeFromLeft(108));
            control.setBounds(line);
            r.removeFromTop(6);
        };
        row(velLabel, velSlider, 34);
        row(timeLabel, timeSlider, 34);
        row(tuneLabel, tuneSlider, 34);
        row(retriggerLabel, retriggerBox, 28);
        globalButton.setBounds(r.removeFromTop(28));
    }

    void paint(juce::Graphics &g) override
    {
        g.fillAll(juce::Colour(0xff1c1d21));
        g.setColour(juce::Colour(0xffe7e5df));
        g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        g.drawText("FEEL / HUMANIZE", 14, 4, getWidth() - 28, 22, juce::Justification::left);
    }

  private:
    void setupSlider(juce::Slider &slider, const juce::String &label, double min, double max, double value,
                     const juce::String &suffix)
    {
        juce::ignoreUnused(label, suffix);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 22);
        slider.setRange(min, max, 0.1);
        slider.setValue(value, juce::dontSendNotification);
        slider.onValueChange = [this, &slider, suffix] { applySliderChange(slider, suffix); };
    }

    void applySliderChange(juce::Slider &slider, const juce::String &suffix)
    {
        juce::ignoreUnused(suffix);
        if (&slider == &velSlider)
        {
            const float v = static_cast<float>(slider.getValue() / 100.0);
            applyToTargets([v](InstrumentParams &q) { q.velocityHumanize = v; });
        }
        else if (&slider == &timeSlider)
        {
            const float v = static_cast<float>(slider.getValue());
            applyToTargets([v](InstrumentParams &q) { q.timingHumanizeMs = v; });
        }
        else if (&slider == &tuneSlider)
        {
            const float v = static_cast<float>(slider.getValue());
            applyToTargets([v](InstrumentParams &q) { q.tuneSpread = v; });
        }
    }

    template <typename Fn> void applyToTargets(Fn &&fn)
    {
        auto p = processor.getSampler().getInstrumentParams(samplerIdx);
        fn(p);
        processor.getSampler().setInstrumentParams(samplerIdx, p);
        if (!globalButton.getToggleState())
            return;
        const int count = processor.getSampler().numInstruments();
        for (int i = 0; i < count; ++i)
        {
            if (i == samplerIdx)
                continue;
            auto q = processor.getSampler().getInstrumentParams(i);
            fn(q);
            processor.getSampler().setInstrumentParams(i, q);
        }
    }

    PluginProcessor &processor;
    int samplerIdx = 0;
    juce::Label velLabel {"", "VEL HUMAN"}, timeLabel {"", "TIME HUMAN"}, tuneLabel {"", "TUNE SPREAD"},
        retriggerLabel {"", "TAILS"};
    juce::Slider velSlider, timeSlider, tuneSlider;
    juce::ToggleButton globalButton;
    juce::ComboBox retriggerBox;
};
} // namespace

namespace
{
class StudioDeckBackdropComponent : public juce::Component
{
  public:
    std::function<void(juce::Graphics &)> onPaint;
    std::function<void(const juce::MouseEvent &)> onMouseDown;

    void paint(juce::Graphics &g) override
    {
        if (onPaint != nullptr)
            onPaint(g);
    }

    void mouseDown(const juce::MouseEvent &e) override
    {
        if (onMouseDown != nullptr)
            onMouseDown(e);
    }
};
} // namespace


namespace
{
juce::Colour parseAccentColour(const juce::String &text, juce::Colour fallback)
{
    auto hex = text.trim();
    if (hex.isEmpty())
        return fallback;

    if (!hex.startsWithChar('#'))
        hex = "#" + hex;

    // Colour::fromString treats six hex digits as 0xAARRGGBB with zero alpha.
    // Settings store plain #RRGGBB, so expand those to an opaque #FFRRGGBB.
    if (hex.length() == 7)
        hex = "#ff" + hex.substring(1);

    const auto colour = juce::Colour::fromString(hex);
    return colour.getAlpha() > 0 ? colour : fallback;
}
} // namespace

namespace
{
bool isPackNotice(const juce::String &path, const juce::String &base)
{
    const auto lowerBase = base.toLowerCase();
    const auto lowerPath = path.toLowerCase();

    return lowerBase.startsWith("readme") || lowerBase.startsWith("license")
           || lowerBase.startsWith("licence") || lowerBase.startsWith("attribution")
           || lowerBase.startsWith("copying") || lowerBase.startsWith("notice")
           || lowerBase.startsWith("copyright") || lowerBase.startsWith("unlicense")
           || lowerPath.startsWith("licenses/") || lowerPath.contains("/licenses/")
           || lowerPath.startsWith("license/") || lowerPath.contains("/license/");
}

juce::String tarString(const char *field, size_t length)
{
    size_t used = 0;
    while (used < length && field[used] != '\0')
        ++used;
    return juce::String::fromUTF8(field, static_cast<int>(used)).trim();
}

juce::int64 tarNumber(const char *field, size_t length)
{
    const auto *bytes = reinterpret_cast<const unsigned char *>(field);
    if ((bytes[0] & 0x80) != 0)
    {
        // GNU base-256 encoding, used for files and archives larger than the
        // octal field can represent.
        juce::int64 value = 0;
        for (size_t i = 1; i < length; ++i)
            value = (value << 8) | bytes[i];
        return value;
    }

    juce::int64 value = 0;
    for (size_t i = 0; i < length; ++i)
    {
        const char c = field[i];
        if (c == '\0' || c == ' ')
            break;
        if (c < '0' || c > '7')
            continue;
        value = value * 8 + (c - '0');
    }
    return value;
}

bool skipTarBytes(juce::InputStream &input, juce::int64 amount)
{
    if (amount > 0)
        input.skipNextBytes(amount);
    return true;
}

/// Reads a POSIX/GNU tar archive. Small packs use ZIP; the full factory pack
/// exceeds ZIP32 limits, so the builder emits tar for large archives.
bool extractTarPack(const juce::File &pack,
                    const juce::File &kitsDir,
                    const juce::File &docsDir,
                    juce::String &packManifest,
                    int &extracted,
                    juce::String &error,
                    const std::function<void(double, const juce::String &)> &progress)
{
    juce::FileInputStream input(pack);
    if (!input.openedOk())
    {
        error = "Could not open the pack archive.";
        return false;
    }

    const auto totalBytes = std::max<juce::int64>(1, pack.getSize());
    const auto report = [&](const juce::String &label)
    {
        if (progress)
            progress(juce::jlimit(0.0, 1.0, static_cast<double>(input.getPosition()) / static_cast<double>(totalBytes)),
                     label);
    };

    char header[512];
    juce::String longName;
    juce::HeapBlock<char> buffer(1 << 20);

    while (true)
    {
        const int headerBytes = input.read(header, static_cast<int>(sizeof(header)));
        if (headerBytes == 0)
            break;
        if (headerBytes != static_cast<int>(sizeof(header)))
        {
            error = "The pack archive is truncated.";
            return false;
        }

        bool allZero = true;
        for (char c : header)
            if (c != 0)
            {
                allZero = false;
                break;
            }
        if (allZero)
            break;

        if (std::memcmp(header + 257, "ustar", 5) != 0)
        {
            error = "This file is not a supported Suite pack archive.";
            return false;
        }

        const char type = header[156];
        const juce::int64 size = tarNumber(header + 124, 12);
        const auto paddedSize = (size + 511) / 512 * 512;

        if (type == 'L' || type == 'x' || type == 'g')
        {
            // GNU long name or PAX extended header. The name gets used by the
            // following regular entry.
            if (size > 0 && size < 1024 * 1024)
            {
                juce::MemoryBlock data(static_cast<size_t>(size));
                if (input.read(data.getData(), static_cast<int>(size)) != static_cast<int>(size))
                {
                    error = "The pack archive is truncated.";
                    return false;
                }

                if (type == 'L')
                    longName = juce::String::fromUTF8(static_cast<const char *>(data.getData()),
                                                      static_cast<int>(size)).trim();
                else if (type == 'x')
                {
                    for (const auto &line : juce::StringArray::fromLines(
                             juce::String::fromUTF8(static_cast<const char *>(data.getData()),
                                                    static_cast<int>(size))))
                        if (line.startsWith("path="))
                            longName = line.fromFirstOccurrenceOf("=", false, false);
                }
            }

            if (!skipTarBytes(input, paddedSize - size))
                break;
            continue;
        }

        juce::String name = longName.isNotEmpty() ? longName : tarString(header, 100);
        longName.clear();

        if (type == '0' || type == '\0')
        {
            const auto base = juce::File(name).getFileName();
            const bool isManifest = base.equalsIgnoreCase("pack.txt");
            const bool isKit = base.endsWithIgnoreCase(".glorpkit");
            const bool isDoc = isPackNotice(name, base);

            if (isManifest)
            {
                if (size > 1024 * 1024)
                {
                    if (!skipTarBytes(input, paddedSize))
                        break;
                    continue;
                }

                juce::MemoryBlock data(static_cast<size_t>(size));
                if (input.read(data.getData(), static_cast<int>(size)) != static_cast<int>(size))
                {
                    error = "The pack archive is truncated.";
                    return false;
                }
                packManifest = juce::String::fromUTF8(static_cast<const char *>(data.getData()),
                                                      static_cast<int>(size));
                report("Reading pack manifest");
            }
            else if (isKit || isDoc)
            {
                if (isDoc && !docsDir.createDirectory())
                {
                    error = "Could not create the pack documentation folder: "
                            + docsDir.getFullPathName();
                    return false;
                }

                const auto target = isDoc ? docsDir.getChildFile(base) : kitsDir.getChildFile(base);
                const auto temp = target.getSiblingFile(target.getFileName() + ".part");
                temp.deleteFile();

                auto output = std::make_unique<juce::FileOutputStream>(temp);
                if (!output->openedOk())
                {
                    error = "Could not write " + temp.getFullPathName();
                    return false;
                }

                juce::int64 remaining = size;
                while (remaining > 0)
                {
                    const juce::int64 chunkLimit = 1 << 20;
                    const int chunk = static_cast<int>(remaining < chunkLimit ? remaining : chunkLimit);
                    const int got = input.read(buffer.getData(), chunk);
                    if (got <= 0)
                    {
                        output.reset();
                        temp.deleteFile();
                        error = "The pack archive is truncated.";
                        return false;
                    }
                    if (!output->write(buffer.getData(), static_cast<size_t>(got)))
                    {
                        output.reset();
                        temp.deleteFile();
                        error = "Could not write " + temp.getFullPathName();
                        return false;
                    }
                    remaining -= got;
                    report("Extracting " + base);
                }
                output->flush();
                output.reset();

                if (target.getSize() > 0)
                    target.deleteFile();
                if (!temp.moveFileTo(target))
                {
                    temp.deleteFile();
                    error = "Could not install " + target.getFullPathName();
                    return false;
                }

                if (isKit)
                {
                    if (target.getSize() <= 0)
                    {
                        target.deleteFile();
                        error = "The pack contains an empty kit archive: " + base;
                        return false;
                    }
                    ++extracted;
                }
            }
            else if (!skipTarBytes(input, size))
            {
                break;
            }

            if (!skipTarBytes(input, paddedSize - size))
                break;
        }
        else if (!skipTarBytes(input, paddedSize))
        {
            break;
        }
    }

    report("Pack extracted");
    return true;
}
} // namespace

//==============================================================================
class Editor::InstallOverlay : public juce::Component
{
  public:
    explicit InstallOverlay(Editor &ownerIn) : owner(ownerIn)
    {
        juce::ignoreUnused(owner);
        setInterceptsMouseClicks(true, true);
        setAlwaysOnTop(true);

        addAndMakeVisible(okButton);
        addChildComponent(nameEditor);
        addChildComponent(saveButton);
        addChildComponent(cancelButton);

        okButton.setVisible(false);
        saveButton.setVisible(false);
        cancelButton.setVisible(false);

        okButton.onClick = [this] { setVisible(false); };
        saveButton.onClick = [this] { acceptPrompt(); };
        cancelButton.onClick = [this] { cancelPrompt(); };
        nameEditor.onReturnKey = [this] { acceptPrompt(); };
        nameEditor.onEscapeKey = [this] { cancelPrompt(); };
        nameEditor.setMultiLine(false);
        nameEditor.setReturnKeyStartsNewLine(false);
        nameEditor.setSelectAllWhenFocused(true);
    }

    void setTheme(const Theme &newTheme)
    {
        theme = newTheme;

        auto styleButton = [this](juce::TextButton &button)
        {
            button.setColour(juce::TextButton::buttonColourId, theme.panelEdge);
            button.setColour(juce::TextButton::buttonOnColourId, theme.accent);
            button.setColour(juce::TextButton::textColourOffId, theme.ink);
            button.setColour(juce::TextButton::textColourOnId, theme.background);
        };
        styleButton(okButton);
        styleButton(saveButton);
        styleButton(cancelButton);

        nameEditor.setColour(juce::TextEditor::backgroundColourId, theme.trough);
        nameEditor.setColour(juce::TextEditor::textColourId, theme.ink);
        nameEditor.setColour(juce::TextEditor::outlineColourId, theme.panelEdge);
        nameEditor.setColour(juce::TextEditor::focusedOutlineColourId, theme.accent);
        nameEditor.setColour(juce::TextEditor::highlightColourId, theme.accent.withAlpha(0.35f));
        nameEditor.setColour(juce::TextEditor::highlightedTextColourId, theme.ink);
        nameEditor.setFont(uiFont(14.0f));

        repaint();
    }

    void showProgress(const juce::String &newTitle, const juce::String &newStatus, double newProgress)
    {
        mode = Mode::progress;
        title = newTitle;
        status = newStatus;
        progress = juce::jlimit(0.0, 1.0, newProgress);
        onSave = {};
        setPromptControlsVisible(false);
        okButton.setVisible(false);
        setVisible(true);
        toFront(true);
        resized();
        repaint();
    }

    void showResult(bool wasSuccessful, const juce::String &newTitle, const juce::String &message)
    {
        mode = Mode::result;
        title = newTitle;
        status = message;
        successful = wasSuccessful;
        onSave = {};
        setPromptControlsVisible(false);
        okButton.setVisible(true);
        setVisible(true);
        toFront(true);
        resized();
        repaint();
    }

    void showPrompt(const juce::String &newTitle,
                    const juce::String &message,
                    const juce::String &initialText,
                    std::function<void(const juce::String &)> acceptCallback)
    {
        mode = Mode::prompt;
        title = newTitle;
        status = message;
        onSave = std::move(acceptCallback);
        okButton.setVisible(false);
        setPromptControlsVisible(true);
        nameEditor.setText(initialText, juce::dontSendNotification);
        setVisible(true);
        toFront(true);
        resized();
        repaint();
        nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }

    void paint(juce::Graphics &g) override
    {
        g.fillAll(theme.background.withAlpha(0.88f));

        const auto card = cardBounds().toFloat();
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRoundedRectangle(card.translated(0.0f, 5.0f), 14.0f);
        g.setColour(theme.panel);
        g.fillRoundedRectangle(card, 14.0f);
        g.setColour(mode == Mode::result ? (successful ? theme.accent : theme.warning) : theme.panelEdge);
        g.drawRoundedRectangle(card.reduced(0.5f), 14.0f, mode == Mode::result ? 2.0f : 1.0f);

        auto inner = card.reduced(26.0f).toNearestInt();
        g.setColour(theme.ink);
        g.setFont(displayFont(25.0f));
        g.drawFittedText(title, inner.removeFromTop(34), juce::Justification::centredLeft, 1, 0.8f);

        g.setColour(theme.inkSoft);
        g.setFont(uiFont(13.0f));

        if (mode == Mode::prompt)
        {
            g.drawFittedText(status, inner.removeFromTop(58), juce::Justification::topLeft, 3, 0.9f);
            return;
        }

        const int statusHeight = mode == Mode::result ? inner.getHeight() - 46 : inner.getHeight() - 54;
        g.drawFittedText(status,
                         inner.removeFromTop(juce::jmax(20, statusHeight)),
                         juce::Justification::topLeft,
                         mode == Mode::result ? 7 : 5,
                         0.9f);

        if (mode == Mode::result)
        {
            g.setColour(successful ? theme.accent : theme.warning);
            g.setFont(uiFont(11.0f).boldened());
            g.drawText(successful ? "COMPLETE" : "FAILED",
                       inner.removeFromBottom(28),
                       juce::Justification::centredLeft,
                       false);
        }
        else
        {
            auto bar = inner.removeFromBottom(16).toFloat();
            g.setColour(theme.trough);
            g.fillRoundedRectangle(bar, 8.0f);
            if (progress > 0.0)
            {
                g.setColour(theme.accent);
                g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * static_cast<float>(progress)), 8.0f);
            }
            g.setColour(theme.inkSoft);
            g.setFont(uiFont(11.0f).boldened());
            g.drawText(juce::String(juce::roundToInt(progress * 100.0)) + "%",
                       inner.removeFromBottom(18),
                       juce::Justification::centredRight,
                       false);
        }
    }

    void resized() override
    {
        auto card = cardBounds();

        if (mode == Mode::prompt)
        {
            nameEditor.setBounds(card.getX() + 26, card.getY() + 112,
                                 card.getWidth() - 52, 30);
            cancelButton.setBounds(card.getRight() - 196, card.getBottom() - 44, 86, 30);
            saveButton.setBounds(card.getRight() - 104, card.getBottom() - 44, 78, 30);
        }
        else
        {
            okButton.setBounds(card.getRight() - 112, card.getBottom() - 44, 86, 30);
        }
    }

  private:
    enum class Mode
    {
        progress,
        result,
        prompt
    };

    juce::Rectangle<int> cardBounds() const
    {
        const int w = juce::jlimit(360, 560, getWidth() - 80);
        const int h = juce::jlimit(240, 340, getHeight() - 80);
        return getLocalBounds().withSizeKeepingCentre(w, h);
    }

    void setPromptControlsVisible(bool visible)
    {
        nameEditor.setVisible(visible);
        saveButton.setVisible(visible);
        cancelButton.setVisible(visible);
    }

    void acceptPrompt()
    {
        if (mode != Mode::prompt)
            return;

        const auto name = nameEditor.getText().trim();
        if (name.isEmpty())
        {
            status = "Enter a name for this configuration.";
            repaint();
            return;
        }

        auto callback = onSave;
        onSave = {};
        setVisible(false);
        if (callback)
            callback(name);
    }

    void cancelPrompt()
    {
        onSave = {};
        setVisible(false);
    }

    Editor &owner;
    Theme theme = Theme::suite();
    juce::TextButton okButton {"OK"};
    juce::TextButton saveButton {"SAVE"};
    juce::TextButton cancelButton {"CANCEL"};
    juce::TextEditor nameEditor;
    juce::String title {"Installing Suite Pack"};
    juce::String status;
    double progress = 0.0;
    Mode mode = Mode::progress;
    bool successful = true;
    std::function<void(const juce::String &)> onSave;
};

//==============================================================================
class AccentColourPicker : public juce::Component
    , private juce::ChangeListener
{
  public:
    AccentColourPicker(juce::Colour initial, std::function<void(juce::Colour)> callback)
        : selector(juce::ColourSelector::showColourAtTop | juce::ColourSelector::editableColour
                   | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace)
        , onChange(std::move(callback))
    {
        selector.setCurrentColour(initial);
        selector.addChangeListener(this);
        addAndMakeVisible(selector);
        setSize(330, 380);
    }

    ~AccentColourPicker() override { selector.removeChangeListener(this); }

    void changeListenerCallback(juce::ChangeBroadcaster *) override
    {
        if (onChange != nullptr)
            onChange(selector.getCurrentColour());
    }

    void resized() override { selector.setBounds(getLocalBounds()); }

  private:
    juce::ColourSelector selector;
    std::function<void(juce::Colour)> onChange;
};

//==============================================================================
void Editor::MenuButton::paintButton(juce::Graphics &g, bool isHover, bool isDown)
{
    auto b = getLocalBounds().toFloat().reduced(2.0f);

    if (theme.minimalStyle)
    {
        if (active)
        {
            g.setColour(theme.accent);
            g.fillRoundedRectangle(b, 5.0f);
        }
        else if (isHover || isDown)
        {
            g.setColour(isDown ? theme.panelEdge : theme.panel);
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(theme.panelEdge);
            g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);
        }

        g.setFont(displayFont(12.5f));
        g.setColour(active ? juce::Colours::white : (isHover ? theme.ink : theme.inkSoft));
        g.drawFittedText(getButtonText(), b.reduced(4.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
        return;
    }

    if (active || isHover || isDown)
    {
        g.setColour(theme.accent.withAlpha(active ? 0.22f : (isDown ? 0.24f : 0.12f)));
        g.fillRoundedRectangle(b, 4.0f);
        drawSketchRect(g, b, theme.accent, active ? 1.8f : 1.5f, 7);
    }

    g.setFont(displayFont(19.0f));
    g.setColour((active || isHover) ? theme.accent : theme.ink);
    g.drawFittedText(getName(), b.reduced(2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
}

void Editor::InstrumentSelectorButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);

    if (theme.minimalStyle)
    {
        g.setColour(theme.trough);
        g.fillRoundedRectangle(b, 5.0f);
        g.setColour(isHover ? theme.accent : theme.panelEdge);
        g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);

        const float dotRadius = 3.5f;
        g.setColour(theme.accent);
        g.fillEllipse(b.getX() + 10.0f - dotRadius, b.getCentreY() - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);

        juce::Path chevron;
        const float cx = b.getRight() - 12.0f;
        const float cy = b.getCentreY();
        chevron.startNewSubPath(cx - 3.5f, cy - 2.0f);
        chevron.lineTo(cx, cy + 2.0f);
        chevron.lineTo(cx + 3.5f, cy - 2.0f);
        g.setColour(theme.inkSoft);
        g.strokePath(chevron, juce::PathStrokeType(1.5f));

        auto textArea = b.withTrimmedLeft(20.0f).withTrimmedRight(18.0f);
        g.setFont(displayFont(13.5f));
        g.setColour(theme.ink);
        g.drawFittedText(
            currentName.toUpperCase(), textArea.toNearestInt(), juce::Justification::centredLeft, 1, 0.72f);
        return;
    }

    // Inner background
    g.setColour(theme.panel);
    g.fillRoundedRectangle(b, 4.0f);

    // Orange sketched border
    const auto borderCol = theme.accent;
    g.setColour(borderCol);
    drawSketchRect(g, b, borderCol, isHover ? 1.8f : 1.4f, 9);

    // Orange bullet dot
    const float dotRadius = 4.0f;
    const float dotX = b.getX() + 12.0f;
    const float dotY = b.getCentreY();
    g.setColour(borderCol);
    g.fillEllipse(dotX - dotRadius, dotY - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);

    // Down chevron on right
    juce::Path chevron;
    const float cx = b.getRight() - 14.0f;
    const float cy = b.getCentreY();
    chevron.startNewSubPath(cx - 4.0f, cy - 2.0f);
    chevron.lineTo(cx, cy + 2.5f);
    chevron.lineTo(cx + 4.0f, cy - 2.0f);
    g.setColour(borderCol);
    g.strokePath(chevron, juce::PathStrokeType(1.5f));

    // Instrument Name text
    auto textArea = b.withTrimmedLeft(22.0f).withTrimmedRight(20.0f);
    g.setFont(displayFont(16.0f));
    g.setColour(theme.isDark ? theme.accent : (isHover ? borderCol : theme.ink));
    g.drawText(currentName.toUpperCase(), textArea, juce::Justification::centred, true);
}

void Editor::KitSelectorButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);

    if (theme.minimalStyle)
    {
        drawMinimalCard(g, b, theme, 5.0f, isHover ? theme.accent : theme.panelEdge, 1.0f);

        g.setFont(uiFont(10.5f).boldened());
        g.setColour(theme.inkSoft);
        g.drawText("ACTIVE KIT",
                   juce::Rectangle<float>(b.getX() + 12.0f, b.getY(), 72.0f, b.getHeight()),
                   juce::Justification::centredLeft,
                   false);

        juce::Path chevron;
        const float cx = b.getRight() - 14.0f;
        const float cy = b.getCentreY();
        chevron.startNewSubPath(cx - 4.0f, cy - 2.0f);
        chevron.lineTo(cx, cy + 2.5f);
        chevron.lineTo(cx + 4.0f, cy - 2.0f);
        g.setColour(isHover ? theme.accent : theme.inkSoft);
        g.strokePath(chevron, juce::PathStrokeType(1.5f));

        auto textArea = b.withTrimmedLeft(88.0f).withTrimmedRight(28.0f);
        g.setFont(displayFont(13.5f));
        g.setColour(theme.ink);
        g.drawText(currentName.toUpperCase(), textArea, juce::Justification::centred, true);
        return;
    }

    // Inner background
    g.setColour(theme.panel);
    g.fillRoundedRectangle(b, 4.0f);

    // Sketched border with orange hover accent
    const auto borderCol = isHover ? theme.accent : theme.panelEdge;
    drawSketchRect(g, b, borderCol, isHover ? 1.8f : 1.4f, 11);

    // Small comic "KIT:" label on left
    g.setFont(displayFont(12.0f));
    g.setColour(theme.inkSoft);
    g.drawText("KIT:",
               juce::Rectangle<float>(b.getX() + 10.0f, b.getY(), 32.0f, b.getHeight()),
               juce::Justification::centredLeft,
               false);

    // Down chevron on right
    juce::Path chevron;
    const float cx = b.getRight() - 14.0f;
    const float cy = b.getCentreY();
    chevron.startNewSubPath(cx - 4.0f, cy - 2.0f);
    chevron.lineTo(cx, cy + 2.5f);
    chevron.lineTo(cx + 4.0f, cy - 2.0f);
    g.setColour(isHover ? theme.accent : theme.ink);
    g.strokePath(chevron, juce::PathStrokeType(1.5f));

    // Kit title text in center
    auto textArea = b.withTrimmedLeft(44.0f).withTrimmedRight(24.0f);
    g.setFont(displayFont(15.0f));
    g.setColour(isHover ? theme.accent : theme.ink);
    g.drawText(currentName.toUpperCase(), textArea, juce::Justification::centred, true);
}

void Editor::FactoryPiecesButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);

    g.setColour(theme.panel.withAlpha(isHover ? 0.98f : 0.90f));
    g.fillRoundedRectangle(b, 6.0f);
    g.setColour(isHover ? theme.accent : theme.panelEdge);
    g.drawRoundedRectangle(b.reduced(0.5f), 6.0f, isHover ? 1.6f : 1.0f);

    auto textArea = b.withTrimmedLeft(12.0f).withTrimmedRight(26.0f);
    g.setFont(displayFont(12.0f));
    g.setColour(isHover ? theme.accent : theme.ink);
    g.drawText(label, textArea, juce::Justification::centredLeft, false);

    juce::Path chevron;
    const float cx = b.getRight() - 14.0f;
    const float cy = b.getCentreY();
    chevron.startNewSubPath(cx - 4.5f, cy - 2.5f);
    chevron.lineTo(cx, cy + 3.0f);
    chevron.lineTo(cx + 4.5f, cy - 2.5f);
    g.setColour(isHover ? theme.accent : theme.inkSoft);
    g.strokePath(chevron, juce::PathStrokeType(1.7f));
}

void Editor::ShellSourceButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    const auto edge = customSource ? theme.accent.withAlpha(0.85f) : theme.panelEdge;

    g.setColour(theme.panel.withAlpha(isHover ? 0.98f : 0.86f));
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(isHover ? theme.accent : edge);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, isHover ? 1.5f : 1.0f);

    juce::Path chevron;
    const float cx = b.getCentreX();
    const float cy = b.getCentreY();
    chevron.startNewSubPath(cx - 3.5f, cy - 2.0f);
    chevron.lineTo(cx, cy + 2.0f);
    chevron.lineTo(cx + 3.5f, cy - 2.0f);
    g.setColour(isHover ? theme.accent : (customSource ? theme.accent : theme.inkSoft));
    g.strokePath(chevron, juce::PathStrokeType(1.5f));
}

void Editor::OutputBusButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);

    g.setColour(theme.minimalStyle ? theme.trough : theme.panel);
    g.fillRoundedRectangle(b, theme.minimalStyle ? 4.0f : 3.0f);

    const auto borderCol =
        isHover ? theme.accent
                : (theme.minimalStyle ? theme.panelEdge
                                      : (theme.isDark ? theme.panelEdge.withAlpha(0.6f) : juce::Colour(0x66111215)));
    drawSketchRect(g, b, borderCol, 1.0f, 4);

    const juce::String text = "OUT: " + juce::String(currentBus * 2 + 1) + "-" + juce::String(currentBus * 2 + 2)
                              + (currentBus == 0 ? " (MAIN)  ▼" : "  ▼");

    g.setFont(theme.minimalStyle ? uiFont(10.5f).boldened() : displayFont(12.5f));
    g.setColour(isHover ? theme.accent : (theme.minimalStyle ? theme.inkSoft : theme.ink));
    g.drawFittedText(text, b.reduced(3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
}

Editor::ZoneButton::ZoneButton(const juce::String &name, bool active) : juce::Button(name), isActive(active)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void Editor::ZoneButton::setActive(bool active)
{
    if (isActive != active)
    {
        isActive = active;
        repaint();
    }
}

void Editor::ZoneButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);

    if (theme.minimalStyle)
    {
        g.setColour(isActive ? theme.accent : (isHover ? theme.panelEdge.withAlpha(0.45f) : theme.trough));
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(isActive ? theme.accent : (isHover ? theme.accent.withAlpha(0.7f) : theme.panelEdge));
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

        g.setFont(displayFont(11.0f));
        g.setColour(isActive ? juce::Colours::white : (isHover ? theme.ink : theme.inkSoft));
        g.drawFittedText(
            getName().toUpperCase(), b.reduced(4.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.70f);
        return;
    }

    g.setColour(theme.panel);
    g.fillRoundedRectangle(b, 3.0f);

    if (isActive)
    {
        const auto orangeCol = theme.accent;
        drawSketchRect(g, b, orangeCol, isHover ? 1.8f : 1.4f, 5);
        g.setFont(displayFont(13.5f));
        g.setColour(orangeCol);
        g.drawFittedText(getName(), b.reduced(3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
    }
    else
    {
        const auto borderCol =
            isHover ? theme.accent : (theme.isDark ? theme.panelEdge.withAlpha(0.4f) : juce::Colour(0x66111215));
        drawSketchRect(g, b, borderCol, 1.0f, 3);
        g.setFont(displayFont(13.0f));
        g.setColour(isHover ? theme.accent : theme.inkSoft);
        g.drawFittedText(getName(), b.reduced(3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
    }
}

void Editor::LearnButton::setLearning(bool learning)
{
    if (isLearning_ != learning)
    {
        isLearning_ = learning;
        repaint();
    }
}

void Editor::LearnButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);

    if (theme.minimalStyle)
    {
        const auto activeCol = isLearning_ ? theme.accentWarm : (isHover ? theme.accent : theme.trough);
        g.setColour(isLearning_ ? activeCol : (isHover ? theme.accent.withAlpha(0.18f) : theme.trough));
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(isLearning_ ? theme.accentWarm : (isHover ? theme.accent : theme.panelEdge));
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

        g.setFont(displayFont(11.5f));
        g.setColour(isLearning_ ? juce::Colours::white : (isHover ? theme.accent : theme.ink));
        g.drawFittedText(isLearning_ ? "HIT PAD..." : "LEARN",
                         b.reduced(3.0f, 0.0f).toNearestInt(),
                         juce::Justification::centred,
                         1,
                         0.72f);
        return;
    }

    g.setColour(theme.panel);
    g.fillRoundedRectangle(b, 3.0f);

    const auto orangeCol = theme.accent;
    drawSketchRect(g, b, isLearning_ ? orangeCol : (isHover ? orangeCol : theme.panelEdge), isHover ? 1.8f : 1.4f, 7);

    g.setFont(displayFont(14.5f));
    if (isLearning_)
    {
        g.setColour(orangeCol);
        g.drawFittedText("HIT PAD...", b.reduced(2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
    }
    else
    {
        g.setColour(isHover ? orangeCol : (theme.isDark ? theme.accent : theme.ink));
        g.drawFittedText("LEARN", b.reduced(2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
    }
}

void Editor::CurveButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(theme.minimalStyle ? theme.trough : theme.panel);
    g.fillRoundedRectangle(b, theme.minimalStyle ? 4.0f : 3.0f);

    const auto orangeCol = theme.accent;
    drawSketchRect(g,
                   b,
                   isHover ? orangeCol
                           : (theme.minimalStyle
                                  ? theme.panelEdge
                                  : (theme.isDark ? theme.panelEdge.withAlpha(0.6f) : juce::Colour(0xff7a7d7a))),
                   isHover ? 1.5f : 1.0f,
                   6);

    juce::String label = "CURVE: LIN";
    switch (currentCurve)
    {
        case VelocityCurve::logarithmic:
            label = "CURVE: LOG";
            break;
        case VelocityCurve::exponential:
            label = "CURVE: EXP";
            break;
        case VelocityCurve::sCurve:
            label = "CURVE: S-CURV";
            break;
        case VelocityCurve::linear:
        default:
            break;
    }

    g.setFont(theme.minimalStyle ? uiFont(10.5f).boldened() : displayFont(13.5f));
    g.setColour(isHover ? orangeCol : theme.ink);
    g.drawFittedText(label, b.reduced(3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.72f);
}

void Editor::LayerButton::paintButton(juce::Graphics &g, bool isHover, bool /*isDown*/)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    const auto accent = theme.accent;

    g.setColour(open ? accent.withAlpha(0.18f) : (theme.minimalStyle ? theme.trough : theme.panel));
    g.fillRoundedRectangle(b, theme.minimalStyle ? 4.0f : 3.0f);

    drawSketchRect(g,
                   b,
                   (isHover || open) ? accent
                                     : (theme.minimalStyle
                                            ? theme.panelEdge
                                            : (theme.isDark ? theme.panelEdge.withAlpha(0.6f)
                                                            : juce::Colour(0xff7a7d7a))),
                   (isHover || open) ? 1.5f : 1.0f,
                   6);

    auto textArea = b.reduced(3.0f, 0.0f);

    if (loaded || missing)
    {
        const float dotR = 3.0f;
        const float dotX = b.getX() + 9.0f;
        const float dotY = b.getCentreY();
        g.setColour(missing ? theme.warning : accent);
        g.fillEllipse(dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);
        textArea = textArea.withTrimmedLeft(10.0f);
    }

    g.setFont(theme.minimalStyle ? uiFont(10.5f).boldened() : displayFont(13.5f));
    g.setColour(missing ? theme.warning : ((isHover || open || loaded) ? accent : theme.ink));
    g.drawFittedText("LAYER",
                     textArea.toNearestInt(),
                     juce::Justification::centred,
                     1,
                     0.72f);
}

Editor::VelocityCurvePreview::VelocityCurvePreview()
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void Editor::VelocityCurvePreview::mouseDown(const juce::MouseEvent & /*e*/)
{
    if (onClick != nullptr)
        onClick();
}

void Editor::VelocityCurvePreview::paint(juce::Graphics &g)
{
    auto b = getLocalBounds().toFloat().reduced(2.0f);
    const auto ink = theme.ink;

    // Comic drop shadow (light mode only)
    if (!theme.isDark)
    {
        g.setColour(ink.withAlpha(0.35f));
        g.fillRoundedRectangle(b.translated(3.0f, 3.0f), 5.0f);
    }

    // Viewport background
    g.setColour(theme.panel);
    g.fillRoundedRectangle(b, 5.0f);

    // Sketched ink border
    drawSketchRect(g, b, theme.panelEdge, 1.8f, 42);

    // Plot area margins: left for 'out', bottom for 'in'. Short previews get
    // compact horizontal labels so the words never clip.
    const bool tightLabels = b.getHeight() < 58.0f;
    const float labelMarginL = tightLabels ? 24.0f : 18.0f;
    const float labelMarginB = tightLabels ? 11.0f : 16.0f;
    const float padR = tightLabels ? 6.0f : 10.0f;
    const float padT = tightLabels ? 4.0f : 10.0f;

    const auto plotArea = juce::Rectangle<float>(b.getX() + labelMarginL,
                                                 b.getY() + padT,
                                                 std::max(10.0f, b.getWidth() - labelMarginL - padR),
                                                 std::max(10.0f, b.getHeight() - padT - labelMarginB));

    // Graph paper background: trough color
    g.setColour(theme.trough);
    g.fillRect(plotArea);

    // Pencil grid lines at 25%, 50%, 75%
    g.setColour(theme.isDark ? juce::Colour(0x28ffffff) : juce::Colour(0x444b4e54));
    for (int step = 1; step <= 3; ++step)
    {
        const float frac = step * 0.25f;
        const float gx = plotArea.getX() + frac * plotArea.getWidth();
        const float gy = plotArea.getY() + frac * plotArea.getHeight();

        static constexpr float dashLengths[] = {3.0f, 2.0f};
        g.drawDashedLine(juce::Line<float>(gx, plotArea.getY(), gx, plotArea.getBottom()), dashLengths, 2, 0.8f);
        g.drawDashedLine(juce::Line<float>(plotArea.getX(), gy, plotArea.getRight(), gy), dashLengths, 2, 0.8f);
    }

    // Border around plot area
    drawSketchRect(g, plotArea, theme.isDark ? theme.panelEdge.withAlpha(0.6f) : ink, 1.2f, 88);

    // Axis labels: "OUT" on left, "IN" on bottom in comic font
    g.setColour(theme.ink);

    const auto leftLabelArea =
        juce::Rectangle<float>(b.getX() + 2.0f, b.getY() + padT, labelMarginL - 4.0f,
                               juce::jmax(10.0f, b.getHeight() - padT - labelMarginB));

    if (tightLabels)
    {
        g.setFont(displayFont(7.0f));
        g.drawFittedText("OUT", leftLabelArea.toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
    else
    {
        g.setFont(displayFont(9.5f));
        g.drawFittedText("O\nU\nT", leftLabelArea.toNearestInt(), juce::Justification::centred, 3);
    }

    // "IN" centered along bottom
    g.setFont(displayFont(tightLabels ? 7.0f : 9.5f));
    const auto bottomLabelArea =
        juce::Rectangle<float>(plotArea.getX(), plotArea.getBottom() + 1.0f, plotArea.getWidth(), labelMarginB - 2.0f);
    g.drawFittedText("IN", bottomLabelArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);

    // Plot response curve: y = f(x)
    juce::Path curvePath;
    const int numSegments = 48;
    for (int i = 0; i <= numSegments; ++i)
    {
        const float x = static_cast<float>(i) / static_cast<float>(numSegments);
        float y = x;
        switch (currentCurve)
        {
            case VelocityCurve::logarithmic:
                y = std::sqrt(x);
                break;
            case VelocityCurve::exponential:
                y = x * x;
                break;
            case VelocityCurve::sCurve:
                y = x * x * (3.0f - 2.0f * x);
                break;
            case VelocityCurve::linear:
            default:
                y = x;
                break;
        }

        const float px = plotArea.getX() + x * plotArea.getWidth();
        const float py = plotArea.getBottom() - y * plotArea.getHeight();

        if (i == 0)
            curvePath.startNewSubPath(px, py);
        else
            curvePath.lineTo(px, py);
    }

    // Bold comic ink outline under the curve (or clean minimal curve fill)
    if (theme.minimalStyle)
    {
        juce::Path fillPath(curvePath);
        fillPath.lineTo(plotArea.getRight(), plotArea.getBottom());
        fillPath.lineTo(plotArea.getX(), plotArea.getBottom());
        fillPath.closeSubPath();
        g.setColour(theme.accent.withAlpha(0.18f));
        g.fillPath(fillPath);

        g.setColour(theme.accent);
        g.strokePath(curvePath,
                     juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour(theme.isDark ? juce::Colours::black : ink);
        g.strokePath(curvePath,
                     juce::PathStrokeType(3.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Vibrant comic curve stroke
        g.setColour(theme.accent);
        g.strokePath(curvePath,
                     juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Anchor points
    auto drawDot = [&](float xNorm, float yNorm, juce::Colour col)
    {
        const float dotX = plotArea.getX() + xNorm * plotArea.getWidth();
        const float dotY = plotArea.getBottom() - yNorm * plotArea.getHeight();
        if (theme.minimalStyle)
        {
            g.setColour(col);
            g.fillEllipse(dotX - 2.8f, dotY - 2.8f, 5.6f, 5.6f);
            g.setColour(juce::Colours::white.withAlpha(0.85f));
            g.drawEllipse(dotX - 2.8f, dotY - 2.8f, 5.6f, 5.6f, 0.8f);
        }
        else
        {
            g.setColour(theme.isDark ? theme.panelEdge : ink);
            g.fillEllipse(dotX - 3.5f, dotY - 3.5f, 7.0f, 7.0f);
            g.setColour(col);
            g.fillEllipse(dotX - 2.0f, dotY - 2.0f, 4.0f, 4.0f);
        }
    };

    float midY = 0.5f;
    switch (currentCurve)
    {
        case VelocityCurve::logarithmic:
            midY = std::sqrt(0.5f);
            break;
        case VelocityCurve::exponential:
            midY = 0.25f;
            break;
        case VelocityCurve::sCurve:
            midY = 0.5f;
            break;
        case VelocityCurve::linear:
        default:
            midY = 0.5f;
            break;
    }

    drawDot(0.0f, 0.0f, juce::Colour(0xff2ecc71)); // Comic Green origin
    drawDot(0.5f, midY, juce::Colour(0xfff1c40f)); // Comic Yellow midpoint
    drawDot(1.0f, 1.0f, juce::Colour(0xffe74c3c)); // Comic Red peak
}

//==============================================================================
namespace
{
class LayerWaveform : public juce::Component
{
  public:
    void setPeaks(const std::vector<float> &newPeaks, bool hasSample, bool sampleMissing)
    {
        peaks = newPeaks;
        loaded = hasSample;
        missing = sampleMissing;
        repaint();
    }

    void setTheme(const Theme &newTheme)
    {
        theme = newTheme;
        repaint();
    }

    void paint(juce::Graphics &g) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(theme.trough);
        g.fillRoundedRectangle(b, 5.0f);
        drawSketchRect(g, b, theme.panelEdge, 1.0f, 9);

        auto plot = b.reduced(8.0f, 7.0f);

        g.setColour(theme.panelEdge.withAlpha(0.55f));
        g.drawLine(plot.getX(), plot.getCentreY(), plot.getRight(), plot.getCentreY(), 1.0f);

        if (!loaded || peaks.empty())
        {
            g.setFont(uiFont(10.5f).boldened());
            g.setColour(missing ? theme.warning : theme.inkSoft);
            g.drawFittedText(missing ? "SAMPLE MISSING - RELINK" : "NO ONE-SHOT LOADED",
                             plot.toNearestInt(),
                             juce::Justification::centred,
                             1,
                             0.8f);
            return;
        }

        const int n = static_cast<int>(peaks.size());
        const float step = plot.getWidth() / static_cast<float>(juce::jmax(1, n));
        const float barW = juce::jmax(1.4f, step * 0.58f);
        g.setColour(theme.accent);

        for (int i = 0; i < n; ++i)
        {
            const float peak = juce::jlimit(0.0f, 1.0f, peaks[static_cast<size_t>(i)]);
            const float h = juce::jmax(1.0f, peak * plot.getHeight() * 0.48f);
            const float x = plot.getX() + static_cast<float>(i) * step + (step - barW) * 0.5f;
            g.fillRoundedRectangle(x, plot.getCentreY() - h, barW, h * 2.0f, barW * 0.5f);
        }

        g.setColour(theme.accentAlt.withAlpha(0.7f));
        g.drawLine(plot.getX(), plot.getBottom(), plot.getX(), plot.getY(), 1.0f);
    }

  private:
    std::vector<float> peaks;
    bool loaded = false;
    bool missing = false;
    Theme theme = Theme::suite();
};
} // namespace

//==============================================================================
class Editor::LayerDrawer : public juce::Component
    , public juce::FileDragAndDropTarget
{
  public:
    LayerDrawer(PluginProcessor &processorIn)
        : processor(processorIn)
        , loadButton("LOAD WAV")
        , clearButton("CLEAR")
        , invertButton("INVERT")
        , alignButton("ALIGN")
        , playButton("PLAY")
        , kitButton("KIT")
        , bothButton("BOTH")
        , layerButton("LAYER")
        , openMixerButton("OPEN IN MIXER")
        , closeButton("CLOSE")
    {
        addAndMakeVisible(waveform);
        addAndMakeVisible(loadButton);
        addAndMakeVisible(clearButton);
        addAndMakeVisible(invertButton);
        addAndMakeVisible(alignButton);
        addAndMakeVisible(playButton);
        addAndMakeVisible(kitButton);
        addAndMakeVisible(bothButton);
        addAndMakeVisible(layerButton);
        addAndMakeVisible(openMixerButton);
        addAndMakeVisible(closeButton);

        blendKnob = std::make_unique<Knob>("BLEND", 0.0f, 1.0f, 0.5f);
        pitchKnob = std::make_unique<Knob>("PITCH", -24.0f, 24.0f, 0.0f, "st");
        pitchKnob->setBipolar(true);
        pitchKnob->setDoubleClickReturnValue(true, 0.5);
        attackKnob = std::make_unique<Knob>("ATTACK", 0.0f, 200.0f, 0.0f, "ms");
        decayKnob = std::make_unique<Knob>("DECAY", 0.0f, 2000.0f, 120.0f, "ms");
        sustainKnob = std::make_unique<Knob>("SUSTAIN", 0.0f, 1.0f, 1.0f);
        releaseKnob = std::make_unique<Knob>("RELEASE", 0.0f, 2000.0f, 80.0f, "ms");
        delayKnob = std::make_unique<Knob>("DELAY", 0.0f, 20.0f, 0.0f, "ms");
        trimKnob = std::make_unique<Knob>("TRIM", 0.0f, 1000.0f, 0.0f, "ms");

        addAndMakeVisible(*blendKnob);
        addAndMakeVisible(*pitchKnob);
        addAndMakeVisible(*attackKnob);
        addAndMakeVisible(*decayKnob);
        addAndMakeVisible(*sustainKnob);
        addAndMakeVisible(*releaseKnob);
        addAndMakeVisible(*delayKnob);
        addAndMakeVisible(*trimKnob);

        for (auto *knob : {blendKnob.get(), pitchKnob.get(), attackKnob.get(), decayKnob.get(),
                           sustainKnob.get(), releaseKnob.get(), delayKnob.get(), trimKnob.get()})
            knob->onValueChanged = [this](float) { pushParams(); };

        invertButton.setClickingTogglesState(true);
        invertButton.onClick = [this]
        {
            pushParams();
            repaint();
        };

        loadButton.onClick = [this] { loadSample(); };
        clearButton.onClick = [this] { clearSample(); };
        alignButton.onClick = [this] { autoAlign(); };
        playButton.onClick = [this] { triggerPreview(); };
        kitButton.onClick = [this] { setAuditionMode(1); };
        bothButton.onClick = [this] { setAuditionMode(0); };
        layerButton.onClick = [this] { setAuditionMode(2); };
        openMixerButton.onClick = [this]
        {
            if (onOpenInMixer != nullptr)
                onOpenInMixer(processor.getSampler().getUserLayerMicIndex(slot));
        };
        closeButton.onClick = [this]
        {
            if (onClose != nullptr)
                onClose();
        };
    }

    ~LayerDrawer() override = default;

    std::function<void()> onClose;
    std::function<void(int)> onOpenInMixer;
    std::function<void()> onChanged;
    std::function<void()> onPreview;

    void setSlot(int newSlot)
    {
        slot = juce::jlimit(0, 1, newSlot);
        processor.getSampler().setUserLayerAudition(slot, 0);
        statusMessage.clear();
        refresh();
    }

    bool isInterestedInFileDrag(const juce::StringArray &files) override
    {
        for (const auto &f : files)
            if (juce::File(f).hasFileExtension("wav"))
                return true;
        return false;
    }

    void fileDragEnter(const juce::StringArray &, int, int) override
    {
        dragHighlight = true;
        repaint();
    }

    void fileDragExit(const juce::StringArray &) override
    {
        dragHighlight = false;
        repaint();
    }

    void filesDropped(const juce::StringArray &files, int, int) override
    {
        dragHighlight = false;
        repaint();

        for (const auto &f : files)
        {
            const juce::File file(f);
            if (file.hasFileExtension("wav"))
            {
                importSampleFile(file);
                break;
            }
        }
    }

    int getSlot() const noexcept { return slot; }

    void setTheme(const Theme &newTheme)
    {
        theme = newTheme;
        waveform.setTheme(theme);

        for (auto *knob : {blendKnob.get(), attackKnob.get(), decayKnob.get(),
                           sustainKnob.get(), releaseKnob.get(), delayKnob.get(), trimKnob.get()})
            if (knob != nullptr)
                knob->setTheme(theme);

        if (blendKnob != nullptr)
            blendKnob->setAccentColour(theme.accentAlt);
        if (pitchKnob != nullptr)
            pitchKnob->setAccentColour(theme.accent);
        if (attackKnob != nullptr)
            attackKnob->setAccentColour(theme.accentWarm);
        if (decayKnob != nullptr)
            decayKnob->setAccentColour(theme.accentWarm);
        if (sustainKnob != nullptr)
            sustainKnob->setAccentColour(theme.accentWarm);
        if (releaseKnob != nullptr)
            releaseKnob->setAccentColour(theme.accentWarm);
        if (delayKnob != nullptr)
            delayKnob->setAccentColour(theme.accent);
        if (trimKnob != nullptr)
            trimKnob->setAccentColour(theme.accent);

        repaint();
    }

    void refresh()
    {
        if (refreshing)
            return;

        refreshing = true;
        const auto &sampler = processor.getSampler();
        const auto params = sampler.getUserLayerParams(slot);

        blendKnob->setValue(params.blend);
        pitchKnob->setValue(params.pitchSemitones);
        attackKnob->setValue(params.attackMs);
        decayKnob->setValue(params.decayMs);
        sustainKnob->setValue(params.sustain);
        releaseKnob->setValue(params.releaseMs);
        delayKnob->setValue(params.delayMs);
        trimKnob->setValue(params.trimMs);
        invertButton.setToggleState(params.polarityInvert, juce::dontSendNotification);

        sampleLabel = sampler.getUserLayerName(slot);
        const bool loaded = sampler.isUserLayerLoaded(slot);
        const bool missing = sampler.isUserLayerMissing(slot);
        clearButton.setEnabled(loaded || missing);
        alignButton.setEnabled(loaded);
        openMixerButton.setEnabled(loaded || missing);
        loadButton.setButtonText(missing ? "RELINK" : "LOAD WAV");
        bothButton.setEnabled(true);
        layerButton.setEnabled(loaded);
        kitButton.setEnabled(true);
        playButton.setEnabled(true);

        const int audition = sampler.getUserLayerAudition(slot);
        kitButton.setToggleState(audition == 1, juce::dontSendNotification);
        bothButton.setToggleState(audition == 0, juce::dontSendNotification);
        layerButton.setToggleState(audition == 2, juce::dontSendNotification);

        std::vector<float> peaks;
        sampler.getUserLayerPeaks(slot, 80, peaks);
        waveform.setPeaks(peaks, loaded, missing);

        refreshing = false;
        repaint();
    }

    void paint(juce::Graphics &g) override
    {
        auto b = getLocalBounds().toFloat();

        g.setColour(juce::Colours::black.withAlpha(theme.isDark ? 0.42f : 0.18f));
        g.fillRoundedRectangle(b.translated(3.0f, 4.0f), 9.0f);

        drawMinimalCard(g, b, theme, 9.0f, dragHighlight ? theme.accentAlt : theme.accent.withAlpha(0.65f),
                        dragHighlight ? 2.0f : 1.4f);

        g.setColour(theme.accent);
        g.fillRoundedRectangle(b.getX(), b.getY() + 10.0f, 3.0f, b.getHeight() - 20.0f, 1.5f);

        // Header
        g.setFont(displayFont(15.0f));
        g.setColour(theme.ink);
        g.drawText(slot == 0 ? "KICK LAYER" : "SNARE LAYER",
                   headerTextBounds,
                   juce::Justification::centredLeft,
                   false);

        g.setFont(uiFont(9.5f).boldened());
        g.setColour(theme.inkSoft);
        g.drawText("ONE-SHOT BLEND, PITCH, ADSR & PHASE",
                   headerSubBounds,
                   juce::Justification::centredLeft,
                   false);

        // Sample name well
        auto well = sampleWellBounds;
        g.setColour(theme.trough);
        g.fillRoundedRectangle(well, 4.0f);
        drawSketchRect(g, well, theme.panelEdge, 1.0f, 11);

        const bool loaded = processor.getSampler().isUserLayerLoaded(slot);
        const bool missing = processor.getSampler().isUserLayerMissing(slot);
        g.setFont(uiFont(11.0f).boldened());
        g.setColour(missing ? theme.warning : (loaded ? theme.ink : theme.inkSoft));
        g.drawFittedText(missing ? sampleLabel + "  (missing)" : (loaded ? sampleLabel : "No sample loaded"),
                         well.reduced(9.0f, 2.0f).toNearestInt(),
                         juce::Justification::centredLeft,
                         1,
                         0.72f);

        // Section captions
        g.setFont(uiFont(8.5f).boldened());
        g.setColour(theme.inkSoft);
        g.drawText("SHAPE", shapeCaptionBounds, juce::Justification::centredLeft, false);
        g.drawText("PHASE", phaseCaptionBounds, juce::Justification::centredLeft, false);
        g.drawText("AUDITION", auditionLabelBounds, juce::Justification::centredLeft, false);

        if (!phaseHintBounds.isEmpty())
        {
            g.setColour(theme.inkSoft.withAlpha(0.9f));
            g.setFont(uiFont(8.5f));
            g.drawFittedText("Align matches polarity and delay\nto the kit close mic.",
                             phaseHintBounds.toNearestInt(),
                             juce::Justification::centredLeft,
                             2,
                             0.78f);
        }

        if (!statusMessage.isEmpty())
        {
            g.setColour(theme.warning);
            g.drawFittedText(statusMessage,
                             statusBounds.toNearestInt(),
                             juce::Justification::centredLeft,
                             1,
                             0.72f);
        }
        else if (missing)
        {
            g.setColour(theme.warning);
            g.drawFittedText("Sample missing - press RELINK",
                             statusBounds.toNearestInt(),
                             juce::Justification::centredLeft,
                             1,
                             0.72f);
        }

        if (dragHighlight)
        {
            g.setColour(theme.accentAlt);
            g.setFont(displayFont(11.0f));
            g.drawFittedText("DROP WAV TO LOAD",
                             waveform.getBounds().reduced(6),
                             juce::Justification::centred,
                             1,
                             0.8f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(14, 12);
        auto header = r.removeFromTop(22);
        closeButton.setBounds(header.removeFromRight(54));
        headerTextBounds = header.withWidth(header.getWidth() - 8).toFloat();
        headerSubBounds = headerTextBounds.withTrimmedTop(14.0f).withHeight(10.0f);
        headerTextBounds = headerTextBounds.withHeight(18.0f);

        r.removeFromTop(4);

        auto sampleRow = r.removeFromTop(25);
        auto clearArea = sampleRow.removeFromRight(54);
        sampleRow.removeFromRight(5);
        auto loadArea = sampleRow.removeFromRight(68);
        sampleRow.removeFromRight(7);
        sampleWellBounds = sampleRow.toFloat();
        loadButton.setBounds(loadArea);
        clearButton.setBounds(clearArea);

        r.removeFromTop(6);
        waveform.setBounds(r.removeFromTop(52));

        r.removeFromTop(5);
        shapeCaptionBounds = r.removeFromTop(10).toFloat();
        r.removeFromTop(1);

        auto knobRow = r.removeFromTop(72);
        const int n = 6;
        const int gap = 4;
        const int knobW = (knobRow.getWidth() - gap * (n - 1)) / n;
        auto placeKnob = [&](Knob &knob, int index)
        {
            knob.setBounds(knobRow.getX() + index * (knobW + gap), knobRow.getY(), knobW, knobRow.getHeight());
        };
        placeKnob(*blendKnob, 0);
        placeKnob(*pitchKnob, 1);
        placeKnob(*attackKnob, 2);
        placeKnob(*decayKnob, 3);
        placeKnob(*sustainKnob, 4);
        placeKnob(*releaseKnob, 5);

        r.removeFromTop(4);
        phaseCaptionBounds = r.removeFromTop(10).toFloat();
        r.removeFromTop(1);

        auto phaseRow = r.removeFromTop(56);
        auto invertArea = phaseRow.removeFromLeft(76).withSizeKeepingCentre(76, 26);
        phaseRow.removeFromLeft(6);
        auto delayArea = phaseRow.removeFromLeft(64);
        phaseRow.removeFromLeft(6);
        auto trimArea = phaseRow.removeFromLeft(64);
        phaseRow.removeFromLeft(6);
        auto alignArea = phaseRow.removeFromLeft(76).withSizeKeepingCentre(76, 26);
        invertButton.setBounds(invertArea);
        alignButton.setBounds(alignArea);
        delayKnob->setBounds(delayArea);
        trimKnob->setBounds(trimArea);

        phaseHintBounds = phaseRow.reduced(8.0f, 2.0f).toFloat();

        r.removeFromTop(4);
        auto auditionRow = r.removeFromTop(26);
        auditionLabelBounds = auditionRow.removeFromLeft(66).toFloat();
        auditionRow.removeFromLeft(2);
        const int playW = 54;
        const int modeW = 44;
        const int modeGap = 4;
        playButton.setBounds(auditionRow.removeFromLeft(playW).withSizeKeepingCentre(playW, 24));
        auditionRow.removeFromLeft(modeGap);
        kitButton.setBounds(auditionRow.removeFromLeft(modeW).withSizeKeepingCentre(modeW, 24));
        auditionRow.removeFromLeft(modeGap);
        bothButton.setBounds(auditionRow.removeFromLeft(48).withSizeKeepingCentre(48, 24));
        auditionRow.removeFromLeft(modeGap);
        layerButton.setBounds(auditionRow.removeFromLeft(56).withSizeKeepingCentre(56, 24));

        r.removeFromTop(4);
        auto bottom = r.removeFromTop(26);
        openMixerButton.setBounds(bottom.removeFromRight(148));
        bottom.removeFromRight(8);
        statusBounds = bottom.toFloat();
    }

  private:
    static juce::File userLayerDirectory()
    {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile(config::CONFIG_DIR_NAME)
                       .getChildFile("user_layers");
        dir.createDirectory();
        return dir;
    }

    void loadSample()
    {
        auto &settings = processor.getSettings();
        auto startDir = juce::File(settings.lastLayerFolder);

        if (!startDir.isDirectory())
            startDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);

        auto chooser = std::make_shared<juce::FileChooser>(
            "Select a one-shot WAV", startDir, "*.wav", false, false, getTopLevelComponent());

        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this, chooser](const juce::FileChooser &fc)
                             {
                                 const auto chosen = fc.getResult();
                                 if (chosen.existsAsFile())
                                     importSampleFile(chosen);
                             });
    }

    void importSampleFile(const juce::File &chosen)
    {
        if (!chosen.existsAsFile() || !chosen.hasFileExtension("wav"))
        {
            statusMessage = "WAV files only";
            repaint();
            return;
        }

        auto target = chosen;
        const auto dir = userLayerDirectory();

        if (chosen.getParentDirectory() != dir)
        {
            target = dir.getNonexistentChildFile(chosen.getFileNameWithoutExtension(),
                                                 chosen.getFileExtension(),
                                                 false);
            if (!chosen.copyFileTo(target))
            {
                statusMessage = "Could not copy sample";
                repaint();
                return;
            }
        }

        auto params = processor.getSampler().getUserLayerParams(slot);
        juce::String error;

        if (!processor.getSampler().loadUserLayer(slot, target.getFullPathName(), params, error))
        {
            statusMessage = error.isNotEmpty() ? error : "Could not load sample";
            repaint();
            return;
        }

        auto &settings = processor.getSettings();
        settings.lastLayerFolder = chosen.getParentDirectory().getFullPathName();
        settings.markDirty();
        settings.saveIfChanged();

        statusMessage.clear();
        processor.getSampler().setUserLayerAudition(slot, 0);
        refresh();

        if (onChanged != nullptr)
            onChanged();

        triggerPreview();
    }

    void clearSample()
    {
        processor.getSampler().setUserLayerAudition(slot, 0);
        processor.getSampler().clearUserLayer(slot);
        statusMessage.clear();
        refresh();

        if (onChanged != nullptr)
            onChanged();
    }

    void autoAlign()
    {
        if (!processor.getSampler().isUserLayerLoaded(slot))
            return;

        processor.getSampler().autoAlignUserLayer(slot);
        const auto params = processor.getSampler().getUserLayerParams(slot);

        statusMessage = "Aligned: trim " + juce::String(params.trimMs, 0) + " ms, delay "
                        + juce::String(params.delayMs, 1) + " ms"
                        + (params.polarityInvert ? " (inverted)" : "");
        refresh();
        triggerPreview();

        if (onChanged != nullptr)
            onChanged();
    }

    void setAuditionMode(int mode)
    {
        processor.getSampler().setUserLayerAudition(slot, mode);
        refresh();
        triggerPreview();
    }

    void triggerPreview()
    {
        if (onPreview != nullptr)
            onPreview();
    }

    void pushParams()
    {
        if (refreshing || slot < 0)
            return;

        auto params = processor.getSampler().getUserLayerParams(slot);
        params.blend = blendKnob->getValue();
        params.pitchSemitones = pitchKnob->getValue();
        params.attackMs = attackKnob->getValue();
        params.decayMs = decayKnob->getValue();
        params.sustain = sustainKnob->getValue();
        params.releaseMs = releaseKnob->getValue();
        params.delayMs = delayKnob->getValue();
        params.trimMs = trimKnob->getValue();
        params.polarityInvert = invertButton.getToggleState();

        processor.getSampler().setUserLayerParams(slot, params);

        statusMessage.clear();
        repaint();
    }

    PluginProcessor &processor;
    int slot = 0;
    bool refreshing = false;
    Theme theme = Theme::suite();
    juce::String sampleLabel;
    juce::String statusMessage;

    LayerWaveform waveform;
    std::unique_ptr<Knob> blendKnob;
    std::unique_ptr<Knob> pitchKnob;
    std::unique_ptr<Knob> attackKnob;
    std::unique_ptr<Knob> decayKnob;
    std::unique_ptr<Knob> sustainKnob;
    std::unique_ptr<Knob> releaseKnob;
    std::unique_ptr<Knob> delayKnob;
    std::unique_ptr<Knob> trimKnob;

    juce::TextButton loadButton;
    juce::TextButton clearButton;
    juce::TextButton invertButton;
    juce::TextButton alignButton;
    juce::TextButton playButton;
    juce::TextButton kitButton;
    juce::TextButton bothButton;
    juce::TextButton layerButton;
    juce::TextButton openMixerButton;
    juce::TextButton closeButton;

    juce::Rectangle<float> headerTextBounds;
    juce::Rectangle<float> headerSubBounds;
    juce::Rectangle<float> sampleWellBounds;
    juce::Rectangle<float> shapeCaptionBounds;
    juce::Rectangle<float> phaseCaptionBounds;
    juce::Rectangle<float> phaseHintBounds;
    juce::Rectangle<float> auditionLabelBounds;
    juce::Rectangle<float> statusBounds;
    bool dragHighlight = false;
};

//==============================================================================
class Editor::AboutCard : public juce::Component
{
  public:
    AboutCard()
    {
        setInterceptsMouseClicks(true, true);
        closeButton.setButtonText("CLOSE");
        closeButton.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible(closeButton);
        applyThemeToControls();
    }

    void setTheme(const Theme &newTheme)
    {
        theme = newTheme;
        applyThemeToControls();
        repaint();
    }

    std::function<void()> onClose;

    void paint(juce::Graphics &g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.62f));

        auto card = getLocalBounds().toFloat();
        card = card.withSizeKeepingCentre(std::min(660.0f, card.getWidth() - 80.0f),
                                          std::min(560.0f, card.getHeight() - 80.0f));
        g.setColour(theme.panel);
        g.fillRoundedRectangle(card, 14.0f);
        g.setColour(theme.accent);
        g.drawRoundedRectangle(card.reduced(1.0f), 14.0f, 1.5f);

        auto area = card.reduced(34.0f, 26.0f);
        g.setColour(theme.ink);
        g.setFont(juce::Font(juce::FontOptions(30.0f)));
        g.drawText("SUITE DRUM FACTORY", area.removeFromTop(40.0f), juce::Justification::centredLeft, false);

        g.setColour(theme.inkSoft);
        g.setFont(juce::Font(juce::FontOptions(15.0f)));
        g.drawText("VST3 / LV2 drum instrument  ·  " + juce::String(JucePlugin_VersionString),
                   area.removeFromTop(24.0f), juce::Justification::centredLeft, false);

        area.removeFromTop(18.0f);

        juce::AttributedString body;
        body.setJustification(juce::Justification::topLeft);
        body.setFont(juce::Font(juce::FontOptions(15.5f)));
        body.setColour(theme.ink);
        body.append(
            "Built around Naked Drums, with swappable shells from Crocell, DRS, Salamander and Monster.\n\n"
            "Thanks to the original sample providers and the communities who recorded and released these kits:\n\n"
            "Naked Drums — Wilkinson Audio; SFZ conversion by kinwie (CC BY 4.0)\n"
            "CrocellKit — DrumGizmo Team / Crocell (CC BY 4.0)\n"
            "DRSKit — DRSDrums / DrumGizmo Team (CC BY 4.0)\n"
            "Salamander Drumkit — Alexander Holm (CC BY-SA 3.0)\n"
            "Monster Drumkit — Alexander Holm (CC BY-SA 3.0)\n\n"
            "Sample derivatives keep their original licences. Plugin code is based on GlorpDrums by asuka-glorp.\n\n"
            "Thank you for supporting independent drum sampling.");

        juce::TextLayout layout;
        layout.createLayout(body, area.getWidth() - 8.0f);
        layout.draw(g, area);
    }

    void resized() override
    {
        auto card = getLocalBounds().toFloat();
        card = card.withSizeKeepingCentre(std::min(660.0f, card.getWidth() - 80.0f),
                                          std::min(560.0f, card.getHeight() - 80.0f));
        closeButton.setBounds(static_cast<int>(card.getRight() - 124.0f),
                              static_cast<int>(card.getBottom() - 54.0f),
                              92,
                              30);
    }

  private:
    void applyThemeToControls()
    {
        closeButton.setColour(juce::TextButton::buttonColourId, theme.panelEdge);
        closeButton.setColour(juce::TextButton::buttonOnColourId, theme.accent);
        closeButton.setColour(juce::TextButton::textColourOffId, theme.ink);
    }

    juce::TextButton closeButton;
    Theme theme = Theme::suite();
};

Theme Editor::makeThemeFromSettings() const
{
    auto &settings = processor.getSettings();
    auto result = settings.darkTheme ? Theme::suite() : Theme::suiteLight();

    result.accent = parseAccentColour(settings.darkTheme ? settings.accentDark : settings.accentLight,
                                      result.accent);
    return result;
}

void Editor::setDarkTheme(bool dark)
{
    auto &settings = processor.getSettings();
    if (settings.darkTheme == dark)
        return;

    settings.darkTheme = dark;
    settings.markDirty();
    settings.saveIfChanged();
    theme = makeThemeFromSettings();
    applyTheme(theme);
}

void Editor::openAccentPicker(bool dark)
{
    auto &settings = processor.getSettings();
    const auto fallback = dark ? Theme::suite().accent : Theme::suiteLight().accent;
    const auto current = parseAccentColour(dark ? settings.accentDark : settings.accentLight, fallback);
    auto picker = std::make_unique<AccentColourPicker>(
        current,
        [this, dark](juce::Colour colour)
        {
            auto &s = processor.getSettings();
            (dark ? s.accentDark : s.accentLight) = colour.toDisplayString(true);
            s.markDirty();
            s.saveIfChanged();
            if (s.darkTheme == dark)
                applyTheme(makeThemeFromSettings());
        });

    juce::CallOutBox::launchAsynchronously(
        std::move(picker),
        getLocalArea(&settingsButton, settingsButton.getLocalBounds()),
        this);
}

Editor::Editor(PluginProcessor &p) : processor(p)
{
    glorp::setUiTextScale(processor.getSettings().uiTextScale);
    theme = makeThemeFromSettings();
    glorp::setCleanStyleEnabled(theme.cleanStyle);
    glorp::setMinimalStyleEnabled(theme.minimalStyle);

    lookAndFeel = std::make_unique<GlorpLookAndFeel>();
    lookAndFeel->setTheme(theme);
    setLookAndFeel(lookAndFeel.get());

    addAndMakeVisible(kitView);
    addAndMakeVisible(scope);
    addAndMakeVisible(factoryPiecesButton);
    factoryPiecesButton.setTheme(theme);
    factoryPiecesButton.setTooltip("Enable or disable individual kit pieces");
    factoryPiecesButton.onClick = [this] { showFactoryPiecesMenu(); };

    addAndMakeVisible(configButton);
    configButton.setTheme(theme);
    configButton.setLabel("CONFIG");
    configButton.setTooltip("Load or save a kit configuration");
    configButton.onClick = [this] { showFactoryConfigMenu(); };

    buildShellSlotButtons();

    minimalGrid = std::make_unique<MinimalInstrumentGrid>();
    addChildComponent(*minimalGrid);
    minimalGrid->onCellClicked = [this](int logicalIdx, float velocity)
    {
        selectLogicalInstrument(logicalIdx);
        const int targetZone = (logicalIdx >= 0 && logicalIdx < static_cast<int>(logicalInstruments.size()))
                                   ? logicalInstruments[static_cast<size_t>(logicalIdx)].selectedZoneIndex
                                   : 0;
        selectZone(logicalIdx, targetZone, false);

        const int samplerIdx = getActiveSamplerIndex();
        if (samplerIdx >= 0)
        {
            const auto note = processor.getMidiMap().noteForInstrument(samplerIdx);
            const int midiNote = (note >= 0) ? note : 36;
            processor.getSampler().noteOn(
                samplerIdx, midiNote, velocity, processor.getSampler().currentSamplePosition());
        }
    };

    mixerView = std::make_unique<MixerView>(processor);
    addChildComponent(*mixerView);

    midiPage = std::make_unique<MidiPage>(processor);
    addChildComponent(*midiPage);
    midiPage->onCloseRequested = [this] { setViewMode(EditorView::kitView); };

    midiBrowser = std::make_unique<MidiBrowser>(processor);
    addChildComponent(*midiBrowser);
    midiBrowser->onCloseRequested = [this] { setViewMode(EditorView::kitView); };
    midiBrowser->onExportDrag = [this](juce::Component *source, const juce::File &file)
    { startExternalMidiDrag(source, file); };

    edrumWizard = std::make_unique<EDrumWizard>(processor);
    edrumWizard->setTheme(theme);
    addChildComponent(*edrumWizard);
    edrumWizard->onClose = [this]
    {
        updateInstrumentDisplay();
        repaint();
    };

    buildHeaderMenu();
    buildControls();

    // Sound and animation when an instrument in the kit view is clicked
    kitView.onPieceHit = [this](KitPiece piece, float velocity)
    {
        int targetLogicalIdx = -1;
        for (size_t i = 0; i < logicalInstruments.size(); ++i)
        {
            if (logicalInstruments[i].piece == piece)
            {
                targetLogicalIdx = static_cast<int>(i);
                break;
            }
        }

        if (targetLogicalIdx >= 0)
        {
            selectLogicalInstrument(targetLogicalIdx);
            const int targetZone = (targetLogicalIdx < static_cast<int>(logicalInstruments.size()))
                                       ? logicalInstruments[targetLogicalIdx].selectedZoneIndex
                                       : 0;
            selectZone(targetLogicalIdx, targetZone, false);

            const int samplerIdx = getActiveSamplerIndex();
            if (samplerIdx >= 0)
            {
                const auto note = processor.getMidiMap().noteForInstrument(samplerIdx);
                const int midiNote = (note >= 0) ? note : 36;

                const auto instName = processor.getSampler().instrumentName(samplerIdx);
                processor.getSampler().noteOn(
                    samplerIdx, midiNote, velocity, processor.getSampler().currentSamplePosition());

                scope.hitReceived(instName, piece, midiNote, velocity);
            }

            kitView.triggerHitForPiece(piece, velocity);
        }
    };

    kitView.onPieceClicked = [this](KitPiece piece)
    {
        for (size_t i = 0; i < logicalInstruments.size(); ++i)
        {
            if (logicalInstruments[i].piece == piece)
            {
                selectLogicalInstrument(static_cast<int>(i));
                const int targetZone = logicalInstruments[i].selectedZoneIndex;
                selectZone(static_cast<int>(i), targetZone, false);
                break;
            }
        }
    };

    kitView.onDynamicPieceHit = [this](int dynamicIndex, const juce::String &pieceName, float velocity)
    {
        int targetLogicalIdx = -1;
        if (dynamicIndex >= 0 && dynamicIndex < static_cast<int>(logicalInstruments.size())
            && logicalInstruments[dynamicIndex].name.equalsIgnoreCase(pieceName))
        {
            targetLogicalIdx = dynamicIndex;
        }

        if (targetLogicalIdx < 0)
        {
            for (size_t i = 0; i < logicalInstruments.size(); ++i)
            {
                if (logicalInstruments[i].name.equalsIgnoreCase(pieceName))
                {
                    targetLogicalIdx = static_cast<int>(i);
                    break;
                }
            }
        }

        if (targetLogicalIdx < 0 && dynamicIndex >= 0 && dynamicIndex < static_cast<int>(logicalInstruments.size()))
            targetLogicalIdx = dynamicIndex;

        if (targetLogicalIdx >= 0)
        {
            selectLogicalInstrument(targetLogicalIdx);
            const int targetZone = (targetLogicalIdx < static_cast<int>(logicalInstruments.size()))
                                       ? logicalInstruments[targetLogicalIdx].selectedZoneIndex
                                       : 0;
            selectZone(targetLogicalIdx, targetZone, false);

            const int samplerIdx = getActiveSamplerIndex();
            if (samplerIdx >= 0)
            {
                const auto note = processor.getMidiMap().noteForInstrument(samplerIdx);
                const int midiNote = (note >= 0) ? note : 36;

                const auto instName = processor.getSampler().instrumentName(samplerIdx);
                processor.getSampler().noteOn(
                    samplerIdx, midiNote, velocity, processor.getSampler().currentSamplePosition());

                scope.hitReceived(instName, logicalInstruments[targetLogicalIdx].piece, midiNote, velocity);
            }
        }
    };

    kitView.onDynamicPieceClicked = [this](int dynamicIndex, const juce::String &pieceName)
    {
        int targetLogicalIdx = -1;
        if (dynamicIndex >= 0 && dynamicIndex < static_cast<int>(logicalInstruments.size())
            && logicalInstruments[dynamicIndex].name.equalsIgnoreCase(pieceName))
        {
            targetLogicalIdx = dynamicIndex;
        }
        if (targetLogicalIdx < 0)
        {
            for (size_t i = 0; i < logicalInstruments.size(); ++i)
            {
                if (logicalInstruments[i].name.equalsIgnoreCase(pieceName))
                {
                    targetLogicalIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        if (targetLogicalIdx < 0 && dynamicIndex >= 0 && dynamicIndex < static_cast<int>(logicalInstruments.size()))
            targetLogicalIdx = dynamicIndex;

        if (targetLogicalIdx >= 0)
        {
            selectLogicalInstrument(targetLogicalIdx);
            const int targetZone = logicalInstruments[targetLogicalIdx].selectedZoneIndex;
            selectZone(targetLogicalIdx, targetZone, false);
        }
    };

    installOverlay = std::make_unique<InstallOverlay>(*this);
    addChildComponent(*installOverlay);
    installOverlay->setTheme(theme);

    processor.addListener(this);
    kitView.setMouseClickGrabsKeyboardFocus(false);
    scope.setInterceptsMouseClicks(false, false);
    setWantsKeyboardFocus(true);
    setOpaque(true);

    setSize(processor.getSettings().editorWidth, processor.getSettings().editorHeight);

    kitChanged();
    applyTheme(theme);
    updateOpenGlAttachment();
    startTimerHz(30);
}

Editor::~Editor()
{
    if (openGlContext.isAttached())
        openGlContext.detach();
    stopTimer();
    processor.removeListener(this);

    setLookAndFeel(nullptr);
}

void Editor::syncTopLevelWindowTheme() {}

void Editor::parentHierarchyChanged()
{
    updateOpenGlAttachment();
    syncTopLevelWindowTheme();

    if (auto *top = getTopLevelComponent())
    {
        auto icon = juce::ImageFileFormat::loadFrom(GlorpAssets::factory_app_icon_png,
                                                    (size_t) GlorpAssets::factory_app_icon_pngSize);
        if (icon.isValid())
        {
            if (auto *dw = dynamic_cast<juce::DocumentWindow *>(top))
                dw->setIcon(icon);
            if (auto *peer = top->getPeer())
            {
                peer->setIcon(icon);
                windowIconApplied = true;
            }
        }
    }
}

void Editor::updateOpenGlAttachment()
{
    const bool wantGl = processor.getSettings().openGlEnabled && (getPeer() != nullptr);
    if (wantGl)
    {
        if (!openGlContext.isAttached())
        {
            openGlContext.setComponentPaintingEnabled(true);
            openGlContext.setContinuousRepainting(false);
            openGlContext.attachTo(*this);
        }
    }
    else
    {
        if (openGlContext.isAttached())
            openGlContext.detach();
    }
}

void Editor::setOpenGlEnabled(bool enabled)
{
    auto &settings = processor.getSettings();
    settings.openGlEnabled = enabled;
    settings.markDirty();
    settings.saveIfChanged();
    updateOpenGlAttachment();
    repaint();
}

bool Editor::isOpenGlEnabled() const noexcept
{
    return processor.getSettings().openGlEnabled;
}

void Editor::startExternalMidiDrag(juce::Component *source, const juce::File &file)
{
    pendingMidiDragFile = file;
    startDragging("suite-midi-export", source, juce::ScaledImage(), true);
}

bool Editor::shouldDropFilesWhenDraggedExternally(const juce::DragAndDropTarget::SourceDetails &sourceDetails,
                                                  juce::StringArray &files,
                                                  bool &canMoveFiles)
{
    if (sourceDetails.description.toString() == "suite-midi-export"
        && pendingMidiDragFile.existsAsFile())
    {
        files.add(pendingMidiDragFile.getFullPathName());
        canMoveFiles = false;
        return true;
    }

    return false;
}

void Editor::applyTheme(const Theme &newTheme)
{
    theme = newTheme;
    if (installOverlay != nullptr)
        installOverlay->setTheme(theme);
    glorp::setCleanStyleEnabled(theme.cleanStyle);
    glorp::setMinimalStyleEnabled(theme.minimalStyle);

    if (lookAndFeel != nullptr)
        lookAndFeel->setTheme(theme);

    kitSelectorButton.setTheme(theme);
    factoryPiecesButton.setTheme(theme);
    configButton.setTheme(theme);
    for (auto &slot : shellSlotButtons)
        if (slot != nullptr && slot->button != nullptr)
            slot->button->setTheme(theme);
    instSelectorButton.setTheme(theme);
    outBusButton.setTheme(theme);
    instLearnButton.setTheme(theme);
    instCurveButton.setTheme(theme);
    feelButton.setTheme(theme);
    instCurvePreview.setTheme(theme);
    instLayerButton.setTheme(theme);
    for (auto &zb : zoneButtons)
        if (zb != nullptr)
            zb->setTheme(theme);

    homeTabButton.setTheme(theme);
    viewToggleButton.setTheme(theme);
    midiMapButton.setTheme(theme);
    loopsButton.setTheme(theme);
    stopLoopButton.setTheme(theme);
    fileButton.setTheme(theme);
    presetsButton.setTheme(theme);
    midiButton.setTheme(theme);
    settingsButton.setTheme(theme);

    if (instVolumeKnob != nullptr)
    {
        instVolumeKnob->setTheme(theme);
        instVolumeKnob->setAccentColour(theme.accent);
    }
    if (instPanKnob != nullptr)
    {
        instPanKnob->setTheme(theme);
        instPanKnob->setAccentColour(theme.cymbal);
        instPanKnob->setBipolar(true);
    }
    if (instPitchKnob != nullptr)
    {
        instPitchKnob->setTheme(theme);
        instPitchKnob->setAccentColour(theme.accentAlt);
        instPitchKnob->setBipolar(true);
    }
    if (instDynamicsKnob != nullptr)
    {
        instDynamicsKnob->setTheme(theme);
        instDynamicsKnob->setAccentColour(theme.accentWarm);
    }
    if (instAttackKnob != nullptr)
    {
        instAttackKnob->setTheme(theme);
        instAttackKnob->setAccentColour(theme.accentWarm);
    }
    if (instDampKnob != nullptr)
    {
        instDampKnob->setTheme(theme);
        instDampKnob->setAccentColour(theme.accentWarm);
    }
    if (instBleedKnob != nullptr)
        instBleedKnob->setTheme(theme);
    if (masterVolumeKnob != nullptr)
    {
        masterVolumeKnob->setTheme(theme);
        masterVolumeKnob->setAccentColour(theme.accent);
    }

    kitView.setTheme(theme);
    if (minimalGrid != nullptr)
        minimalGrid->setTheme(theme);
    scope.setTheme(theme);

    if (layerDrawer != nullptr)
        layerDrawer->setTheme(theme);

    if (mixerView != nullptr)
        mixerView->setTheme(theme);

    if (midiPage != nullptr)
        midiPage->setTheme(theme);

    if (midiBrowser != nullptr)
        midiBrowser->setTheme(theme);

    if (edrumWizard != nullptr)
        edrumWizard->setTheme(theme);

    if (aboutCard != nullptr)
        aboutCard->setTheme(theme);

    sendLookAndFeelChange();
    syncTopLevelWindowTheme();

    // Re-apply visibility constraints (e.g. hiding kitView & scope in Minimal mode)
    setViewMode(currentView);
}

void Editor::applyTextScale(float newScale)
{
    auto &settings = processor.getSettings();
    settings.uiTextScale = juce::jlimit(0.85f, 1.35f, newScale);
    settings.markDirty();
    settings.saveIfChanged();

    glorp::setUiTextScale(settings.uiTextScale);

    kitView.setTheme(theme);
    scope.setTheme(theme);
    if (mixerView != nullptr)
        mixerView->setTheme(theme);
    if (midiPage != nullptr)
        midiPage->refresh();
    if (midiBrowser != nullptr)
        midiBrowser->refreshIfNeeded();
    if (edrumWizard != nullptr)
        edrumWizard->repaint();

    if (lookAndFeel != nullptr)
    {
        lookAndFeel->setTheme(theme);
        sendLookAndFeelChange();
    }

    resized();
    repaint();
}

void Editor::applyWindowScale(float factor)
{
    auto &settings = processor.getSettings();
    settings.uiScale = juce::jlimit(1.0f, 2.5f, factor);
    settings.markDirty();
    settings.saveIfChanged();

    if (mixerView != nullptr)
        mixerView->closePopups();
    closeLayerDrawer();
    if (edrumWizard != nullptr)
        edrumWizard->close();

    if (auto *top = getTopLevelComponent())
        top->setSize(juce::roundToInt(900.0f * settings.uiScale),
                     juce::roundToInt(620.0f * settings.uiScale));

    resized();
    repaint();
}

int Editor::layerSlotForSelection() const
{
    if (logicalInstruments.empty() || selectedLogicalIndex < 0
        || selectedLogicalIndex >= static_cast<int>(logicalInstruments.size()))
        return -1;

    const auto name = logicalInstruments[static_cast<size_t>(selectedLogicalIndex)].name.toLowerCase();

    if (name.contains("kick") || name.contains("kdrum") || name.contains("bdrum")
        || name.contains("bassdrum") || name.contains("bass drum"))
        return 0;

    if (name.contains("snare"))
        return 1;

    return -1;
}

void Editor::openLayerDrawer(int slot)
{
    if (slot < 0 || slot > 1)
        return;

    if (layerDrawer == nullptr)
    {
        layerDrawer = std::make_unique<LayerDrawer>(processor);
        layerDrawer->onClose = [this] { closeLayerDrawer(); };
        layerDrawer->onOpenInMixer = [this](int micIndex)
        {
            closeLayerDrawer();
            setViewMode(EditorView::mixerView);
            if (mixerView != nullptr && micIndex >= 0)
                mixerView->focusChannel(micIndex);
        };
        layerDrawer->onChanged = [this] { refreshMixerAfterLayerChange(); };
        layerDrawer->onPreview = [this]
        {
            if (layerDrawer != nullptr)
                previewLayerSlot(layerDrawer->getSlot());
        };
        addChildComponent(*layerDrawer);
    }

    if (layerDrawerSlot >= 0 && layerDrawerSlot != slot)
        processor.getSampler().setUserLayerAudition(layerDrawerSlot, 0);

    layerDrawerSlot = slot;
    layerDrawer->setSlot(slot);
    layerDrawer->setTheme(theme);
    layerDrawer->setVisible(true);
    resized();
    layerDrawer->toFront(true);
    updateLayerButton();
}

void Editor::closeLayerDrawer()
{
    if (layerDrawer != nullptr)
        layerDrawer->setVisible(false);

    if (layerDrawerSlot >= 0)
        processor.getSampler().setUserLayerAudition(layerDrawerSlot, 0);

    layerDrawerSlot = -1;
    updateLayerButton();
}

void Editor::updateLayerButton()
{
    const int slot = layerSlotForSelection();
    const bool shouldShow = (currentView == EditorView::kitView) && slot >= 0;
    const bool wasShown = instLayerButton.isVisible();

    instLayerButton.setVisible(shouldShow);

    if (!shouldShow)
    {
        if (layerDrawer != nullptr && layerDrawer->isVisible())
            closeLayerDrawer();
        if (wasShown)
            resized();
        return;
    }

    instLayerButton.setLoaded(processor.getSampler().isUserLayerLoaded(slot));
    instLayerButton.setMissing(processor.getSampler().isUserLayerMissing(slot));
    instLayerButton.setOpen(layerDrawer != nullptr && layerDrawer->isVisible() && layerDrawerSlot == slot);

    if (layerDrawer != nullptr && layerDrawer->isVisible() && layerDrawerSlot != slot)
        openLayerDrawer(slot);
    else if (layerDrawer != nullptr && layerDrawer->isVisible() && layerDrawerSlot == slot)
        layerDrawer->refresh();

    if (wasShown != shouldShow)
        resized();
}

void Editor::refreshMixerAfterLayerChange()
{
    if (mixerView != nullptr)
        mixerView->refreshChannels();

    updateLayerButton();
    repaint();
}

void Editor::previewLayerSlot(int slot)
{
    if (slot < 0 || slot > 1)
        return;

    auto &sampler = processor.getSampler();
    int instrument = -1;

    for (int i = 0; i < sampler.numInstruments(); ++i)
    {
        if (sampler.layerSlotForInstrument(i) == slot)
        {
            instrument = i;
            break;
        }
    }

    if (instrument < 0)
        return;

    int note = processor.getMidiMap().noteForInstrument(instrument);
    if (note < 0)
        note = 36;

    sampler.noteOn(instrument, note, 0.9f, sampler.currentSamplePosition());

    if (!theme.minimalStyle)
        kitView.triggerHitForSamplerIndex(instrument, 0.9f);
}

void Editor::refreshHeaderButtonLabels()
{
    const bool isKit = (currentView == EditorView::kitView);
    const bool isMixer = (currentView == EditorView::mixerView);
    const bool isMidi = (currentView == EditorView::midiView);
    const bool isLoops = (currentView == EditorView::loopsView);

    homeTabButton.setVisible(theme.minimalStyle);
    midiMapButton.setActive(isMidi);
    loopsButton.setActive(isLoops);
    stopLoopButton.setActive(midiBrowser != nullptr && midiBrowser->isAuditioning());

    if (theme.minimalStyle)
    {
        homeTabButton.setButtonText("HOME");
        homeTabButton.setActive(isKit);
        viewToggleButton.setButtonText("MIXER");
        viewToggleButton.setActive(isMixer);
    }
    else
    {
        viewToggleButton.setButtonText((isKit || isMidi || isLoops) ? "MIXER VIEW" : "KIT VIEW");
        viewToggleButton.setActive(isMixer);
    }
}

void Editor::buildShellSlotButtons()
{
    shellSlotButtons.clear();

    auto add = [this](ShellSlotKind kind, int slot)
    {
        auto holder = std::make_unique<ShellSlotButton>();
        holder->kind = kind;
        holder->slot = slot;
        holder->button = std::make_unique<ShellSourceButton>();
        holder->button->setTheme(theme);
        holder->button->setVisible(false);
        holder->button->onClick = [this, kind, slot] { showShellSlotMenu(kind, slot); };
        addAndMakeVisible(*holder->button);
        shellSlotButtons.push_back(std::move(holder));
    };

    add(ShellSlotKind::kick, 0);
    add(ShellSlotKind::snare, 0);
    for (int i = 0; i < factory::tomSlots; ++i)
        add(ShellSlotKind::tom, i);
}

Editor::ShellSlotButton *Editor::shellSlotButton(ShellSlotKind kind, int slot)
{
    for (auto &holder : shellSlotButtons)
        if (holder != nullptr && holder->kind == kind && holder->slot == slot)
            return holder.get();
    return nullptr;
}

void Editor::updateShellSlotButtons()
{
    const auto &pieces = kitView.getDynamicPieces();
    const auto &catalogs = processor.getFactoryCatalogs();

    const bool canShow = currentView == EditorView::kitView && !theme.minimalStyle;

    auto moduleActualName = [](const std::string &id)
    {
        return id.empty() ? juce::String("Off") : juce::String(factory::moduleName(id));
    };

    auto findPiece = [&pieces](const std::string &moduleId, factory::PieceClass cls, const std::string &pieceId)
        -> const DrumKitView::DynamicPiece *
    {
        for (const auto &dp : pieces)
        {
            if (dp.sourceModule != moduleId)
                continue;
            if (!pieceId.empty() && dp.sourceId != pieceId)
                continue;
            if (factory::classifyPiece(dp.name, dp.sourceId) == cls)
                return &dp;
        }
        return nullptr;
    };

    auto apply = [&](ShellSlotKind kind, int slot, const std::string &moduleId, const std::string &pieceId,
                     const juce::String &label, KitPiece fallback, int duplicateIndex)
    {
        auto *holder = shellSlotButton(kind, slot);
        if (holder == nullptr)
            return;

        const auto cls = kind == ShellSlotKind::kick
                             ? factory::PieceClass::kick
                             : (kind == ShellSlotKind::snare ? factory::PieceClass::snare
                                                             : factory::PieceClass::tom);

        if (const auto *dp = findPiece(moduleId, cls, pieceId))
        {
            holder->localBounds = { dp->bounds.getRight() - 20.0f, dp->bounds.getY() + 4.0f, 18.0f, 18.0f };
            holder->hasBounds = true;
        }
        else if (fallback != KitPiece::count)
        {
            const auto anchor = kitView.shellAnchor(fallback);
            if (anchor.x > 0.0f || anchor.y > 0.0f)
            {
                holder->localBounds = { anchor.x - 9.0f,
                                        anchor.y - 9.0f + static_cast<float>(duplicateIndex) * 21.0f,
                                        18.0f,
                                        18.0f };
                holder->hasBounds = true;
            }
        }

        holder->button->setTooltip(label + ": " + moduleActualName(moduleId));
        holder->button->setCustomSource(!moduleId.empty() && moduleId != "naked");

        if (canShow && holder->hasBounds)
        {
            holder->button->setBounds(juce::Rectangle<int>(
                juce::roundToInt(kitView.getX() + holder->localBounds.getX()),
                juce::roundToInt(kitView.getY() + holder->localBounds.getY()),
                juce::roundToInt(holder->localBounds.getWidth()),
                juce::roundToInt(holder->localBounds.getHeight())));
            holder->button->setVisible(true);
            holder->button->toFront(false);
        }
        else
        {
            holder->button->setVisible(false);
        }
    };

    auto visualPieceFor = [this](const std::string &moduleId, const std::string &pieceId)
    {
        if (moduleId.empty())
            return KitPiece::count;

        for (const auto &lp : processor.getCurrentKit().logicalPieces)
        {
            if (lp.sourceModule != moduleId)
                continue;
            if (!pieceId.empty() && lp.sourceId != pieceId)
                continue;

            for (const auto &zone : lp.zones)
            {
                if (zone.samplerIndex < 0)
                    continue;
                const auto piece = DrumKitView::pieceForRole(
                    processor.getSampler().instrumentRole(zone.samplerIndex));
                if (piece != KitPiece::count)
                    return piece;
            }
        }
        return KitPiece::count;
    };

    apply(ShellSlotKind::kick, 0, processor.getFactoryKickModule().toStdString(), {}, "Kick", KitPiece::kick, 0);
    apply(ShellSlotKind::snare, 0, processor.getFactorySnareModule().toStdString(), {}, "Snare", KitPiece::snare, 0);

    static const KitPiece tomPieces[factory::tomSlots] {
        KitPiece::tom1, KitPiece::tom2, KitPiece::tom3, KitPiece::tom4, KitPiece::tom5};

    std::array<std::string, factory::tomSlots> tomModuleIds;
    std::array<std::string, factory::tomSlots> tomPieceIds;
    std::array<KitPiece, factory::tomSlots> tomVisuals;
    std::array<bool, static_cast<size_t>(KitPiece::count)> usedVisual {};
    tomVisuals.fill(KitPiece::count);

    for (int slot = 0; slot < factory::tomSlots; ++slot)
    {
        tomModuleIds[static_cast<size_t>(slot)] = processor.getFactoryTomModule(slot).toStdString();

        if (const auto it = catalogs.find(tomModuleIds[static_cast<size_t>(slot)]); it != catalogs.end())
        {
            const auto toms = factory::tomsOf(it->second);
            const int ordinal = factory::tomOrdinalForSlot(tomModuleIds[static_cast<size_t>(slot)], slot);
            if (ordinal >= 0 && ordinal < static_cast<int>(toms.size()))
                tomPieceIds[static_cast<size_t>(slot)] = toms[static_cast<size_t>(ordinal)].id;
        }

        const auto visual = (tomModuleIds[static_cast<size_t>(slot)].empty()
                             || tomPieceIds[static_cast<size_t>(slot)].empty())
                                ? KitPiece::count
                                : visualPieceFor(tomModuleIds[static_cast<size_t>(slot)],
                                                 tomPieceIds[static_cast<size_t>(slot)]);
        if (visual != KitPiece::count)
        {
            tomVisuals[static_cast<size_t>(slot)] = visual;
            usedVisual[static_cast<size_t>(visual)] = true;
        }
    }

    for (int slot = 0; slot < factory::tomSlots; ++slot)
    {
        auto *holder = shellSlotButton(ShellSlotKind::tom, slot);
        auto fallback = tomVisuals[static_cast<size_t>(slot)];

        if (fallback == KitPiece::count)
        {
            // Empty slot: hide the chevron. It is off; there is no source to
            // assign until the configuration selects one.
            if (holder != nullptr && holder->button != nullptr)
            {
                holder->button->setVisible(false);
                holder->hasBounds = false;
            }
            continue;
        }

        apply(ShellSlotKind::tom,
              slot,
              tomModuleIds[static_cast<size_t>(slot)],
              tomPieceIds[static_cast<size_t>(slot)],
              "Tom " + juce::String(slot + 1),
              fallback,
              0);
    }
}

void Editor::showShellSlotMenu(ShellSlotKind kind, int slot)
{
    const auto &catalogs = processor.getFactoryCatalogs();

    const auto current = kind == ShellSlotKind::kick
                             ? processor.getFactoryKickModule().toStdString()
                             : (kind == ShellSlotKind::snare ? processor.getFactorySnareModule().toStdString()
                                                             : processor.getFactoryTomModule(slot).toStdString());

    auto nakedHasSnare2 = [&]()
    {
        const auto it = catalogs.find("naked");
        if (it == catalogs.end())
            return false;
        for (const auto &piece : it->second.pieces)
            if (piece.id == "snare_2")
                return true;
        return false;
    };

    auto available = [&](const std::string &id)
    {
        if (id == "naked2")
            return kind == ShellSlotKind::snare && nakedHasSnare2();

        if (id == "naked")
            return catalogs.count("naked") != 0;

        const auto it = catalogs.find(id);
        if (it == catalogs.end())
            return false;

        if (kind == ShellSlotKind::tom)
        {
            const int ordinal = factory::tomOrdinalForSlot(id, slot);
            return ordinal >= 0 && ordinal < static_cast<int>(factory::tomsOf(it->second).size());
        }

        const auto wanted = kind == ShellSlotKind::kick ? factory::PieceClass::kick : factory::PieceClass::snare;
        for (const auto &piece : it->second.pieces)
            if (piece.pieceClass == wanted)
                return true;
        return false;
    };

    std::vector<std::string> choices {"naked"};
    if (kind == ShellSlotKind::snare && nakedHasSnare2())
        choices.push_back("naked2");
    for (const auto &m : factory::modules())
        if (m.shells && available(m.id))
            choices.push_back(m.id);

    auto choiceLabel = [&](const std::string &id)
    {
        if (id == "naked")
            return kind == ShellSlotKind::snare ? juce::String("Naked Drums: Snare 1")
                                                : juce::String("Naked Drums");
        if (id == "naked2")
            return juce::String("Naked Drums: Snare 2");
        return juce::String(factory::moduleName(id));
    };

    juce::PopupMenu menu;
    const auto title = kind == ShellSlotKind::kick
                           ? juce::String("KICK SOURCE")
                           : (kind == ShellSlotKind::snare ? juce::String("SNARE SOURCE")
                                                           : "TOM " + juce::String(slot + 1) + " SOURCE");
    menu.addSectionHeader(title);

    for (int i = 0; i < static_cast<int>(choices.size()); ++i)
        menu.addItem(100 + i, choiceLabel(choices[static_cast<size_t>(i)]), true,
                     current == choices[static_cast<size_t>(i)]);

    menu.addSeparator();
    menu.addItem(999, "Off (no piece)", true, current.empty());

    auto *holder = shellSlotButton(kind, slot);
    if (holder == nullptr || holder->button == nullptr)
        return;

    juce::PopupMenu::Options opts;
    opts = opts.withTargetComponent(holder->button.get()).withParentComponent(this);
    menu.showMenuAsync(opts,
                       [this, kind, slot, choices](int result)
                       {
                           std::string chosen;
                           if (result >= 100 && result < 100 + static_cast<int>(choices.size()))
                               chosen = choices[static_cast<size_t>(result - 100)];
                           else if (result == 999)
                               chosen.clear();
                           else
                               return;

                           if (kind == ShellSlotKind::kick)
                               processor.setFactoryKickModule(juce::String(chosen));
                           else if (kind == ShellSlotKind::snare)
                               processor.setFactorySnareModule(juce::String(chosen));
                           else
                               processor.setFactoryTomModule(slot, juce::String(chosen));
                       });
}

void Editor::showFactoryConfigMenu()
{
    const auto configs = processor.getFactoryConfigurations();
    const auto &current = processor.getFactorySelection();

    auto matchesCurrent = [&current](const PluginProcessor::FactoryConfiguration &config)
    {
        const auto &s = config.selection;
        return s.kickModule == current.kickModule && s.snareModule == current.snareModule
               && s.cymbalsModule == current.cymbalsModule
               && s.tomModules == current.tomModules && s.disabled == current.disabled;
    };

    juce::PopupMenu menu;
    menu.addSectionHeader("FACTORY CONFIGURATIONS");
    int userCount = 0;
    for (int i = 0; i < static_cast<int>(configs.size()); ++i)
    {
        const auto &config = configs[static_cast<size_t>(i)];
        if (!config.factory)
        {
            if (userCount++ == 0)
            {
                menu.addSeparator();
                menu.addSectionHeader("USER CONFIGURATIONS");
            }
        }
        menu.addItem(1000 + i, config.name, true, matchesCurrent(config));
    }

    menu.addSeparator();
    menu.addItem(1, "Save Current Configuration...");

    juce::PopupMenu::Options opts;
    opts = opts.withTargetComponent(&configButton).withParentComponent(this);
    menu.showMenuAsync(opts,
                       [this, configs](int result)
                       {
                           if (result == 1)
                           {
                               promptSaveFactoryConfiguration();
                               return;
                           }
                           if (result >= 1000)
                           {
                               const int index = result - 1000;
                               if (index >= 0 && index < static_cast<int>(configs.size()))
                                   processor.applyFactoryConfiguration(configs[static_cast<size_t>(index)]);
                           }
                       });
}

void Editor::openSaveConfigurationPrompt()
{
    promptSaveFactoryConfiguration();
}

void Editor::promptSaveFactoryConfiguration()
{
    if (installOverlay == nullptr)
        return;

    juce::Component::SafePointer<Editor> safeThis(this);
    installOverlay->showPrompt(
        "Save Configuration",
        "Name this kit configuration:",
        "My Kit",
        [safeThis](const juce::String &name)
        {
            if (safeThis == nullptr)
                return;

            const auto path = safeThis->processor.saveFactoryConfiguration(name);
            safeThis->statusText = path.isNotEmpty() ? "Saved configuration '" + name + "'"
                                                     : "Could not save configuration";
            safeThis->repaint();
        });
}

void Editor::showFactoryPiecesMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("KIT PIECES");

    juce::PopupMenu cymbalMenu;
    cymbalMenu.addItem("Naked Drums", true,
                       processor.getFactoryCymbalsModule().equalsIgnoreCase("naked"), [this]
                       {
                           processor.setFactoryCymbalsModule("naked");
                       });
    for (const auto &module : factory::modules())
        if (module.cymbals && !factory::moduleKitPath(module.id).empty())
            cymbalMenu.addItem(juce::String(module.name), true,
                               processor.getFactoryCymbalsModule() == juce::String(module.id), [this, id = module.id]
                               {
                                   processor.setFactoryCymbalsModule(juce::String(id));
                               });
    menu.addSubMenu("Cymbals Source", cymbalMenu);
    menu.addSeparator();

    const auto &pieces = processor.getFactoryPieces();
    juce::String lastModule;
    for (int i = 0; i < static_cast<int>(pieces.size()); ++i)
    {
        const auto &piece = pieces[static_cast<size_t>(i)];
        if (piece.moduleId != lastModule)
        {
            menu.addSectionHeader(piece.moduleName);
            lastModule = piece.moduleId;
        }

        menu.addItem(1000 + i,
                     piece.name,
                     true,
                     processor.isFactoryPieceEnabled(piece.moduleId, piece.id));
    }

    if (pieces.empty())
        menu.addItem(9999, "No pieces available", false, false);

    juce::PopupMenu::Options opts;
    opts = opts.withTargetComponent(&factoryPiecesButton).withParentComponent(this);
    menu.showMenuAsync(opts,
                       [this](int result)
                       {
                           if (result < 1000)
                               return;

                           const auto index = result - 1000;
                           const auto &available = processor.getFactoryPieces();
                           if (index < 0 || index >= static_cast<int>(available.size()))
                               return;

                           const auto piece = available[static_cast<size_t>(index)];
                           processor.setFactoryPieceEnabled(
                               piece.moduleId,
                               piece.id,
                               !processor.isFactoryPieceEnabled(piece.moduleId, piece.id));
                       });
}

void Editor::showAboutCard()
{
    if (aboutCard == nullptr)
    {
        aboutCard = std::make_unique<AboutCard>();
        aboutCard->setTheme(theme);
        aboutCard->onClose = [this] { aboutCard->setVisible(false); };
        addChildComponent(*aboutCard);
    }

    aboutCard->setBounds(getLocalBounds());
    aboutCard->setVisible(true);
    aboutCard->toFront(true);
}

void Editor::setViewMode(EditorView mode)
{
    currentView = mode;
    const bool isKit = (currentView == EditorView::kitView);
    const bool isMixer = (currentView == EditorView::mixerView);
    const bool isMidi = (currentView == EditorView::midiView);
    const bool isLoops = (currentView == EditorView::loopsView);
    const bool isMinimal = theme.minimalStyle;

    if (edrumWizard != nullptr)
        edrumWizard->close();

    refreshHeaderButtonLabels();

    kitView.setVisible(isKit && !isMinimal);
    factoryPiecesButton.setVisible(isKit && !isMinimal);
    configButton.setVisible(isKit && !isMinimal);
    for (auto &slot : shellSlotButtons)
        if (slot != nullptr && slot->button != nullptr)
            slot->button->setVisible(isKit && !isMinimal && slot->hasBounds);
    if (minimalGrid != nullptr)
        minimalGrid->setVisible(isKit && isMinimal);
    kitSelectorButton.setVisible(isKit);
    instSelectorButton.setVisible(isKit);
    outBusButton.setVisible(isKit);
    for (auto &z : zoneButtons)
        z->setVisible(isKit);

    if (instVolumeKnob != nullptr)
        instVolumeKnob->setVisible(isKit);
    if (instPanKnob != nullptr)
        instPanKnob->setVisible(isKit);
    if (instPitchKnob != nullptr)
        instPitchKnob->setVisible(isKit);
    if (instDynamicsKnob != nullptr)
        instDynamicsKnob->setVisible(isKit);
    if (instAttackKnob != nullptr)
        instAttackKnob->setVisible(isKit);
    if (instDampKnob != nullptr)
        instDampKnob->setVisible(isKit);

    instCurveButton.setVisible(isKit);
    feelButton.setVisible(isKit);
    instCurvePreview.setVisible(isKit);
    instLearnButton.setVisible(isKit);
    instLayerButton.setVisible(isKit);
    if (!isKit)
        closeLayerDrawer();
    updateLayerButton();
    scope.setVisible(!isMinimal && isKit);
    if (masterVolumeKnob != nullptr)
        masterVolumeKnob->setVisible(isKit);

    if (mixerView != nullptr)
    {
        mixerView->setVisible(isMixer);
        if (isMixer)
            mixerView->refreshChannels();
    }

    if (midiPage != nullptr)
    {
        midiPage->setVisible(isMidi);
        if (isMidi)
            midiPage->refresh();
    }

    if (midiBrowser != nullptr)
    {
        midiBrowser->setVisible(isLoops);
        if (isLoops)
            midiBrowser->refreshIfNeeded();
    }

    refreshStudioDeckControls();
    resized();
    repaint();
}

bool Editor::keyPressed(const juce::KeyPress &key)
{
    if (key.getKeyCode() == juce::KeyPress::escapeKey
        && layerDrawer != nullptr && layerDrawer->isVisible())
    {
        closeLayerDrawer();
        return true;
    }

    // Developer toggle shortcut: Ctrl + Shift + E or Cmd + Shift + E
    if (key.getModifiers().isCommandDown() && key.getModifiers().isShiftDown()
        && (key.getKeyCode() == 'E' || key.getKeyCode() == 'e'))
    {
        kitView.setEditMode(!kitView.isEditMode());
        return true;
    }

    return false;
}

void Editor::mouseDown(const juce::MouseEvent &e)
{
    // Developer gesture: Alt-click or triple-click the top-left wordmark to toggle WYSIWYG edit mode
    const auto logoTarget = juce::Rectangle<float>(24.0f, 8.0f, 220.0f, 54.0f);
    if (logoTarget.contains(e.position) && (e.mods.isAltDown() || e.getNumberOfClicks() >= 3))
    {
        kitView.setEditMode(!kitView.isEditMode());
        return;
    }

    if (layerDrawer != nullptr && layerDrawer->isVisible()
        && !layerDrawer->getBounds().contains(e.getPosition()))
        closeLayerDrawer();
}

bool Editor::isInterestedInFileDrag(const juce::StringArray &files)
{
    for (const auto &f : files)
    {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".glorpkit" || ext == ".zip" || ext == ".xml" || ext == ".suitefactory")
            return true;
    }
    return false;
}

void Editor::filesDropped(const juce::StringArray &files, int /*x*/, int /*y*/)
{
    for (const auto &f : files)
    {
        const juce::File file(f);
        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".suitefactory")
        {
            startFactoryPackInstall(file);
            return;
        }
        if (ext == ".glorpkit" || ext == ".zip" || ext == ".xml")
        {
            processor.loadKit(f);
            break;
        }
    }
}

bool Editor::extractFactoryPackFiles(const juce::File &pack,
                                     const juce::File &configDir,
                                     PackInstallData &data,
                                     const std::function<void(double, const juce::String &)> &progress)
{
    data = {};

    if (!pack.existsAsFile())
    {
        data.error = "The selected factory pack could not be found.";
        return false;
    }

    char magic[512] = {};
    int magicBytes = 0;
    {
        juce::FileInputStream probe(pack);
        if (probe.openedOk())
            magicBytes = probe.read(magic, static_cast<int>(sizeof(magic)));
    }

    const bool isZip = magicBytes >= 2 && magic[0] == 'P' && magic[1] == 'K';
    const bool isTar = magicBytes == static_cast<int>(sizeof(magic))
                       && std::memcmp(magic + 257, "ustar", 5) == 0;

    DebugLog::instance().logInfo("PACK", "Opening " + pack.getFullPathName() + " ("
                                            + juce::String(pack.getSize()) + " bytes, "
                                            + (isZip ? "ZIP" : (isTar ? "tar" : "unknown")) + ")");
    if (!isZip && !isTar)
    {
        data.error = "This file is not a valid Suite factory pack.";
        DebugLog::instance().logInfo("PACK", "Rejected: unrecognised archive header.");
        return false;
    }

    // JUCE's ZIP reader predates reliable Zip64 support. The pack builder uses
    // tar above 4 GiB; reject an oversized ZIP before it is misread.
    constexpr juce::int64 zip32Limit = 4LL * 1024 * 1024 * 1024;
    if (isZip && pack.getSize() >= zip32Limit)
    {
        data.error = "This ZIP is larger than the supported 4 GB limit.\n"
                     "Rebuild it with PACK_FORMAT=tar (the release builder does this automatically).";
        DebugLog::instance().logInfo("PACK", "Rejected: ZIP archive is too large for ZIP32.");
        return false;
    }

    auto kitsDir = configDir.getChildFile("kits");
    if (!kitsDir.createDirectory())
    {
        data.error = "Could not create the kit folder:\n" + kitsDir.getFullPathName();
        return false;
    }

    const auto freeBytes = kitsDir.getBytesFreeOnVolume();
    const auto requiredBytes = pack.getSize() + 256LL * 1024 * 1024;
    if (freeBytes > 0 && requiredBytes > freeBytes)
    {
        data.error = "Not enough free disk space to install this pack.\n"
                     "Required: " + juce::File::descriptionOfSizeInBytes(requiredBytes)
                     + "\nFree: " + juce::File::descriptionOfSizeInBytes(freeBytes);
        DebugLog::instance().logInfo("PACK", "Rejected: insufficient disk space.");
        return false;
    }

    auto docsDir = configDir.getChildFile("pack_docs").getChildFile(pack.getFileNameWithoutExtension());

    const auto report = [&](double value, const juce::String &label)
    {
        if (progress)
            progress(juce::jlimit(0.0, 1.0, value), label);
    };

    int extracted = 0;
    juce::String packManifest;

    if (isZip)
    {
        juce::ZipFile zip(pack);
        if (zip.getNumEntries() <= 0)
        {
            data.error = "Could not read the ZIP archive.";
            return false;
        }

        juce::int64 totalBytes = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            auto *entry = zip.getEntry(i);
            if (entry == nullptr)
                continue;

            const auto originalName = juce::String(entry->filename).replaceCharacter('\\', '/');
            const auto name = juce::File(originalName).getFileName();
            if (name.equalsIgnoreCase("pack.txt") || name.endsWithIgnoreCase(".glorpkit")
                || isPackNotice(originalName, name))
                totalBytes += std::max<juce::int64>(0, entry->uncompressedSize);
        }
        totalBytes = std::max<juce::int64>(1, totalBytes);
        juce::int64 doneBytes = 0;

        juce::HeapBlock<char> buffer(1 << 20);

        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            auto *entry = zip.getEntry(i);
            if (entry == nullptr)
                continue;

            const auto originalName = juce::String(entry->filename).replaceCharacter('\\', '/');
            const auto name = juce::File(originalName).getFileName();
            if (name.equalsIgnoreCase("pack.txt"))
            {
                if (entry->uncompressedSize > 1024 * 1024)
                {
                    data.error = "The pack.txt manifest is too large.";
                    return false;
                }

                std::unique_ptr<juce::InputStream> input(zip.createStreamForEntry(i));
                if (input == nullptr)
                {
                    data.error = "Could not read pack.txt from this pack.";
                    return false;
                }
                packManifest = input->readEntireStreamAsString();
                doneBytes += std::max<juce::int64>(0, entry->uncompressedSize);
                report(static_cast<double>(doneBytes) / static_cast<double>(totalBytes), "Reading pack manifest");
                continue;
            }

            const bool isKit = name.endsWithIgnoreCase(".glorpkit");
            const bool isDoc = isPackNotice(originalName, name);
            if (!isKit && !isDoc)
                continue;

            if (isDoc && !docsDir.createDirectory())
            {
                data.error = "Could not create the pack documentation folder:\n"
                             + docsDir.getFullPathName();
                return false;
            }

            const auto target = isDoc ? docsDir.getChildFile(name) : kitsDir.getChildFile(name);
            const auto temp = target.getSiblingFile(target.getFileName() + ".part");
            std::unique_ptr<juce::InputStream> input(zip.createStreamForEntry(i));
            if (input == nullptr)
            {
                data.error = "Could not read " + name + " from this pack.";
                return false;
            }

            temp.deleteFile();
            {
                auto output = std::make_unique<juce::FileOutputStream>(temp);
                if (!output->openedOk())
                {
                    data.error = "Could not write " + temp.getFullPathName();
                    return false;
                }

                juce::int64 remaining = std::max<juce::int64>(0, entry->uncompressedSize);
                while (remaining > 0)
                {
                    const int chunk = static_cast<int>(std::min<juce::int64>(remaining, 1 << 20));
                    const int got = input->read(buffer.getData(), chunk);
                    if (got <= 0)
                    {
                        output.reset();
                        temp.deleteFile();
                        data.error = "The pack archive is truncated.";
                        return false;
                    }
                    if (!output->write(buffer.getData(), static_cast<size_t>(got)))
                    {
                        output.reset();
                        temp.deleteFile();
                        data.error = "Could not write " + temp.getFullPathName();
                        return false;
                    }
                    remaining -= got;
                    doneBytes += got;
                    report(static_cast<double>(doneBytes) / static_cast<double>(totalBytes),
                           "Extracting " + name);
                }
                output->flush();
            }

            if (target.getSize() > 0)
                target.deleteFile();
            if (!temp.moveFileTo(target))
            {
                temp.deleteFile();
                data.error = "Could not install " + target.getFullPathName();
                return false;
            }
            if (isKit)
            {
                if (target.getSize() <= 0)
                {
                    target.deleteFile();
                    data.error = "The pack contains an empty kit archive: " + name;
                    return false;
                }
                ++extracted;
            }
        }
    }
    else
    {
        if (!extractTarPack(pack, kitsDir, docsDir, packManifest, extracted, data.error, progress))
        {
            DebugLog::instance().logInfo("PACK", "Tar extraction failed: " + data.error);
            return false;
        }
    }

    DebugLog::instance().logInfo("PACK", "Extracted " + juce::String(extracted) + " kit archive(s).");
    if (extracted == 0)
    {
        data.error = "No .glorpkit files were found in this pack.";
        return false;
    }

    data.extracted = extracted;
    data.manifest = packManifest;
    report(1.0, "Pack extracted");
    return true;
}

bool Editor::finishFactoryPackInstall(PackInstallData data, juce::String &message, bool interactive)
{
    if (!data.error.isEmpty())
    {
        packInstallActive = false;
        message = data.error;
        DebugLog::instance().logInfo("PACK", "Install failed: " + message);
        if (interactive)
            showPackOverlayResult(false, "Suite Pack Problem", message);
        return false;
    }

    if (interactive)
        showPackOverlayProgress("Installing Suite Pack", "Registering expansion...", 0.97);

    juce::String registeredId;
    juce::String registeredName;
    juce::String registeredKit;
    bool manifestRejected = false;
    if (data.manifest.isNotEmpty())
    {
        for (const auto &line : juce::StringArray::fromLines(data.manifest))
        {
            const auto trimmed = line.trim();
            if (trimmed.isEmpty() || trimmed.startsWithChar('#'))
                continue;

            const int eq = trimmed.indexOfChar('=');
            if (eq < 0)
                continue;

            const auto key = trimmed.substring(0, eq).trim().toLowerCase();
            const auto value = trimmed.substring(eq + 1).trim();
            if (key == "id")
                registeredId = value;
            else if (key == "name")
                registeredName = value;
            else if (key == "kit")
                registeredKit = value;
        }

        const auto normalisedId = registeredId.trim().toLowerCase();
        registeredId = normalisedId.retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789-_");
        const bool cleanId = registeredId == normalisedId;
        const bool cleanKit = juce::File(registeredKit).getFileName() == registeredKit
                              && !registeredKit.contains("..")
                              && !registeredKit.containsChar('/')
                              && !registeredKit.containsChar('\\');

        const bool builtInId = registeredId == "naked" || registeredId == "naked2"
                               || registeredId == "crocell"
                               || registeredId == "drs" || registeredId == "salamander"
                               || registeredId == "monster";
        if (!cleanId || !cleanKit || registeredId.isEmpty() || registeredName.isEmpty()
            || registeredKit.isEmpty() || builtInId)
        {
            manifestRejected = true;
            registeredId.clear();
            registeredName.clear();
            registeredKit.clear();
        }
        else
        {
            auto packsDir = processor.getSettings().getConfigDirectory().getChildFile("factory_packs");
            if (!packsDir.createDirectory()
                || !packsDir.getChildFile(registeredId + ".txt").replaceWithText(data.manifest))
            {
                manifestRejected = true;
                registeredId.clear();
                registeredName.clear();
                registeredKit.clear();
            }
        }
    }

    processor.refreshKitList();

    const auto allModulesAvailable = [](const factory::Selection &selection)
    {
        for (const auto &id : selection.usedModules())
            if (id != "naked" && factory::moduleKitPath(id).empty())
                return false;
        return !factory::baseKitPath().empty();
    };

    const auto selectionIsNakedOnly = [](const factory::Selection &selection)
    {
        if (selection.kickModule != "naked" || selection.snareModule != "naked"
            || selection.cymbalsModule != "naked" || !selection.disabled.empty())
            return false;
        for (const auto &tom : selection.tomModules)
            if (!tom.empty() && tom != "naked")
                return false;
        return true;
    };

    // A sample-free plugin is Naked-only before its first factory pack. When
    // that full pack arrives, land on Studio Mix for the intended first-run
    // experience. An expansion pack never overrides the current selection.
    bool loaded = false;
    if (data.manifest.isEmpty() && selectionIsNakedOnly(processor.getFactorySelection()))
    {
        for (const auto &configuration : processor.getFactoryConfigurations())
            if (configuration.id == "studio" && allModulesAvailable(configuration.selection))
            {
                processor.applyFactoryConfiguration(configuration);
                loaded = true;
                break;
            }
    }

    if (!loaded && allModulesAvailable(processor.getFactorySelection()))
    {
        processor.loadFactoryKit();
        loaded = true;
    }
    else if (!loaded)
    {
        for (const auto &configuration : processor.getFactoryConfigurations())
        {
            if (!allModulesAvailable(configuration.selection))
                continue;
            processor.applyFactoryConfiguration(configuration);
            loaded = true;
            break;
        }
    }

    message = "Installed " + juce::String(data.extracted) + " factory kit"
              + (data.extracted == 1 ? "" : "s") + ".";
    if (registeredName.isNotEmpty())
    {
        message += "\nRegistered expansion '" + registeredName + "'.";
        if (factory::moduleKitPath(registeredId.toStdString()).empty())
            message += "\nManifest note: the kit '" + registeredKit
                       + "' was not found; install that kit or correct pack.txt.";
    }
    else if (manifestRejected)
        message += "\nThe pack.txt manifest needs a non-empty id, name and kit, and must not "
                   "reuse a built-in id (naked, crocell, drs, salamander, monster). "
                   "The kit was installed but not registered as an expansion.";
    if (loaded && processor.getLastKitError().isEmpty())
        message += "\nThe factory kit is ready.";
    else if (!processor.getLastKitError().isEmpty())
        message += "\nKit note: " + processor.getLastKitError();
    else
        message += "\nAdd the Naked Drums base pack to build the factory.";

    packInstallActive = false;
    kitChanged();

    if (interactive)
        showPackOverlayResult(true, "Suite Pack Installed", message);
    else
        statusText = message;

    DebugLog::instance().logInfo("PACK", message);
    return true;
}

void Editor::startFactoryPackInstall(const juce::File &pack)
{
    if (packInstallActive)
        return;

    packInstallActive = true;
    showPackOverlayProgress("Installing Suite Pack", "Opening " + pack.getFileName(), 0.0);

    auto safeThis = juce::Component::SafePointer<Editor>(this);
    auto configDir = processor.getSettings().getConfigDirectory();
    auto lastPercent = std::make_shared<std::atomic<int>>(-1);

    const bool launched = juce::Thread::launch(
        [safeThis, pack, configDir, lastPercent]()
        {
            PackInstallData data;
            const auto progress = [safeThis, lastPercent](double value, const juce::String &status)
            {
                const int percent = juce::roundToInt(value * 100.0);
                if (lastPercent->exchange(percent) == percent)
                    return;

                juce::MessageManager::callAsync(
                    [safeThis, value, status]
                    {
                        if (safeThis != nullptr)
                            safeThis->updateFactoryPackProgress(value, status);
                    });
            };

            const bool ok = Editor::extractFactoryPackFiles(pack, configDir, data, progress);
            if (!ok && data.error.isEmpty())
                data.error = "Could not install the suite pack.";

            juce::MessageManager::callAsync(
                [safeThis, data = std::move(data)]() mutable
                {
                    if (safeThis == nullptr)
                        return;

                    juce::String message;
                    safeThis->finishFactoryPackInstall(std::move(data), message, true);
                });
        });

    if (!launched)
    {
        packInstallActive = false;
        showPackOverlayResult(false, "Suite Pack Problem", "Could not start the pack installer.");
    }
}

bool Editor::installFactoryPackSync(const juce::File &pack, juce::String &message)
{
    PackInstallData data;
    if (!extractFactoryPackFiles(pack, processor.getSettings().getConfigDirectory(), data, {}))
    {
        message = data.error;
        return false;
    }
    return finishFactoryPackInstall(std::move(data), message, false);
}

bool Editor::installFactoryPackForTest(const juce::File &pack, juce::String &message)
{
    return installFactoryPackSync(pack, message);
}

void Editor::updateFactoryPackProgress(double progress, const juce::String &status)
{
    showPackOverlayProgress("Installing Suite Pack", status, progress);
}

void Editor::showPackOverlayProgress(const juce::String &title,
                                     const juce::String &status,
                                     double progress)
{
    if (installOverlay != nullptr)
        installOverlay->showProgress(title, status, progress);
}

void Editor::showPackOverlayResult(bool success, const juce::String &title, const juce::String &message)
{
    if (installOverlay != nullptr)
        installOverlay->showResult(success, title, message);
}

//==============================================================================
void Editor::buildHeaderMenu()
{
    addChildComponent(homeTabButton);
    addAndMakeVisible(viewToggleButton);
    addAndMakeVisible(midiMapButton);
    addAndMakeVisible(loopsButton);
    addAndMakeVisible(stopLoopButton);
    addAndMakeVisible(fileButton);
    addAndMakeVisible(presetsButton);
    addAndMakeVisible(midiButton);
    addAndMakeVisible(settingsButton);

    homeTabButton.onClick = [this] { setViewMode(EditorView::kitView); };

    viewToggleButton.onClick = [this]
    {
        if (theme.minimalStyle)
            setViewMode(EditorView::mixerView);
        else
            setViewMode(currentView == EditorView::mixerView ? EditorView::kitView : EditorView::mixerView);
    };

    midiMapButton.onClick = [this] { setViewMode(EditorView::midiView); };
    loopsButton.onClick = [this] { setViewMode(EditorView::loopsView); };
    stopLoopButton.onClick = [this]
    {
        if (midiBrowser != nullptr)
            midiBrowser->stopAudition();

        stopLoopButton.setActive(false);
    };

    auto showMenu = [this](juce::PopupMenu &m, juce::Component *target)
    {
        juce::PopupMenu::Options opts;
        opts = opts.withTargetComponent(target).withParentComponent(this);
        m.showMenuAsync(opts);
    };

    fileButton.onClick = [this, showMenu]
    {
        auto menu = buildFileMenu();
        showMenu(menu, &fileButton);
    };

    presetsButton.onClick = [this, showMenu]
    {
        auto menu = buildPresetsMenu();
        showMenu(menu, &presetsButton);
    };

    midiButton.onClick = [this, showMenu]
    {
        auto menu = buildMidiMenu();
        showMenu(menu, &midiButton);
    };

    settingsButton.onClick = [this, showMenu]
    {
        auto menu = buildSettingsMenu();
        showMenu(menu, &settingsButton);
    };
}

void Editor::promptLoadKitFile()
{
    auto chooser = std::make_shared<juce::FileChooser>(
        "Select DrumKit (.glorpkit, .xml, .zip)",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        "*.glorpkit;*.xml;*.zip",
        false,
        false,
        getTopLevelComponent());

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this, chooser](const juce::FileChooser &fc)
                         {
                             const auto chosen = fc.getResult();
                             if (chosen.existsAsFile())
                                 processor.loadKit(chosen.getFullPathName());
                         });
}

void Editor::openEDrumWizard()
{
    if (edrumWizard != nullptr)
    {
        edrumWizard->setBounds(getLocalBounds());
        edrumWizard->open();
        edrumWizard->toFront(true);
    }
}

juce::PopupMenu Editor::buildFileMenu()
{
    juce::PopupMenu menu;

    menu.addItem("Load DrumKit (.glorpkit, .xml)...", [this] { promptLoadKitFile(); });

    menu.addSeparator();

    // Discovered drumkits list
    const auto &kitList = processor.getKitList();
    if (!kitList.empty())
    {
        juce::PopupMenu kitsSubmenu;
        for (const auto &entry : kitList)
        {
            const juce::String path(entry.drumkitPath);
            const bool isCurrent = (processor.getSettings().lastKitPath == path);
            kitsSubmenu.addItem(entry.displayName, true, isCurrent, [this, path] { processor.loadKit(path); });
        }
        menu.addSubMenu("Available Kits", kitsSubmenu);
    }

    // Recent kits list
    const auto &recents = processor.getSettings().recentKits;
    if (!recents.isEmpty())
    {
        juce::PopupMenu recentsSubmenu;
        for (int i = 0; i < recents.size(); ++i)
        {
            const auto path = recents[i];
            const auto name = juce::File(path).getFileName();
            recentsSubmenu.addItem(name, [this, path] { processor.loadKit(path); });
        }
        menu.addSubMenu("Recent Kits", recentsSubmenu);
    }

    menu.addSeparator();

    menu.addItem("Add Kit Folder...",
                 [this]
                 {
                     auto chooser = std::make_shared<juce::FileChooser>(
                         "Select Folder Containing DrumKits",
                         juce::File::getSpecialLocation(juce::File::userHomeDirectory),
                         "",
                         false,
                         false,
                         getTopLevelComponent());

                     chooser->launchAsync(juce::FileBrowserComponent::openMode
                                              | juce::FileBrowserComponent::canSelectDirectories,
                                          [this, chooser](const juce::FileChooser &fc)
                                          {
                                              const auto chosen = fc.getResult();
                                              if (chosen.isDirectory())
                                              {
                                                  processor.getSettings().addKitPath(chosen.getFullPathName());
                                                  processor.getSettings().saveIfChanged();
                                                  processor.refreshKitList();
                                                  kitChanged();
                                              }
                                          });
                 });

    menu.addSeparator();

    const bool multiOut = processor.getSampler().isMultiOutMode();
    menu.addItem("Multi-Output Mode (16 Stems)",
                 true,
                 multiOut,
                 [this, multiOut]
                 {
                     processor.getSampler().setMultiOutMode(!multiOut);
                     statusText = (!multiOut) ? "Multi-out mode active (18 stereo buses)"
                                              : "Stereo mix mode active (all to 1-2)";
                     repaint();
                 });

    menu.addSeparator();
    menu.addItem("Panic (All Notes Off)", [this] { processor.getSampler().allNotesOff(); });

    return menu;
}

juce::PopupMenu Editor::buildPresetsMenu()
{
    juce::PopupMenu menu;
    const auto presets = MidiMap::availablePresets();
    bool addedUserSection = false;
    auto addPresetItem = [this](juce::PopupMenu &target, const MapPreset &preset)
    {
        const bool isCurrent = (processor.getSettings().lastMapPreset == preset.name);
        target.addItem(preset.name,
                       true,
                       isCurrent,
                       [this, preset]
                       {
                           processor.applyMapPreset(preset.name);
                           updateInstrumentDisplay();
                           statusText = "Applied preset: " + preset.name;
                           repaint();
                       });
    };
    auto isPrimaryPreset = [](const juce::String &name)
    {
        return name.equalsIgnoreCase("General MIDI") || name.equalsIgnoreCase("General MIDI (extended)")
               || name.equalsIgnoreCase("Toontrack / EZdrummer") || name.equalsIgnoreCase("GetGood Drums")
               || name.equalsIgnoreCase("Ugritone") || name.equalsIgnoreCase("Roland V-Drums");
    };

    juce::PopupMenu morePresets;
    for (const auto &preset : presets)
    {
        if (!preset.isBuiltIn)
        {
            if (!addedUserSection)
            {
                menu.addSeparator();
                addedUserSection = true;
            }
            addPresetItem(menu, preset);
            continue;
        }
        if (isPrimaryPreset(preset.name))
            addPresetItem(menu, preset);
        else
            addPresetItem(morePresets, preset);
    }
    if (morePresets.getNumItems() > 0)
        menu.addSubMenu("More", morePresets);

    menu.addSeparator();

    menu.addItem("Save Current Map As...", [this] { promptSaveMapPreset(); });

    menu.addItem("Rescan Presets",
                 [this]
                 {
                     statusText = "Presets rescanned";
                     repaint();
                 });

    menu.addSeparator();
    menu.addItem("MIDI Thru (No Kit)",
                 true,
                 processor.isMidiThruEnabled(),
                 [this]
                 {
                     const bool enabled = !processor.isMidiThruEnabled();
                     processor.setMidiThruEnabled(enabled);
                     statusText = enabled ? "MIDI Thru enabled: notes are remapped to the destination map"
                                          : "MIDI Thru disabled";
                     repaint();
                 });

    juce::PopupMenu destinations;
    for (const auto &preset : presets)
    {
        const bool isCurrent = processor.getMidiThruDestination().equalsIgnoreCase(preset.name);
        destinations.addItem(preset.name,
                             true,
                             isCurrent,
                             [this, preset]
                             {
                                 processor.setMidiThruDestination(preset.name);
                                 processor.setMidiThruEnabled(true);
                                 statusText = "MIDI Thru -> " + preset.name;
                                 repaint();
                             });
    }
    menu.addSubMenu("MIDI Thru Destination", destinations);

    menu.addItem("Close Kit (MIDI Thru)",
                 [this]
                 {
                     // This is the one-stop action for the no-kit mapper: it
                     // must enable MIDI Thru as well as unload the kit, or the
                     // virtual destination map is never built.
                     processor.setMidiThruEnabled(true);
                     processor.closeKit();
                     statusText = "MIDI Thru enabled. Kit closed; notes route to "
                                  + processor.getMidiThruDestination() + ".";
                     repaint();
                 });

    return menu;
}

void Editor::promptSaveMapPreset()
{
    if (installOverlay == nullptr)
        return;

    juce::Component::SafePointer<Editor> safeThis(this);
    installOverlay->showPrompt(
        "Save MIDI Map Preset",
        "Enter a name for this MIDI mapping preset:",
        processor.suggestedPresetSaveName(),
        [safeThis](const juce::String &name)
        {
            if (safeThis == nullptr)
                return;

            const auto savedPath = safeThis->processor.saveCustomMapPreset(name);
            if (savedPath.isNotEmpty())
            {
                safeThis->updateInstrumentDisplay();
                safeThis->statusText = "Saved preset '" + name + "'";
                safeThis->repaint();
            }
        });
}

juce::PopupMenu Editor::buildMidiMenu()
{
    juce::PopupMenu menu;
    auto &map = processor.getMidiMap();

    menu.addItem("E-Drum Setup Wizard...", [this] { openEDrumWizard(); });
    menu.addSeparator();

    const bool continuousCC4 = (processor.getSampler().getHiHatMode() == HiHatMode::continuousCC4);
    menu.addItem("Hi-Hat: Continuous CC#4 (E-Drum Crossfade)",
                 true,
                 continuousCC4,
                 [this]
                 {
                     processor.getSampler().setHiHatMode(HiHatMode::continuousCC4);
                     statusText = "Hi-Hat: Continuous CC#4 Mode active";
                     repaint();
                 });
    menu.addItem("Hi-Hat: Discrete Notes (DAW / Keyboard)",
                 true,
                 !continuousCC4,
                 [this]
                 {
                     processor.getSampler().setHiHatMode(HiHatMode::discreteNotes);
                     statusText = "Hi-Hat: Discrete Notes Mode active";
                     repaint();
                 });
    menu.addSeparator();

    menu.addItem("Panic (All Notes Off)", [this] { processor.getSampler().allNotesOff(); });
    menu.addSeparator();

    if (map.isLearning())
        menu.addItem("Cancel MIDI Learn",
                     [this]
                     {
                         processor.getMidiMap().cancelLearn();
                         learningInstrument = -1;
                         updateInstrumentDisplay();
                     });

    menu.addItem("Clear Note Map",
                 [this]
                 {
                     processor.getMidiMap().clearAssignments();
                     updateInstrumentDisplay();
                 });

    menu.addItem("Clear All MIDI Bindings",
                 [this]
                 {
                     processor.getMidiMap().clearBindings();
                     statusText = "MIDI bindings cleared";
                 });

    return menu;
}

juce::PopupMenu Editor::buildSettingsMenu()
{
    juce::PopupMenu menu;

    {
        auto &settings = processor.getSettings();
        juce::PopupMenu appearance;
        appearance.addItem("Dark Theme", true, settings.darkTheme, [this] { setDarkTheme(true); });
        appearance.addItem("Light Theme", true, !settings.darkTheme, [this] { setDarkTheme(false); });
        appearance.addSeparator();
        appearance.addItem("Dark Highlight Colour...", [this] { openAccentPicker(true); });
        appearance.addItem("Light Highlight Colour...", [this] { openAccentPicker(false); });
        menu.addSubMenu("Appearance", appearance);
        menu.addSeparator();
    }

    {
        juce::PopupMenu windowMenu;
        struct WindowOption
        {
            const char *label;
            float factor;
        };
        const WindowOption options[] = {
            {"100% (Standard)", 1.00f},
            {"125% (Large)", 1.25f},
            {"150% (Extra Large)", 1.50f},
        };
        const float curWindowScale = processor.getSettings().uiScale;
        for (const auto &opt : options)
        {
            const bool active = std::abs(curWindowScale - opt.factor) < 0.01f;
            windowMenu.addItem(opt.label,
                               true,
                               active,
                               [this, opt]
                               {
                                   applyWindowScale(opt.factor);
                                   statusText = juce::String("Window scale: ") + opt.label;
                                   repaint();
                               });
        }
        menu.addSubMenu("Window Scale", windowMenu);
    }

    {
        juce::PopupMenu scaleMenu;
        struct ScaleOption
        {
            const char *label;
            float factor;
        };
        const ScaleOption options[] = {
            {"90% (Compact)", 0.90f},
            {"100% (Standard)", 1.00f},
            {"115% (Large)", 1.15f},
            {"130% (Extra Large)", 1.30f},
        };
        const float curScale = processor.getSettings().uiTextScale;
        for (const auto &opt : options)
        {
            const bool active = std::abs(curScale - opt.factor) < 0.025f;
            scaleMenu.addItem(opt.label,
                              true,
                              active,
                              [this, opt]
                              {
                                  applyTextScale(opt.factor);
                                  statusText = juce::String("Text scale: ") + opt.label;
                                  repaint();
                              });
        }
        menu.addSubMenu("Text Size (UI Scale)", scaleMenu);
        menu.addSeparator();
    }

    {
        const bool fullWidth = processor.getSettings().fullWidthKitLayout;
        juce::PopupMenu layoutMenu;
        layoutMenu.addItem("Full Width + Studio Deck", true, fullWidth,
                           [this] { setFullWidthKitLayout(true); });
        layoutMenu.addItem("Classic Sidebar", true, !fullWidth,
                           [this] { setFullWidthKitLayout(false); });
        menu.addSubMenu("Kit View Layout", layoutMenu);
        menu.addSeparator();
    }

    const bool glEnabled = isOpenGlEnabled();
    menu.addItem("GPU Hardware Acceleration (OpenGL)",
                 true,
                 glEnabled,
                 [this, glEnabled]
                 {
                     setOpenGlEnabled(!glEnabled);
                     statusText = (!glEnabled) ? "OpenGL GPU rendering enabled" : "Software rendering active";
                     repaint();
                 });

    menu.addSeparator();
    menu.addItem("Reset All Instrument Controls",
                 [this]
                 {
                     processor.getSampler().resetInstrumentParams();
                     updateInstrumentDisplay();
                     repaint();
                 });

    menu.addItem(
        "Save / Open Debug Log...",
        [this]
        {
            auto &sampler = processor.getSampler();
            const auto &map = processor.getMidiMap();
            auto &engine = processor.getAudioEngine();

            juce::String report;
            report << "OS: " << juce::SystemStats::getOperatingSystemName()
                   << " | Arch: " << (juce::SystemStats::isOperatingSystem64Bit() ? "x86_64/64-bit" : "32-bit") << "\n"
                   << "Sample Rate: " << juce::String(engine.getCurrentSampleRate(), 1) << " Hz"
                   << " | Block Size: " << juce::String(engine.getCurrentBlockSize()) << " samples\n"
                   << "OpenGL: " << (isOpenGlEnabled() ? "ON" : "OFF") << "\n"
                   << "Suite theme | Text Scale: "
                   << juce::String(juce::roundToInt(glorp::getUiTextScale() * 100.0f)) << "%\n"
                   << "Window Size: " << juce::String(getWidth()) << "x" << juce::String(getHeight()) << "\n"
                   << "Hi-Hat Mode: "
                   << (sampler.getHiHatMode() == HiHatMode::continuousCC4 ? "Continuous CC#4" : "Discrete Notes")
                   << "\n"
                   << "Loaded Kit: " << processor.getCurrentKitPath() << " (" << juce::String(sampler.numInstruments())
                   << " instruments)\n"
                   << "Last Preset: " << processor.getSettings().lastMapPreset << "\n"
                   << "Instruments & MIDI Note Map:\n";

            for (int i = 0; i < sampler.numInstruments(); ++i)
            {
                const int note = map.noteForInstrument(i);
                report << "  [" << juce::String(i) << "] " << sampler.instrumentName(i) << " -> "
                       << (note >= 0 ? (juce::MidiMessage::getMidiNoteName(note, true, true, 3) + " (MIDI #"
                                        + juce::String(note) + ")")
                                     : juce::String("UNMAPPED"))
                       << "\n";
            }

            DebugLog::instance().writeDiagnosticReport(report);
            const auto logFile = DebugLog::instance().getLogFile();
            logFile.revealToUser();

            statusText = "Debug log saved: " + logFile.getFullPathName();
            repaint();

            juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::InfoIcon,
                                                   "Suite Drum Factory Debug Log",
                                                   "Diagnostic snapshot and live MIDI log saved to:\n\n"
                                                       + logFile.getFullPathName()
                                                       + "\n\nAttach this file when reporting issues on GitHub.",
                                                   "OK",
                                                   this);
        });

    menu.addSeparator();
    menu.addItem("About Suite Drum Factory", [this] { showAboutCard(); });

    return menu;
}

//==============================================================================
void Editor::buildControls()
{
    // Left Panel: Instrument Selector Button
    addAndMakeVisible(instSelectorButton);
    instSelectorButton.onClick = [this]
    {
        juce::PopupMenu menu;
        for (size_t i = 0; i < logicalInstruments.size(); ++i)
        {
            const auto &inst = logicalInstruments[i];
            menu.addItem(inst.name,
                         true,
                         static_cast<int>(i) == selectedLogicalIndex,
                         [this, i]
                         {
                             selectLogicalInstrument(static_cast<int>(i));
                             selectZone(static_cast<int>(i), 0, false);
                         });
        }

        juce::PopupMenu::Options opts;
        opts = opts.withTargetComponent(&instSelectorButton).withParentComponent(this);
        menu.showMenuAsync(opts);
    };

    // Kit Selector Dropdown Button (centered above drum kit graphic)
    addAndMakeVisible(kitSelectorButton);
    kitSelectorButton.onClick = [this]
    {
        juce::PopupMenu menu;
        const auto &kitList = processor.getKitList();
        const auto currentPath = processor.getCurrentKitPath();

        menu.addSectionHeader("AVAILABLE KITS");
        bool hasKits = false;
        for (const auto &entry : kitList)
        {
            if (!entry.valid)
                continue;

            hasKits = true;
            const juce::String path(entry.drumkitPath);
            const bool isCurrent = (path == currentPath);
            menu.addItem(entry.displayName, true, isCurrent, [this, path] { processor.loadKit(path); });
        }

        if (!hasKits)
            menu.addItem("(No kits found in scan folders)", false, false, nullptr);

        menu.addSeparator();
        menu.addItem("Browse for DrumKit (.glorpkit, .xml)...", [this] { promptLoadKitFile(); });

        menu.addItem("Rescan Kit Folders",
                     [this]
                     {
                         processor.refreshKitList();
                         kitChanged();
                     });

        juce::PopupMenu::Options opts;
        opts = opts.withTargetComponent(&kitSelectorButton).withParentComponent(this);
        menu.showMenuAsync(opts);
    };

    // Left Panel: Output Bus Selector Button
    addAndMakeVisible(outBusButton);
    outBusButton.onClick = [this]
    {
        if (logicalInstruments.empty() || selectedLogicalIndex < 0
            || selectedLogicalIndex >= static_cast<int>(logicalInstruments.size()))
            return;

        auto &inst = logicalInstruments[selectedLogicalIndex];
        juce::PopupMenu menu;

        for (int b = 0; b < config::MAX_OUTPUT_BUSES; ++b)
        {
            const juce::String busLabel = "Out " + juce::String(b * 2 + 1) + "/" + juce::String(b * 2 + 2)
                                          + (b == 0 ? " (Main / Stereo Mix)" : "");
            menu.addItem(
                busLabel,
                true,
                b == inst.outputBus,
                [this, b]
                {
                    if (selectedLogicalIndex >= 0 && selectedLogicalIndex < static_cast<int>(logicalInstruments.size()))
                    {
                        auto &currentInst = logicalInstruments[selectedLogicalIndex];
                        currentInst.outputBus = b;
                        outBusButton.setBusIndex(b);

                        for (const auto &z : currentInst.zones)
                            processor.setInstrumentOutputBus(z.samplerIndex, b);
                        statusText = currentInst.name + " routed to Out " + juce::String(b * 2 + 1) + "/"
                                     + juce::String(b * 2 + 2);
                        repaint();
                    }
                });
        }

        juce::PopupMenu::Options opts;
        opts = opts.withTargetComponent(&outBusButton).withParentComponent(this);
        menu.showMenuAsync(opts);
    };

    // Left Panel: 4 Knobs (2x2 Grid)
    instVolumeKnob = std::make_unique<Knob>("VOLUME");
    instVolumeKnob->setDoubleClickReturnValue(true, 0.5);
    addAndMakeVisible(*instVolumeKnob);

    instPanKnob = std::make_unique<Knob>("PAN");
    instPanKnob->setDoubleClickReturnValue(true, 0.5);
    addAndMakeVisible(*instPanKnob);

    instPitchKnob = std::make_unique<Knob>("PITCH");
    instPitchKnob->setDoubleClickReturnValue(true, 0.5);
    addAndMakeVisible(*instPitchKnob);

    instDynamicsKnob = std::make_unique<Knob>("DYN");
    instDynamicsKnob->setDoubleClickReturnValue(true, 0.5);
    addAndMakeVisible(*instDynamicsKnob);

    instPitchKnob->setLabel("TUNE");

    instAttackKnob = std::make_unique<Knob>("ATTACK", -1.0f, 1.0f, 0.0f, "");
    instAttackKnob->setDoubleClickReturnValue(true, 0.0);
    instAttackKnob->setBipolar(true);
    instAttackKnob->onValueChanged = [this](float v)
    {
        const int samplerIdx = getActiveSamplerIndex();
        if (samplerIdx < 0)
            return;
        auto p = processor.getSampler().getInstrumentParams(samplerIdx);
        p.attackAmount = juce::jlimit(-1.0f, 1.0f, v);
        processor.getSampler().setInstrumentParams(samplerIdx, p);
    };
    addAndMakeVisible(*instAttackKnob);

    instDampKnob = std::make_unique<Knob>("DAMP");
    instDampKnob->setDoubleClickReturnValue(true, 0.0);
    instDampKnob->onValueChanged = [this](float v)
    {
        const int samplerIdx = getActiveSamplerIndex();
        if (samplerIdx < 0)
            return;
        auto p = processor.getSampler().getInstrumentParams(samplerIdx);
        p.damping = juce::jlimit(0.0f, 1.0f, v);
        processor.getSampler().setInstrumentParams(samplerIdx, p);
    };
    addAndMakeVisible(*instDampKnob);

    // Left Panel: Velocity Curve Button & DrumGizmo-style Curve Preview
    addAndMakeVisible(instCurveButton);
    addAndMakeVisible(instCurvePreview);
    addChildComponent(instLayerButton);
    instLayerButton.onClick = [this]
    {
        const int slot = layerSlotForSelection();
        if (slot < 0)
            return;

        if (layerDrawer != nullptr && layerDrawer->isVisible() && layerDrawerSlot == slot)
            closeLayerDrawer();
        else
            openLayerDrawer(slot);
    };
    instCurvePreview.onClick = [this] { instCurveButton.triggerClick(); };
    addAndMakeVisible(feelButton);
    feelButton.onClick = [this] { showFeelPopup(); };
    instCurveButton.onClick = [this]
    {
        const int samplerIdx = getActiveSamplerIndex();
        if (samplerIdx < 0)
            return;

        const auto currentParams = processor.getSampler().getInstrumentParams(samplerIdx);
        juce::PopupMenu menu;
        menu.addSectionHeader("VELOCITY RESPONSE");
        menu.addItem("Linear (1:1 Natural)",
                     true,
                     currentParams.velocityCurve == VelocityCurve::linear,
                     [this, samplerIdx]
                     {
                         auto p = processor.getSampler().getInstrumentParams(samplerIdx);
                         p.velocityCurve = VelocityCurve::linear;
                         processor.getSampler().setInstrumentParams(samplerIdx, p);
                         updateInstrumentDisplay();
                     });
        menu.addItem("Logarithmic (Boost Soft Hits)",
                     true,
                     currentParams.velocityCurve == VelocityCurve::logarithmic,
                     [this, samplerIdx]
                     {
                         auto p = processor.getSampler().getInstrumentParams(samplerIdx);
                         p.velocityCurve = VelocityCurve::logarithmic;
                         processor.getSampler().setInstrumentParams(samplerIdx, p);
                         updateInstrumentDisplay();
                     });
        menu.addItem("Exponential (Tight / Hard Hits)",
                     true,
                     currentParams.velocityCurve == VelocityCurve::exponential,
                     [this, samplerIdx]
                     {
                         auto p = processor.getSampler().getInstrumentParams(samplerIdx);
                         p.velocityCurve = VelocityCurve::exponential;
                         processor.getSampler().setInstrumentParams(samplerIdx, p);
                         updateInstrumentDisplay();
                     });
        menu.addItem("S-Curve (Enhanced Mid-Dynamics)",
                     true,
                     currentParams.velocityCurve == VelocityCurve::sCurve,
                     [this, samplerIdx]
                     {
                         auto p = processor.getSampler().getInstrumentParams(samplerIdx);
                         p.velocityCurve = VelocityCurve::sCurve;
                         processor.getSampler().setInstrumentParams(samplerIdx, p);
                         updateInstrumentDisplay();
                     });

        juce::PopupMenu::Options opts;
        opts = opts.withTargetComponent(&instCurveButton).withParentComponent(this);
        menu.showMenuAsync(opts);
    };

    // Left Panel: Learn Button
    addAndMakeVisible(instLearnButton);
    instLearnButton.onClick = [this]
    {
        const int samplerIdx = getActiveSamplerIndex();
        if (samplerIdx >= 0)
            armLearn(samplerIdx);
    };

    // Bottom-Right: Master Volume Knob
    masterVolumeKnob = std::make_unique<Knob>("VOLUME");
    if (auto *p = processor.findParameter("masterLevel"))
    {
        masterVolumeKnob->setDoubleClickReturnValue(true, 0.8);
        masterVolumeKnob->attachToParameter(p);
    }
    addAndMakeVisible(*masterVolumeKnob);

    // Studio deck controls.
    instBleedKnob = std::make_unique<Knob>("BLEED", 0.0f, 1.0f, 0.15f, "");
    instBleedKnob->setDoubleClickReturnValue(true, 0.15);
    instBleedKnob->onValueChanged = [this](float v)
    {
        const int piece = selectedPieceIndex();
        if (piece < 0)
            return;
        auto p = processor.getSampler().getMicStripParams(piece);
        p.bleed = juce::jlimit(0.0f, 1.0f, v);
        processor.getSampler().setMicStripParams(piece, p);
        repaint();
    };
    addChildComponent(*instBleedKnob);

    studioOutputButton.setLabel("SUMS");
    studioOutputButton.setTheme(theme);
    studioOutputButton.onClick = [this]
    {
        const int piece = selectedPieceIndex();
        if (piece < 0)
            return;

        const int currentBus = processor.getSampler().getMicOutputBus(piece);
        juce::PopupMenu menu;
        menu.addSectionHeader("STRIP OUTPUT");
        for (int b = 0; b < config::MAX_OUTPUT_BUSES; ++b)
        {
            const auto label = b == 0
                                   ? juce::String("Internal Sums")
                                   : ("Direct Out " + juce::String(b * 2 + 1) + "/" + juce::String(b * 2 + 2));
            menu.addItem(label, true, b == currentBus, [this, piece, b]
            {
                processor.setMicOutputBus(piece, b);
                updateInstrumentDisplay();
                repaint();
            });
        }
        juce::PopupMenu::Options opts;
        opts = opts.withTargetComponent(&studioOutputButton).withParentComponent(this);
        menu.showMenuAsync(opts);
    };
    addChildComponent(studioOutputButton);

    studioOpenStripButton.setLabel("OPEN STRIP");
    studioOpenStripButton.setTheme(theme);
    studioOpenStripButton.onClick = [this]
    {
        const int piece = selectedPieceIndex();
        if (piece < 0 || mixerView == nullptr)
            return;
        setViewMode(EditorView::mixerView);
        mixerView->focusChannel(piece);
    };
    addChildComponent(studioOpenStripButton);

    auto backdrop = std::make_unique<StudioDeckBackdropComponent>();
    backdrop->onPaint = [this](juce::Graphics &g)
    {
        g.saveState();
        g.addTransform(juce::AffineTransform::translation(-studioDeckRect.getX(), -studioDeckRect.getY()));
        drawStudioDeck(g);
        g.restoreState();
    };
    studioDeckBackdrop = std::move(backdrop);
    addChildComponent(*studioDeckBackdrop);
    bringStudioDeckToFront();

    bindInstrumentKnobs();
    updateInstrumentDisplay();
    refreshStudioDeckControls();
}

void Editor::buildLogicalInstruments()
{
    logicalInstruments.clear();
    const auto &sampler = processor.getSampler();
    const int count = sampler.numInstruments();

    if (count == 0)
    {
        LogicalInstrument dummy;
        dummy.name = "SNARE";
        dummy.piece = KitPiece::snare;
        dummy.zones.push_back({0, "Snare"});
        logicalInstruments.push_back(dummy);
        rebuildZoneButtons();
        return;
    }

    if (processor.getCurrentKit().isNativeGlorpKit)
    {
        for (const auto &p : processor.getCurrentKit().logicalPieces)
        {
            LogicalInstrument li;
            li.name = juce::String(p.name);
            li.piece = DrumKitView::pieceForName(p.name);
            if (li.piece == KitPiece::count)
                li.piece = DrumKitView::pieceForName(p.id);

            // Factory pieces carry a stable role; use it instead of the module's
            // file name so Crocell FTom1 lands on tom.3 and DRS Tom 3 on tom.3.
            for (const auto &z : p.zones)
            {
                if (z.samplerIndex < 0)
                    continue;
                const auto rolePiece = DrumKitView::pieceForRole(sampler.instrumentRole(z.samplerIndex));
                if (rolePiece != KitPiece::count)
                {
                    li.piece = rolePiece;
                    break;
                }
            }
            // Do not fall back to the graphic for named pieces. Auxiliary
            // pieces often reuse a snare/crash graphic (cowbell, stick click,
            // hand clap), and that made the classic kit view trigger them when
            // the actual snare was clicked.
            li.outputBus = p.outputBus;
            for (const auto &z : p.zones)
                li.zones.push_back({z.samplerIndex, juce::String(z.name)});
            logicalInstruments.push_back(std::move(li));
        }
        selectedLogicalIndex = juce::jlimit(0, static_cast<int>(logicalInstruments.size()) - 1, selectedLogicalIndex);
        rebuildZoneButtons();
        return;
    }

    const auto parseParent = [](const juce::String &rawName) -> std::pair<juce::String, juce::String>
    {
        const auto trimmed = rawName.trim();
        if (trimmed.isEmpty())
            return {"Drum", "Drum"};

        // 1. Specific multi-zone snare pieces
        if (trimmed.equalsIgnoreCase("RimClick") || trimmed.equalsIgnoreCase("CrossStick")
            || trimmed.equalsIgnoreCase("Rimshot") || trimmed.equalsIgnoreCase("SnareRimShot")
            || trimmed.equalsIgnoreCase("SnareRim") || trimmed.equalsIgnoreCase("SnareRest")
            || trimmed.startsWithIgnoreCase("Snare"))
        {
            juce::String zone = trimmed;
            if (zone.startsWithIgnoreCase("Snare") && zone.length() > 5)
                zone = zone.substring(5);
            return {"Snare", zone};
        }

        // 2. Toms with numbers and zones (Tom1Head, Tom1Rim, Tom2Head, Tom2Rim, FTomHead, FTomRim)
        if (trimmed.startsWithIgnoreCase("Tom1"))
        {
            juce::String zone = trimmed.length() > 4 ? trimmed.substring(4) : "Tom1";
            return {"Tom 1", zone};
        }
        if (trimmed.startsWithIgnoreCase("Tom2"))
        {
            juce::String zone = trimmed.length() > 4 ? trimmed.substring(4) : "Tom2";
            return {"Tom 2", zone};
        }
        if (trimmed.startsWithIgnoreCase("FTom") || trimmed.startsWithIgnoreCase("FloorTom"))
        {
            juce::String zone = trimmed;
            if (zone.startsWithIgnoreCase("FloorTom") && zone.length() > 8)
                zone = zone.substring(8);
            else if (zone.startsWithIgnoreCase("FTom") && zone.length() > 4)
                zone = zone.substring(4);
            return {"Floor Tom", zone};
        }

        // 3. Crash 1 and Crash 2 with zones (Crash1Edge, Crash1Bow, Crash1Choke, Crash2Edge, etc.)
        if (trimmed.startsWithIgnoreCase("Crash1"))
        {
            juce::String zone = trimmed.length() > 6 ? trimmed.substring(6) : "Crash1";
            return {"Crash 1", zone};
        }
        if (trimmed.startsWithIgnoreCase("Crash2"))
        {
            juce::String zone = trimmed.length() > 6 ? trimmed.substring(6) : "Crash2";
            return {"Crash 2", zone};
        }

        // 4. Ride with zones (RideBow, RideBell, RideEdge, RideChoke, RideRBell, RideR)
        if (trimmed.startsWithIgnoreCase("RideR") && trimmed.length() > 5)
            return {"RideR", trimmed.substring(5)};
        if (trimmed.startsWithIgnoreCase("Ride") && trimmed.length() > 4 && !trimmed.equalsIgnoreCase("RideR"))
            return {"Ride", trimmed.substring(4)};

        // 5. Hihat with zones (HihatClosed, HihatSemiOpen, HihatOpen, HihatPedal)
        if (trimmed.startsWithIgnoreCase("Hihat") && trimmed.length() > 5)
            return {"Hihat", trimmed.substring(5)};

        // 6. If name ends with digit(s) (e.g. Tom1, Tom2, FTom1, FTom2) -> individual instrument
        const juce::juce_wchar lastChar = trimmed[trimmed.length() - 1];
        if (juce::CharacterFunctions::isDigit(lastChar))
            return {trimmed, trimmed};

        // 7. If starts with known L/R prefix (e.g. ChinaL, ChinaR, CrashL, CrashR, KDrumL, KDrumR, RideR, SplashL,
        // SplashR)
        const char *knownLR[] = {"ChinaL",
                                 "ChinaR",
                                 "CrashL",
                                 "CrashR",
                                 "KDrumL",
                                 "KDrumR",
                                 "RideL",
                                 "RideR",
                                 "SplashL",
                                 "SplashR",
                                 "KickL",
                                 "KickR",
                                 nullptr};
        for (int i = 0; knownLR[i] != nullptr; ++i)
        {
            if (trimmed.startsWithIgnoreCase(knownLR[i]))
            {
                juce::String parent = knownLR[i];
                juce::String zone = trimmed;
                if (zone.length() > parent.length())
                    zone = zone.substring(parent.length());
                return {parent, zone};
            }
        }

        // 8. Known base roots with multi-zones
        const char *knownRoots[] = {"Snare",
                                    "Hihat",
                                    "HiHat",
                                    "Ride",
                                    "Kick",
                                    "KDrum",
                                    "Crash",
                                    "China",
                                    "Splash",
                                    "Cowbell",
                                    "Tambourine",
                                    nullptr};
        for (int i = 0; knownRoots[i] != nullptr; ++i)
        {
            if (trimmed.startsWithIgnoreCase(knownRoots[i]))
            {
                juce::String parent = knownRoots[i];
                if (parent.equalsIgnoreCase("hihat"))
                    parent = "Hihat";
                juce::String zone = trimmed;
                if (zone.length() > parent.length())
                    zone = zone.substring(parent.length());
                return {parent, zone};
            }
        }

        // 9. Default: parent is trimmed
        return {trimmed, trimmed};
    };

    for (int i = 0; i < count; ++i)
    {
        const auto rawName = sampler.instrumentName(i);
        auto [parentName, zoneName] = parseParent(rawName);

        int matchIdx = -1;
        for (size_t k = 0; k < logicalInstruments.size(); ++k)
        {
            if (logicalInstruments[k].name.equalsIgnoreCase(parentName))
            {
                matchIdx = static_cast<int>(k);
                break;
            }
        }

        if (matchIdx < 0)
        {
            LogicalInstrument newInst;
            newInst.name = parentName;
            newInst.piece = DrumKitView::pieceForName(rawName);
            if (newInst.piece == KitPiece::count)
                newInst.piece = DrumKitView::pieceForName(parentName);
            newInst.outputBus = sampler.getInstrumentBus(i);
            newInst.zones.push_back({i, zoneName});
            logicalInstruments.push_back(newInst);
        }
        else
        {
            logicalInstruments[matchIdx].zones.push_back({i, zoneName});
            if (logicalInstruments[matchIdx].piece == KitPiece::count)
            {
                auto p = DrumKitView::pieceForName(rawName);
                if (p != KitPiece::count)
                    logicalInstruments[matchIdx].piece = p;
            }
        }
    }

    for (auto &inst : logicalInstruments)
        if (!inst.zones.empty())
            inst.outputBus = sampler.getInstrumentBus(inst.zones.front().samplerIndex);

    selectedLogicalIndex = juce::jlimit(0, static_cast<int>(logicalInstruments.size()) - 1, selectedLogicalIndex);
    rebuildZoneButtons();
    syncMinimalGridItems();
}

void Editor::syncMinimalGridItems()
{
    if (minimalGrid == nullptr)
        return;

    std::vector<MinimalInstrumentGrid::Item> gridItems;
    gridItems.reserve(logicalInstruments.size());

    for (size_t i = 0; i < logicalInstruments.size(); ++i)
    {
        const auto &inst = logicalInstruments[i];
        MinimalInstrumentGrid::Item item;
        item.name = inst.name;
        item.zoneCount = static_cast<int>(inst.zones.size());
        item.outputBus = inst.outputBus;

        int samplerIdx = -1;
        if (!inst.zones.empty())
        {
            const int zi = juce::jlimit(0, static_cast<int>(inst.zones.size()) - 1, inst.selectedZoneIndex);
            item.activeZoneName = inst.zones[static_cast<size_t>(zi)].zoneName;
            samplerIdx = inst.zones[static_cast<size_t>(zi)].samplerIndex;
        }

        if (samplerIdx >= 0)
        {
            const int note = processor.getMidiMap().noteForInstrument(samplerIdx);
            if (note >= 0)
                item.midiNoteText = juce::MidiMessage::getMidiNoteName(note, true, true, 3) + " " + juce::String(note);
            else
                item.midiNoteText = "--";
        }

        gridItems.push_back(std::move(item));
    }

    minimalGrid->setItems(std::move(gridItems));
    minimalGrid->setSelectedIndex(selectedLogicalIndex);
}

void Editor::rebuildZoneButtons()
{
    for (auto &btn : zoneButtons)
        removeChildComponent(btn.get());

    zoneButtons.clear();

    if (logicalInstruments.empty() || selectedLogicalIndex < 0
        || selectedLogicalIndex >= static_cast<int>(logicalInstruments.size()))
        return;

    const auto &inst = logicalInstruments[selectedLogicalIndex];
    for (size_t i = 0; i < inst.zones.size(); ++i)
    {
        const bool active = (static_cast<int>(i) == inst.selectedZoneIndex);
        auto btn = std::make_unique<ZoneButton>(inst.zones[i].zoneName, active);
        const int zoneIdx = static_cast<int>(i);

        btn->onClick = [this, zoneIdx] { selectZone(selectedLogicalIndex, zoneIdx, true); };

        btn->setTheme(theme);
        if (currentView == EditorView::kitView)
            addAndMakeVisible(*btn);
        else
            addChildComponent(*btn);
        zoneButtons.push_back(std::move(btn));
    }

    resized();
}

int Editor::getActiveSamplerIndex() const
{
    if (logicalInstruments.empty() || selectedLogicalIndex < 0
        || selectedLogicalIndex >= static_cast<int>(logicalInstruments.size()))
        return -1;

    const auto &inst = logicalInstruments[selectedLogicalIndex];
    if (inst.zones.empty() || inst.selectedZoneIndex < 0
        || inst.selectedZoneIndex >= static_cast<int>(inst.zones.size()))
        return -1;

    return inst.zones[inst.selectedZoneIndex].samplerIndex;
}

void Editor::selectLogicalInstrument(int index)
{
    if (logicalInstruments.empty())
        return;

    selectedLogicalIndex = juce::jlimit(0, static_cast<int>(logicalInstruments.size()) - 1, index);
    instSelectorButton.setInstrumentName(logicalInstruments[selectedLogicalIndex].name);
    outBusButton.setBusIndex(logicalInstruments[selectedLogicalIndex].outputBus);

    rebuildZoneButtons();
    selectZone(selectedLogicalIndex, logicalInstruments[selectedLogicalIndex].selectedZoneIndex, false);
}

void Editor::selectZone(int logicalIndex, int zoneIndex, bool triggerPreview)
{
    if (logicalInstruments.empty())
        return;

    selectedLogicalIndex = juce::jlimit(0, static_cast<int>(logicalInstruments.size()) - 1, logicalIndex);
    auto &inst = logicalInstruments[selectedLogicalIndex];

    if (!inst.zones.empty())
        inst.selectedZoneIndex = juce::jlimit(0, static_cast<int>(inst.zones.size()) - 1, zoneIndex);
    else
        inst.selectedZoneIndex = 0;

    for (size_t i = 0; i < zoneButtons.size(); ++i)
        zoneButtons[i]->setActive(static_cast<int>(i) == inst.selectedZoneIndex);

    bindInstrumentKnobs();
    updateInstrumentDisplay();

    const int samplerIdx = getActiveSamplerIndex();
    if (triggerPreview && samplerIdx >= 0)
    {
        const auto note = processor.getMidiMap().noteForInstrument(samplerIdx);
        const int midiNote = (note >= 0) ? note : 36;
        processor.getSampler().noteOn(samplerIdx, midiNote, 1.0f, processor.getSampler().currentSamplePosition());
        if (!theme.minimalStyle)
        {
            scope.hitReceived(inst.name, inst.piece, midiNote, 1.0f);

            if (!kitView.triggerHitForSamplerIndex(samplerIdx, 1.0f))
            {
                if (inst.piece != KitPiece::count)
                    kitView.triggerHitForPiece(inst.piece, 1.0f);
            }
        }
        else if (minimalGrid != nullptr)
        {
            minimalGrid->triggerItemHit(selectedLogicalIndex, 1.0f);
        }
    }

    if (minimalGrid != nullptr)
        minimalGrid->setSelectedIndex(selectedLogicalIndex);

    repaint();
}

void Editor::selectInstrument(int samplerIndex)
{
    for (size_t l = 0; l < logicalInstruments.size(); ++l)
    {
        for (size_t z = 0; z < logicalInstruments[l].zones.size(); ++z)
        {
            if (logicalInstruments[l].zones[z].samplerIndex == samplerIndex)
            {
                selectLogicalInstrument(static_cast<int>(l));
                selectZone(static_cast<int>(l), static_cast<int>(z), false);
                return;
            }
        }
    }
}

void Editor::bindInstrumentKnobs()
{
    const int samplerIdx = getActiveSamplerIndex();
    if (samplerIdx < 0)
        return;

    const auto prefix = "inst" + juce::String(samplerIdx) + ".";

    if (auto *p = processor.findParameter(prefix + "level"))
        instVolumeKnob->attachToParameter(p);

    if (auto *p = processor.findParameter(prefix + "pan"))
        instPanKnob->attachToParameter(p);

    if (auto *p = processor.findParameter(prefix + "pitch"))
        instPitchKnob->attachToParameter(p);

    if (auto *p = processor.findParameter(prefix + "dynamics"))
        instDynamicsKnob->attachToParameter(p);
}


void Editor::showFeelPopup()
{
    const int samplerIdx = getActiveSamplerIndex();
    if (samplerIdx < 0)
        return;

    auto panel = std::make_unique<FeelPanel>(processor, samplerIdx);
    juce::CallOutBox::launchAsynchronously(std::move(panel), getScreenBounds(), nullptr);
}

void Editor::updateInstrumentDisplay()
{
    if (logicalInstruments.empty() || selectedLogicalIndex < 0
        || selectedLogicalIndex >= static_cast<int>(logicalInstruments.size()))
        return;

    const auto &inst = logicalInstruments[selectedLogicalIndex];
    instSelectorButton.setInstrumentName(inst.name);
    outBusButton.setBusIndex(inst.outputBus);

    const int samplerIdx = getActiveSamplerIndex();
    if (samplerIdx >= 0)
    {
        const auto params = processor.getSampler().getInstrumentParams(samplerIdx);
        instCurveButton.setCurve(params.velocityCurve);
        instCurvePreview.setCurve(params.velocityCurve);
        instAttackKnob->setValue(params.attackAmount);
        instDampKnob->setNormalized(params.damping);
    }

    const bool isLearningThis = (learningInstrument >= 0 && learningInstrument == samplerIdx);
    instLearnButton.setLearning(isLearningThis);
    syncMinimalGridItems();
    updateLayerButton();

    const int piece = selectedPieceIndex();
    if (instBleedKnob != nullptr)
    {
        instBleedKnob->setEnabled(piece >= 0);
        if (piece >= 0)
            instBleedKnob->setValue(processor.getSampler().getMicStripParams(piece).bleed);
    }

    if (piece >= 0)
    {
        const int outBus = processor.getSampler().getMicOutputBus(piece);
        studioOutputButton.setLabel(outBus == 0 ? "SUMS"
                                                : ("OUT " + juce::String(outBus * 2 + 1) + "/"
                                                   + juce::String(outBus * 2 + 2)));
    }
    else
    {
        studioOutputButton.setLabel("SUMS");
    }
}

bool Editor::studioDeckActive() const
{
    return currentView == EditorView::kitView
           && !theme.minimalStyle
           && processor.getSettings().fullWidthKitLayout
           && !logicalInstruments.empty()
           && studioDeckBackdrop != nullptr;
}

void Editor::setFullWidthKitLayout(bool fullWidth)
{
    auto &settings = processor.getSettings();
    if (settings.fullWidthKitLayout == fullWidth)
        return;

    settings.fullWidthKitLayout = fullWidth;
    settings.markDirty();
    settings.saveIfChanged();

    refreshStudioDeckControls();
    resized();
    repaint();
}

void Editor::refreshStudioDeckControls()
{
    const bool isKit = currentView == EditorView::kitView;
    const bool studio = studioDeckActive();

    const auto setStudioOnlyVisible = [studio](juce::Component *c)
    {
        if (c != nullptr)
            c->setVisible(studio);
    };

    if (studioDeckBackdrop != nullptr)
        studioDeckBackdrop->setVisible(studio);

    if (!studio)
    {
        setStudioOnlyVisible(instBleedKnob.get());
        setStudioOnlyVisible(&studioOutputButton);
        setStudioOnlyVisible(&studioOpenStripButton);
    }

    if (theme.minimalStyle)
        return;

    if (!studio)
    {
        if (!isKit)
            return;

        instSelectorButton.setVisible(true);
        outBusButton.setVisible(true);
        for (auto &z : zoneButtons)
            z->setVisible(true);

        for (auto *knob : {instVolumeKnob.get(), instPanKnob.get(), instPitchKnob.get(),
                           instDynamicsKnob.get(), instAttackKnob.get(), instDampKnob.get()})
            if (knob != nullptr)
                knob->setVisible(true);

        instCurveButton.setVisible(true);
        feelButton.setVisible(true);
        instCurvePreview.setVisible(true);
        instLearnButton.setVisible(true);
        instLayerButton.setVisible(true);
        scope.setVisible(true);
        return;
    }

    instSelectorButton.setVisible(true);
    outBusButton.setVisible(false);

    for (auto &z : zoneButtons)
        z->setVisible(true);

    for (auto *knob : {instVolumeKnob.get(), instPanKnob.get(), instPitchKnob.get(),
                       instDynamicsKnob.get(), instAttackKnob.get(), instDampKnob.get()})
        if (knob != nullptr)
            knob->setVisible(true);

    instCurveButton.setVisible(true);
    feelButton.setVisible(true);
    instCurvePreview.setVisible(true);
    instLearnButton.setVisible(true);
    instLayerButton.setVisible(true);

    if (instBleedKnob != nullptr)
        instBleedKnob->setVisible(processor.getSampler().isFactoryPieceMode());
    studioOutputButton.setVisible(true);
    studioOpenStripButton.setVisible(true);

    scope.setVisible(false);
    if (masterVolumeKnob != nullptr)
        masterVolumeKnob->setVisible(true);
}

void Editor::bringStudioDeckToFront()
{
    if (studioDeckBackdrop != nullptr)
        studioDeckBackdrop->toFront(false);

    const auto bring = [](juce::Component *component)
    {
        if (component != nullptr)
            component->toFront(false);
    };

    bring(instBleedKnob.get());
    bring(&studioOutputButton);
    bring(&studioOpenStripButton);
    bring(&instSelectorButton);
    bring(&outBusButton);
    bring(instVolumeKnob.get());
    bring(instPanKnob.get());
    bring(instPitchKnob.get());
    bring(instDynamicsKnob.get());
    bring(instAttackKnob.get());
    bring(instDampKnob.get());
    bring(&instCurveButton);
    bring(&feelButton);
    bring(&instCurvePreview);
    bring(&instLearnButton);
    bring(&instLayerButton);
    bring(masterVolumeKnob.get());
    for (auto &z : zoneButtons)
        bring(z.get());
}

int Editor::selectedPieceIndex() const
{
    const int samplerIndex = getActiveSamplerIndex();
    return samplerIndex >= 0 ? processor.getSampler().micStripForInstrument(samplerIndex) : -1;
}

int Editor::countInserts(bool bus, int channel) const
{
    int count = 0;
    for (int slot = 0; slot < InsertChain::slotCount; ++slot)
        if (processor.getSampler().getInsertState(bus, channel, slot).type != InsertType::none)
            ++count;
    return count;
}

void Editor::armLearn(int samplerIndex)
{
    if (samplerIndex < 0)
        return;

    auto &map = processor.getMidiMap();
    if (learningInstrument == samplerIndex)
    {
        map.cancelLearn();
        learningInstrument = -1;
        statusText = "MIDI learn cancelled";
    }
    else
    {
        learningInstrument = samplerIndex;
        map.beginLearn("note" + std::to_string(samplerIndex), true);
        statusText = "MIDI learn armed - hit your drum pad";
    }

    updateInstrumentDisplay();
    repaint();
}

juce::String Editor::noteLabelFor(int samplerIndex) const
{
    if (samplerIndex < 0)
        return "--";

    const auto note = processor.getMidiMap().noteForInstrument(samplerIndex);
    if (note < 0)
        return "--";

    return juce::MidiMessage::getMidiNoteName(note, true, true, 3);
}

void Editor::kitChanged()
{
    kitErrorText = processor.getLastKitError();

    juce::String title = processor.getSampler().kitTitleString();
    if (title.isEmpty())
    {
        const auto p = processor.getCurrentKitPath();
        if (p.isNotEmpty())
            title = juce::File(p).getParentDirectory().getFileName();
        else
            title = "SUITE STARTER KIT";
    }
    kitSelectorButton.setKitName(title);

    buildLogicalInstruments();

    std::vector<juce::String> names;
    for (int i = 0; i < processor.getSampler().numInstruments(); ++i)
        names.push_back(processor.getSampler().instrumentName(i));

    kitView.setInstrumentNames(names);
    kitView.applyKitVisuals(processor.getCurrentKit());

    std::array<bool, static_cast<size_t>(KitPiece::count)> enabled;
    enabled.fill(true);
    if (processor.getSampler().isFactoryPieceMode())
    {
        enabled.fill(false);
        for (int i = 0; i < processor.getSampler().numInstruments(); ++i)
        {
            auto piece = DrumKitView::pieceForRole(processor.getSampler().instrumentRole(i));
            if (piece == KitPiece::count)
                piece = DrumKitView::pieceForName(processor.getSampler().instrumentName(i));
            if (piece != KitPiece::count)
                enabled[static_cast<size_t>(piece)] = true;
        }
    }
    kitView.setPieceEnabled(enabled);

    updateShellSlotButtons();

    if (!logicalInstruments.empty())
    {
        selectedLogicalIndex = juce::jlimit(0, static_cast<int>(logicalInstruments.size()) - 1, selectedLogicalIndex);
        selectZone(selectedLogicalIndex, 0, false);
    }

    statusText = processor.getSampler().isKitLoaded()
                     ? juce::String(processor.getSampler().numInstruments()) + " instruments, "
                           + juce::String(processor.getSampler().usedBusCount()) + " output buses"
                     : "Glorp Demo Kit ready";

    if (mixerView != nullptr)
        mixerView->refreshChannels();

    if (midiPage != nullptr)
        midiPage->refresh();

    repaint();
}

void Editor::parametersChanged()
{
    updateInstrumentDisplay();
    bindInstrumentKnobs();
    repaint();
}

void Editor::busRoutingChanged()
{
    const int selectedZone = getActiveSamplerIndex();
    buildLogicalInstruments();

    if (selectedZone >= 0)
    {
        for (int i = 0; i < static_cast<int>(logicalInstruments.size()); ++i)
        {
            for (const auto &z : logicalInstruments[static_cast<size_t>(i)].zones)
            {
                if (z.samplerIndex == selectedZone)
                {
                    selectedLogicalIndex = i;
                    break;
                }
            }
        }
    }

    updateInstrumentDisplay();
    bindInstrumentKnobs();

    if (mixerView != nullptr)
        mixerView->refreshBusStates();

    repaint();
}

//==============================================================================
void Editor::timerCallback()
{
    if (midiBrowser != nullptr)
    {
        const bool playing = midiBrowser->isAuditioning();
        if (stopLoopButton.getActive() != playing)
            stopLoopButton.setActive(playing);
    }

    if (!windowIconApplied)
    {
        if (auto *top = getTopLevelComponent())
        {
            if (auto *peer = top->getPeer())
            {
                auto icon = juce::ImageFileFormat::loadFrom(GlorpAssets::factory_app_icon_png,
                                                            (size_t) GlorpAssets::factory_app_icon_pngSize);
                if (icon.isValid())
                {
                    if (auto *dw = dynamic_cast<juce::DocumentWindow *>(top))
                        dw->setIcon(icon);
                    peer->setIcon(icon);
                    windowIconApplied = true;
                }
            }
        }
    }

    auto &sampler = processor.getSampler();
    HitEvent event;

    while (sampler.popHit(event))
    {
        if (theme.minimalStyle)
        {
            if (minimalGrid != nullptr)
            {
                for (size_t l = 0; l < logicalInstruments.size(); ++l)
                {
                    bool matched = false;
                    for (const auto &z : logicalInstruments[l].zones)
                    {
                        if (z.samplerIndex == event.instrumentIndex)
                        {
                            minimalGrid->triggerItemHit(static_cast<int>(l), event.velocity);
                            matched = true;
                            break;
                        }
                    }
                    if (matched)
                        break;
                }
            }
        }
        else
        {
            const auto instName = processor.getSampler().instrumentName(event.instrumentIndex);
            auto piece = DrumKitView::pieceForRole(processor.getSampler().instrumentRole(event.instrumentIndex));
            if (piece == KitPiece::count)
                piece = DrumKitView::pieceForName(instName);

            if (!kitView.triggerHitForSamplerIndex(event.instrumentIndex, event.velocity))
            {
                if (piece != KitPiece::count)
                    kitView.triggerHitForPiece(piece, event.velocity);
                else
                    kitView.triggerHit(instName, event.velocity);
            }

            scope.hitReceived(instName, piece, event.note, event.velocity);
        }
    }

    const bool studioDeck = studioDeckActive();
    if (theme.minimalStyle || studioDeck)
    {
        if (minimalGrid != nullptr)
            minimalGrid->tickAnimations();

        const float pkL = std::clamp(sampler.getMasterPeakL(), 0.0f, 1.0f);
        const float pkR = std::clamp(sampler.getMasterPeakR(), 0.0f, 1.0f);
        const float nextL = (pkL > minimalMasterLevelL) ? pkL : minimalMasterLevelL * 0.85f;
        const float nextR = (pkR > minimalMasterLevelR) ? pkR : minimalMasterLevelR * 0.85f;
        minimalMasterLevelL = (nextL < 0.004f) ? 0.0f : nextL;
        minimalMasterLevelR = (nextR < 0.004f) ? 0.0f : nextR;

        if (studioDeck && currentView == EditorView::kitView)
        {
            repaint(studioMonitorRect.toNearestInt().expanded(2));
        }
        else if (!minimalMasterCardRect.isEmpty())
        {
            repaint(minimalMasterCardRect.toNearestInt().expanded(2));
        }
    }
    else
    {
        const float cc4 = processor.getHiHatCC4();
        static float lastReportedCC4 = -1.0f;
        if (std::abs(cc4 - lastReportedCC4) > 0.005f)
        {
            lastReportedCC4 = cc4;
            scope.controllerReceived(4, static_cast<int>(cc4 * 127.0f));
        }
    }

    processor.drainControlQueue();

    const auto isLearning = processor.getMidiMap().isLearning();

    if (wasLearning && !isLearning)
    {
        if (learningInstrument >= 0)
        {
            learningInstrument = -1;
            processor.saveCustomMapPreset("Custom");
            statusText = "MIDI learned (saved to Custom)";
        }
        updateInstrumentDisplay();
        repaint();
    }

    wasLearning = isLearning;

    static int debugFlushTick = 0;
    if (++debugFlushTick >= 15)
    {
        debugFlushTick = 0;
        if (DebugLog::instance().hasPendingEntries())
            DebugLog::instance().flushToFile();
    }
}

//==============================================================================
void Editor::resized()
{
    const auto b = getLocalBounds();
    const int w = b.getWidth();
    const int h = b.getHeight();

    if (installOverlay != nullptr)
        installOverlay->setBounds(b);

    if (theme.minimalStyle)
    {
        const float hdrScale = juce::jlimit(1.0f, 1.24f, glorp::getUiTextScale());
        const int menuY = 12;
        const int menuH = juce::roundToInt(30.0f * juce::jlimit(1.0f, 1.14f, hdrScale));
        const int tabW = juce::roundToInt(74.0f * hdrScale);
        const int fileW = juce::roundToInt(50.0f * hdrScale);
        const int presetsW = juce::roundToInt(74.0f * hdrScale);
        const int midiW = juce::roundToInt(48.0f * hdrScale);
        const int settingsW = juce::roundToInt(78.0f * hdrScale);
        const int gap = 6;

        // Right group: utility menus
        int rightX = w - 20;
        rightX -= settingsW;
        settingsButton.setBounds(rightX, menuY, settingsW, menuH);
        rightX -= gap + midiW;
        midiButton.setBounds(rightX, menuY, midiW, menuH);
        rightX -= gap + presetsW;
        presetsButton.setBounds(rightX, menuY, presetsW, menuH);
        rightX -= gap + fileW;
        fileButton.setBounds(rightX, menuY, fileW, menuH);

        // Center-left segmented view tabs: HOME | MIXER | PRACTICE
        const int tabsTotalW = tabW * 3 + 8;
        const int tabStartX = std::max(222, std::min(rightX - 18 - tabsTotalW, (w - tabsTotalW) / 2 - 30));
        homeTabButton.setBounds(tabStartX, menuY, tabW, menuH);
        viewToggleButton.setBounds(tabStartX + tabW + 4, menuY, tabW, menuH);

        // Left Column: Controls Card + Master Card
        const int panelX = 20;
        const int panelY = 66;
        const int panelW = 248;
        const int innerPad = 12;
        const int innerW = panelW - innerPad * 2;

        instSelectorButton.setBounds(panelX + innerPad, panelY + 26, innerW, 28);
        outBusButton.setBounds(panelX + innerPad, panelY + 58, innerW, 22);

        const int zoneBoxY = panelY + 88;
        const int zoneInnerPad = 8;
        const int zoneHeaderH = 18;
        const int zoneButtonsY = zoneBoxY + zoneHeaderH + 4;
        const int nZones = static_cast<int>(zoneButtons.size());
        const int zCols = (nZones > 6) ? 3 : ((nZones <= 1) ? 1 : 2);
        const int zGap = 4;
        const int zBtnW = (innerW - zoneInnerPad * 2 - zGap * (zCols - 1)) / zCols;
        const int zBtnH = (nZones > 6) ? 20 : 22;

        int currentZoneBottom = zoneButtonsY + zBtnH;
        if (!zoneButtons.empty())
        {
            currentZoneBottom = zoneButtonsY;
            for (size_t i = 0; i < zoneButtons.size(); ++i)
            {
                const int row = static_cast<int>(i) / zCols;
                const int col = static_cast<int>(i) % zCols;
                const int bx = panelX + innerPad + zoneInnerPad + col * (zBtnW + zGap);
                const int by = zoneButtonsY + row * (zBtnH + zGap);
                zoneButtons[i]->setBounds(bx, by, zBtnW, zBtnH);
                currentZoneBottom = std::max(currentZoneBottom, by + zBtnH);
            }
        }

        // Zone setting knobs directly below zone selector inside grouped zone box
        const int kW = 74;
        const int kH = 74;
        const int kCol1 = panelX + innerPad + zoneInnerPad + 10;
        const int kCol2 = panelX + panelW - innerPad - zoneInnerPad - 10 - kW;
        const int kRow1 = currentZoneBottom + 8;
        const int kRow2 = kRow1 + kH + 6;

        instVolumeKnob->setBounds(kCol1, kRow1, kW, kH);
        instPanKnob->setBounds(kCol2, kRow1, kW, kH);
        instPitchKnob->setBounds(kCol1, kRow2, kW, kH);
        instDynamicsKnob->setBounds(kCol2, kRow2, kW, kH);

        const int curveY = kRow2 + kH + 8;
        const bool hasLayer = layerSlotForSelection() >= 0;
        const int layerBtnW = 58;
        const int feelBtnW = 54;
        const int gaps = hasLayer ? 12 : 6;
        const int fixedBtns = feelBtnW + (hasLayer ? layerBtnW : 0) + gaps;
        const int curveW = juce::jmax(64, innerW - zoneInnerPad * 2 - fixedBtns);
        instCurveButton.setBounds(panelX + innerPad + zoneInnerPad, curveY, curveW, 22);
        feelButton.setBounds(panelX + innerPad + zoneInnerPad + curveW + 6, curveY, feelBtnW, 22);
        instLayerButton.setBounds(panelX + innerPad + zoneInnerPad + curveW + 6 + feelBtnW + 6, curveY, layerBtnW, 22);

        const int previewY = curveY + 26;
        const int previewH = 54;
        instCurvePreview.setBounds(panelX + innerPad + zoneInnerPad, previewY, innerW - zoneInnerPad * 2, previewH);

        const int noteRowY = previewY + previewH + 8;
        const int learnW = 70;
        const int learnH = 24;
        instLearnButton.setBounds(panelX + innerPad + innerW - zoneInnerPad - learnW, noteRowY, learnW, learnH);

        const int zoneBoxBottom = noteRowY + learnH + 10;
        minimalZoneGroupRect = {static_cast<float>(panelX + innerPad),
                                static_cast<float>(zoneBoxY),
                                static_cast<float>(innerW),
                                static_cast<float>(zoneBoxBottom - zoneBoxY)};

        const int controlsBottom = zoneBoxBottom + 10;
        minimalControlsCardRect = {static_cast<float>(panelX),
                                   static_cast<float>(panelY),
                                   static_cast<float>(panelW),
                                   static_cast<float>(controlsBottom - panelY)};
        leftPanelHeight = minimalControlsCardRect.getHeight();

        // Master card below Zone/Controls card
        const int masterTop = controlsBottom + 10;
        const int masterH = std::max(92, std::min(126, h - 14 - masterTop));
        minimalMasterCardRect = {static_cast<float>(panelX),
                                 static_cast<float>(masterTop),
                                 static_cast<float>(panelW),
                                 static_cast<float>(masterH)};

        if (masterVolumeKnob != nullptr)
        {
            const int mkSize = std::min(78, masterH - 12);
            masterVolumeKnob->setBounds(panelX + 12, masterTop + (masterH - mkSize) / 2 + 4, mkSize, mkSize - 4);
        }

        // Right Workspace: Active Kit dropdown + Instrument Grid
        const int gridX = panelX + panelW + 14;
        const int gridW = std::max(120, w - gridX - 20);
        kitSelectorButton.setBounds(gridX, panelY, gridW, 32);

        const int gridY = panelY + 40;
        const int gridH = std::max(100, h - 14 - gridY);
        if (minimalGrid != nullptr)
            minimalGrid->setBounds(gridX, gridY, gridW, gridH);

        if (mixerView != nullptr)
            mixerView->setBounds(16, 62, w - 32, h - 76);

        if (edrumWizard != nullptr)
            edrumWizard->setBounds(getLocalBounds());

        if (layerDrawer != nullptr && layerDrawer->isVisible())
        {
            const int dx = panelX + panelW + 12;
            const int dw = std::max(320, std::min(460, w - dx - 20));
            const int dh = std::max(340, std::min(364, h - 84 - 16));
            layerDrawer->setBounds(dx, 84, dw, dh);
        }
        return;
    }

    // Classic Sketch / Dark / Clean / High Contrast layout
    // 1. Header menu buttons placed in top right section
    const float hdrScale = juce::jlimit(1.0f, 1.24f, glorp::getUiTextScale());
    const int menuY = 16;
    const int menuH = juce::roundToInt(30.0f * juce::jlimit(1.0f, 1.14f, hdrScale));
    const int viewW = juce::roundToInt(104.0f * hdrScale);
    const int midiMapW = juce::roundToInt(88.0f * hdrScale);
    const int loopsW = juce::roundToInt(66.0f * hdrScale);
    const int stopW = juce::roundToInt(52.0f * hdrScale);
    const int fileW = juce::roundToInt(50.0f * hdrScale);
    const int presetsW = juce::roundToInt(80.0f * hdrScale);
    const int midiW = juce::roundToInt(50.0f * hdrScale);
    const int settingsW = juce::roundToInt(86.0f * hdrScale);
    const int gap = 8;

    const int totalMenuW =
        viewW + gap + midiMapW + gap + loopsW + gap + stopW + gap + fileW + gap + presetsW + gap + midiW + gap + settingsW;
    int curX = std::max(252, w - 24 - totalMenuW);
    viewToggleButton.setBounds(curX, menuY, viewW, menuH);
    curX += viewW + gap;
    midiMapButton.setBounds(curX, menuY, midiMapW, menuH);
    curX += midiMapW + gap;
    loopsButton.setBounds(curX, menuY, loopsW, menuH);
    curX += loopsW + gap;
    stopLoopButton.setBounds(curX, menuY, stopW, menuH);
    curX += stopW + gap;
    fileButton.setBounds(curX, menuY, fileW, menuH);
    curX += fileW + gap;
    presetsButton.setBounds(curX, menuY, presetsW, menuH);
    curX += presetsW + gap;
    midiButton.setBounds(curX, menuY, midiW, menuH);
    curX += midiW + gap;
    settingsButton.setBounds(curX, menuY, settingsW, menuH);

    if (midiPage != nullptr)
        midiPage->setBounds(16, 56, w - 32, h - 68);

    if (midiBrowser != nullptr)
        midiBrowser->setBounds(16, 56, w - 32, h - 68);

    if (currentView == EditorView::midiView || currentView == EditorView::loopsView)
        return;

    if (studioDeckActive())
    {
        const bool compact = h < 680;
        const int deckX = 20;
        const int deckW = w - 40;
        const int gap = 10;

        int inspectorW = juce::jlimit(380, 580, juce::roundToInt(static_cast<float>(deckW) * 0.46f));
        int monitorW = juce::jlimit(190, 230, juce::roundToInt(static_cast<float>(deckW) * 0.20f));
        int flowW = deckW - inspectorW - monitorW - gap * 2;
        if (flowW < 240)
        {
            flowW = 240;
            inspectorW = juce::jmax(320, deckW - flowW - monitorW - gap * 2);
        }

        const int iw = inspectorW - 24;
        const int learnW = 66;
        const int noteW = 82;
        const int noteLearnW = noteW + learnW + 8;
        const int zonesAvail = juce::jmax(70, iw - noteLearnW - 8);
        const int zw = 68;
        const int zoneRowH = compact ? 20 : 22;

        const int firstRowCapacity = juce::jmax(1, (zonesAvail + 4) / (zw + 4));
        const int fullRowCapacity = juce::jmax(1, (iw + 4) / (zw + 4));
        int zoneRows = 0;
        if (! zoneButtons.empty())
        {
            zoneRows = 1;
            const int remaining = static_cast<int>(zoneButtons.size()) - firstRowCapacity;
            if (remaining > 0)
                zoneRows += (remaining + fullRowCapacity - 1) / fullRowCapacity;
        }

        const int baseDeckH = compact ? 154 : 160;
        const int deckH = baseDeckH + juce::jmax(0, zoneRows - 1) * (zoneRowH + 2);
        const int deckY = h - deckH - 14;
        const int baseDeckY = h - baseDeckH - 14;

        studioDeckRect = {static_cast<float>(deckX), static_cast<float>(deckY),
                          static_cast<float>(deckW), static_cast<float>(deckH)};
        studioInspectorRect = {static_cast<float>(deckX), static_cast<float>(deckY),
                               static_cast<float>(inspectorW), static_cast<float>(deckH)};
        studioMixRect = {static_cast<float>(deckX + inspectorW + gap), static_cast<float>(deckY),
                          static_cast<float>(flowW), static_cast<float>(deckH)};
        studioMonitorRect = {static_cast<float>(deckX + inspectorW + flowW + gap * 2),
                             static_cast<float>(deckY), static_cast<float>(monitorW),
                             static_cast<float>(deckH)};

        const int kitDropW = juce::jmin(340, w - 48);
        kitSelectorButton.setBounds((w - kitDropW) / 2, 52, kitDropW, 28);
        configButton.setBounds(24, 52, 104, 28);
        factoryPiecesButton.setBounds(w - 24 - 104, 52, 104, 28);
        configButton.toFront(false);
        factoryPiecesButton.toFront(false);
        updateShellSlotButtons();

        const int kitY = 84;
        kitView.setBounds(24, kitY, w - 48, juce::jmax(120, baseDeckY - kitY - 8));

        if (studioDeckBackdrop != nullptr)
            studioDeckBackdrop->setBounds(studioDeckRect.toNearestInt());

        const int ix = static_cast<int>(studioInspectorRect.getX()) + 12;
        const int iy = static_cast<int>(studioInspectorRect.getY());
        const int selectorY = iy + 32;
        instSelectorButton.setBounds(ix, selectorY, iw, 26);

        studioNoteRect = {static_cast<float>(ix + iw - noteLearnW), static_cast<float>(iy + 62),
                          static_cast<float>(noteW), static_cast<float>(zoneRowH)};
        instLearnButton.setBounds(ix + iw - learnW, iy + 62, learnW, 22);

        int placed = 0;
        int zy = iy + 62;
        int zonesBottom = iy + 62;
        for (int row = 0; placed < static_cast<int>(zoneButtons.size()); ++row)
        {
            const int capacity = row == 0 ? firstRowCapacity : fullRowCapacity;
            for (int col = 0; col < capacity && placed < static_cast<int>(zoneButtons.size()); ++col, ++placed)
            {
                auto &z = zoneButtons[static_cast<size_t>(placed)];
                z->setBounds(ix + col * (zw + 4), zy, zw, zoneRowH);
                zonesBottom = juce::jmax(zonesBottom, zy + zoneRowH);
            }
            zy += zoneRowH + 2;
        }
        const int soundY = zonesBottom + 6;
        const int knobW = compact ? 52 : 56;
        const int knobH = 58;
        int kx = ix;
        for (auto *knob : {instPitchKnob.get(), instDynamicsKnob.get(), instAttackKnob.get(), instDampKnob.get()})
        {
            if (knob != nullptr)
                knob->setBounds(kx, soundY, knobW, knobH);
            kx += knobW + 4;
        }

        const int rightX = ix + 4 * (knobW + 4) + 8;
        const int rightW = juce::jmax(110, static_cast<int>(studioInspectorRect.getRight()) - 12 - rightX);
        const int feelW = 54;
        const int curveW = juce::jmax(54, rightW - feelW - 6);
        instCurveButton.setBounds(rightX, soundY, curveW, 24);
        feelButton.setBounds(rightX + curveW + 6, soundY, feelW, 24);
        instCurvePreview.setBounds(rightX, soundY + 28, rightW, compact ? 28 : 34);

        const int mx = static_cast<int>(studioMixRect.getX()) + 12;
        const int my = static_cast<int>(studioMixRect.getY());
        const int mixKnobW = 58;
        const int mixKnobH = 58;
        instVolumeKnob->setBounds(mx, my + 32, mixKnobW, mixKnobH);
        instPanKnob->setBounds(mx + mixKnobW + 4, my + 32, mixKnobW, mixKnobH);
        instBleedKnob->setBounds(mx + (mixKnobW + 4) * 2, my + 32, mixKnobW, mixKnobH);
        studioOutputButton.setBounds(mx, my + 96, 118, 24);
        studioOpenStripButton.setBounds(mx + 126, my + 96, 108, 24);
        instLayerButton.setBounds(static_cast<int>(studioMixRect.getRight()) - 96,
                                  static_cast<int>(studioMixRect.getY()) + 4, 84, 20);

        const int knobSize = juce::jmin(76, deckH - 76);
        masterVolumeKnob->setBounds(static_cast<int>(studioMonitorRect.getRight()) - knobSize - 12,
                                    static_cast<int>(studioMonitorRect.getY()) + 52, knobSize, knobSize);

        outBusButton.setBounds(0, 0, 0, 0);
        scope.setBounds(0, 0, 0, 0);

        if (edrumWizard != nullptr)
            edrumWizard->setBounds(getLocalBounds());

        if (layerDrawer != nullptr && layerDrawer->isVisible())
        {
            const int dx = static_cast<int>(studioInspectorRect.getX());
            const int dw = juce::jmax(360, static_cast<int>(studioInspectorRect.getWidth()) + 120);
            const int dh = 360;
            layerDrawer->setBounds(dx, 84, dw, dh);
        }

        if (mixerView != nullptr)
            mixerView->setBounds(16, 56, w - 32, h - 68);

        refreshStudioDeckControls();
        return;
    }

    // 2. Bottom strip. Compact windows give the instrument panel more room.
    const bool compact = h < 680;
    const int bottomH = compact ? 112 : 135;
    const int bottomY = h - bottomH - 12;


    // Master Volume in bottom right
    const int masterW = 110;
    const int masterX = w - masterW - 24;
    if (masterVolumeKnob != nullptr)
        masterVolumeKnob->setBounds(masterX, bottomY + 16, masterW, bottomH - 20);

    // MIDI Activity scope spanning bottom
    const int scopeX = 24;
    const int scopeW = masterX - scopeX - 18;
    scope.setBounds(scopeX, bottomY, scopeW, bottomH);

    // 3. Left Panel ("INSTRUMENT SETTINGS")
    const int panelX = 24;
    const int panelY = 74;
    const int panelW = 196;

    // Inside Left Panel:
    // Selector button
    const int selectorH = compact ? 24 : 28;
    const int selectorY = panelY + (compact ? 44 : 52);
    instSelectorButton.setBounds(panelX + 14, selectorY, panelW - 28, selectorH);

    // Output bus button
    const int outBusH = compact ? 20 : 24;
    const int outBusY = selectorY + selectorH + 4;
    outBusButton.setBounds(panelX + 14, outBusY, panelW - 28, outBusH);

    // Zone buttons layout (2 columns grid)
    const int zoneY = outBusY + outBusH + 6;
    const int zoneW = (panelW - 28 - 6) / 2;
    const int zoneH = compact ? 20 : 24;
    const int zoneGap = 4;

    int currentZoneBottom = zoneY;

    if (!zoneButtons.empty())
    {
        if (zoneButtons.size() == 1)
        {
            zoneButtons[0]->setBounds(panelX + 14, zoneY, panelW - 28, zoneH);
            currentZoneBottom = zoneY + zoneH;
        }
        else
        {
            for (size_t i = 0; i < zoneButtons.size(); ++i)
            {
                const int row = static_cast<int>(i / 2);
                const int col = static_cast<int>(i % 2);
                const int bx = panelX + 14 + col * (zoneW + 6);
                const int by = zoneY + row * (zoneH + zoneGap);
                zoneButtons[i]->setBounds(bx, by, zoneW, zoneH);
                currentZoneBottom = std::max(currentZoneBottom, by + zoneH);
            }
        }
    }
    else
    {
        currentZoneBottom = zoneY + zoneH;
    }

    // 6 Knobs (3x2 Grid)
    const int kSize = 52;
    const int kGap = 6;
    const int kPadX = 14;
    const int kCol1 = panelX + kPadX;
    const int kCol2 = kCol1 + kSize + kGap;
    const int kCol3 = kCol2 + kSize + kGap;
    const int kRow1 = currentZoneBottom + (compact ? 6 : 10);
    const int kRow2 = kRow1 + kSize + (compact ? 10 : 12);

    instVolumeKnob->setBounds(kCol1, kRow1, kSize, kSize + 14);
    instPanKnob->setBounds(kCol2, kRow1, kSize, kSize + 14);
    instPitchKnob->setBounds(kCol3, kRow1, kSize, kSize + 14);
    instDynamicsKnob->setBounds(kCol1, kRow2, kSize, kSize + 14);
    instAttackKnob->setBounds(kCol2, kRow2, kSize, kSize + 14);
    instDampKnob->setBounds(kCol3, kRow2, kSize, kSize + 14);

    // Velocity Curve row: Preset button + DrumGizmo-style Curve Preview
    const int curveY = kRow2 + kSize + (compact ? 12 : 14);
    const int curveH = compact ? 20 : 24;
    const bool hasLayer = layerSlotForSelection() >= 0;
    const int layerBtnW = 52;
    const int feelBtnW = 52;
    const int gaps = hasLayer ? 12 : 6;
    const int curveW = juce::jmax(48, panelW - 28 - gaps - feelBtnW - (hasLayer ? layerBtnW : 0));
    instCurveButton.setBounds(panelX + 14, curveY, curveW, curveH);
    feelButton.setBounds(panelX + 14 + curveW + 6, curveY, feelBtnW, curveH);
    instLayerButton.setBounds(panelX + 14 + curveW + 6 + feelBtnW + 6, curveY, layerBtnW, curveH);

    const int previewY = curveY + curveH + (compact ? 4 : 6);
    const int previewH = compact ? 46 : 68;
    instCurvePreview.setBounds(panelX + 14, previewY, panelW - 28, previewH);

    // Bottom row: NOTE label on left, LEARN button on right
    const int noteRowY = previewY + previewH + (compact ? 5 : 8);
    const int learnW = 68;
    const int learnH = compact ? 22 : 26;
    instLearnButton.setBounds(panelX + panelW - 14 - learnW, noteRowY, learnW, learnH);

    leftPanelHeight = static_cast<float>((noteRowY + learnH + 12) - panelY);

    // 4. Central drum kit view with kit dropdown placed above it
    const int kitX = panelX + panelW + 16;
    const int kitW = w - kitX - 20;

    const int kitDropW = std::min(340, kitW - 20);
    const int kitDropX = kitX + (kitW - kitDropW) / 2;
    kitSelectorButton.setBounds(kitDropX, 52, kitDropW, 28);

    const int kitY = 84;
    const int kitH = bottomY - kitY - 8;
    kitView.setBounds(kitX, kitY, kitW, kitH);

    const int factoryW = 104;
    const int factoryH = 28;
    configButton.setBounds(viewToggleButton.getX(), 52, factoryW, factoryH);
    factoryPiecesButton.setBounds(settingsButton.getRight() - factoryW, 52, factoryW, factoryH);
    factoryPiecesButton.toFront(false);
    configButton.toFront(false);
    updateShellSlotButtons();

    if (mixerView != nullptr)
        mixerView->setBounds(16, 56, w - 32, h - 68);

    if (edrumWizard != nullptr)
        edrumWizard->setBounds(getLocalBounds());

    if (layerDrawer != nullptr && layerDrawer->isVisible())
    {
        const int dx = panelX + panelW + 12;
        const int dw = std::max(320, std::min(460, w - dx - 20));
        const int dh = std::max(340, std::min(364, h - 84 - 16));
        layerDrawer->setBounds(dx, 84, dw, dh);
    }
}

//==============================================================================
void Editor::paint(juce::Graphics &g)
{
    const auto b = getLocalBounds().toFloat();

    if (theme.minimalStyle)
    {
        // Outer chassis background + hairline border
        g.fillAll(theme.background);
        g.setColour(theme.panelEdge);
        g.drawRoundedRectangle(b.reduced(1.0f), 6.0f, 1.0f);

        // Top chassis bar
        const auto headerRect = juce::Rectangle<float>(0.0f, 0.0f, b.getWidth(), 54.0f);
        g.setColour(theme.panel);
        g.fillRect(headerRect);
        g.setColour(theme.panelEdge);
        g.drawLine(0.0f, 54.0f, b.getWidth(), 54.0f, 1.0f);

        // Subtle technical micro-dots in top-left & top-right corners (Rift motif)
        g.setColour(theme.inkSoft.withAlpha(0.35f));
        g.fillEllipse(8.0f, 8.0f, 3.0f, 3.0f);
        g.fillEllipse(b.getWidth() - 11.0f, 8.0f, 3.0f, 3.0f);

        // Top-left Suite wordmark
        drawSuiteWordmark(g, juce::Rectangle<float>(16.0f, 6.0f, 220.0f, 42.0f), theme, true);

        if (currentView == EditorView::kitView)
        {
            // Left Instrument & Zone Controls Card
            drawMinimalCard(g, minimalControlsCardRect, theme, 7.0f);

            g.setFont(uiFont(10.5f).boldened());
            g.setColour(theme.inkSoft);
            g.drawText("INSTRUMENT",
                       juce::Rectangle<float>(minimalControlsCardRect.getX() + 12.0f,
                                              minimalControlsCardRect.getY() + 7.0f,
                                              minimalControlsCardRect.getWidth() - 24.0f,
                                              16.0f),
                       juce::Justification::centredLeft,
                       false);

            // Grouped Zone Selector + Zone Setting Knobs Sub-Box
            g.setColour(theme.trough.withAlpha(theme.isDark ? 0.45f : 0.48f));
            g.fillRoundedRectangle(minimalZoneGroupRect, 5.0f);
            g.setColour(theme.panelEdge.withAlpha(0.7f));
            g.drawRoundedRectangle(minimalZoneGroupRect.reduced(0.5f), 5.0f, 1.0f);

            g.setFont(uiFont(10.0f).boldened());
            g.setColour(theme.inkSoft);
            g.drawText("ZONE & PARAMETERS",
                       juce::Rectangle<float>(minimalZoneGroupRect.getX() + 8.0f,
                                              minimalZoneGroupRect.getY() + 4.0f,
                                              minimalZoneGroupRect.getWidth() - 16.0f,
                                              16.0f),
                       juce::Justification::centredLeft,
                       false);

            // NOTE label inside grouped zone section
            if (instLearnButton.isVisible())
            {
                const float noteX = minimalZoneGroupRect.getX() + 8.0f;
                const float noteY = static_cast<float>(instLearnButton.getY());
                const float noteH = static_cast<float>(instLearnButton.getHeight());
                const float noteW = static_cast<float>(instLearnButton.getX()) - noteX - 6.0f;

                g.setColour(theme.trough);
                g.fillRoundedRectangle(noteX, noteY + 1.0f, noteW, noteH - 2.0f, 4.0f);

                const int samplerIdx = getActiveSamplerIndex();
                const juce::String noteStr =
                    (learningInstrument == samplerIdx && samplerIdx >= 0) ? "ARMED" : noteLabelFor(samplerIdx);
                g.setFont(uiFont(10.5f).boldened());
                g.setColour(theme.inkSoft);
                g.drawText("NOTE",
                           juce::Rectangle<float>(noteX + 6.0f, noteY, 38.0f, noteH),
                           juce::Justification::centredLeft,
                           false);
                g.setFont(displayFont(12.5f));
                g.setColour((learningInstrument == samplerIdx && samplerIdx >= 0) ? theme.accentWarm : theme.accent);
                g.drawText(noteStr,
                           juce::Rectangle<float>(noteX + 44.0f, noteY, std::max(10.0f, noteW - 50.0f), noteH),
                           juce::Justification::centredRight,
                           false);
            }

            // Master Output Card + Stereo Slanted Meters
            drawMinimalCard(g, minimalMasterCardRect, theme, 7.0f);
            const float meterX = (masterVolumeKnob != nullptr)
                                     ? static_cast<float>(masterVolumeKnob->getRight()) + 10.0f
                                     : minimalMasterCardRect.getX() + 92.0f;
            const float meterW = std::max(40.0f, minimalMasterCardRect.getRight() - 12.0f - meterX);
            const float meterTop = minimalMasterCardRect.getY() + 10.0f;

            g.setFont(uiFont(10.0f).boldened());
            g.setColour(theme.inkSoft);
            g.drawText("MASTER OUT",
                       juce::Rectangle<float>(meterX, meterTop, meterW, 14.0f),
                       juce::Justification::centredLeft,
                       false);

            const float barY1 = meterTop + 20.0f;
            const float barH = 16.0f;
            drawSlantedMeter(
                g, juce::Rectangle<float>(meterX, barY1, meterW, barH), theme, minimalMasterLevelL, theme.accent, 14);
            drawSlantedMeter(g,
                             juce::Rectangle<float>(meterX, barY1 + barH + 6.0f, meterW, barH),
                             theme,
                             minimalMasterLevelR,
                             theme.accentAlt,
                             14);
        }
        return;
    }

    // Classic Sketch / Dark / Clean / High Contrast rendering
    // 1. Paper background
    g.fillAll(theme.background);

    // 2. Outer window sketchy border
    drawSketchRect(g, b.reduced(3.0f), theme.panelEdge, 2.0f, 1);

    // 3. Top-left Suite wordmark
    drawSuiteWordmark(g, juce::Rectangle<float>(24.0f, 9.0f, 232.0f, 50.0f), theme);

    if (currentView == EditorView::kitView)
    {
        if (studioDeckActive())
            return;

        // 4. Left Panel Card ("INSTRUMENT SETTINGS")
        const auto panelRect = juce::Rectangle<float>(24.0f, 74.0f, 196.0f, leftPanelHeight);
        g.setColour(theme.panel);
        g.fillRoundedRectangle(panelRect, 6.0f);
        drawSketchRect(g, panelRect, theme.panelEdge, 1.8f, 3);

        // Title inside card
        g.setFont(displayFont(18.0f));
        g.setColour(theme.ink);
        g.drawFittedText("INSTRUMENT",
                         juce::Rectangle<int>(juce::roundToInt(panelRect.getX()) + 6,
                                              juce::roundToInt(panelRect.getY()) + 8,
                                              juce::roundToInt(panelRect.getWidth()) - 12,
                                              20),
                         juce::Justification::centred,
                         1,
                         0.72f);
        g.drawFittedText("SETTINGS",
                         juce::Rectangle<int>(juce::roundToInt(panelRect.getX()) + 6,
                                              juce::roundToInt(panelRect.getY()) + 28,
                                              juce::roundToInt(panelRect.getWidth()) - 12,
                                              20),
                         juce::Justification::centred,
                         1,
                         0.72f);

        // Bottom note label in Left Panel
        if (instLearnButton.isVisible())
        {
            const float noteRowX = 24.0f + 14.0f;
            const float noteRowY = static_cast<float>(instLearnButton.getY());
            const float noteRowH = static_cast<float>(instLearnButton.getHeight());
            const float noteMaxW = static_cast<float>(instLearnButton.getX()) - noteRowX - 4.0f;

            g.setFont(displayFont(15.0f));
            g.setColour(theme.ink);
            const juce::String notePrefix = "NOTE: ";
            const float pfxW = displayFont(15.0f).getStringWidthFloat(notePrefix);
            g.drawText(notePrefix,
                       juce::Rectangle<float>(noteRowX, noteRowY, pfxW, noteRowH),
                       juce::Justification::centredLeft,
                       false);

            const int samplerIdx = getActiveSamplerIndex();
            const juce::String noteStr =
                (learningInstrument == samplerIdx && samplerIdx >= 0) ? "???" : noteLabelFor(samplerIdx);

            g.setFont(displayFont(17.5f));
            g.setColour(theme.accent);
            g.drawText(noteStr,
                       juce::Rectangle<float>(noteRowX + pfxW, noteRowY, noteMaxW - pfxW, noteRowH),
                       juce::Justification::centredLeft,
                       false);
        }

        // 5. "MASTER" title above Master Volume Knob
        if (masterVolumeKnob != nullptr)
        {
            const auto mx = static_cast<float>(masterVolumeKnob->getX());
            const auto my = static_cast<float>(masterVolumeKnob->getY());
            const auto mw = static_cast<float>(masterVolumeKnob->getWidth());

            g.setFont(displayFont(18.0f));
            g.setColour(theme.ink);
            g.drawText(
                "MASTER", juce::Rectangle<float>(mx, my - 20.0f, mw, 18.0f), juce::Justification::centred, false);
        }
    }
}

void Editor::drawStudioDeck(juce::Graphics &g)
{
    const auto drawCard = [&](juce::Rectangle<float> rect, const char *title)
    {
        g.setColour(theme.panel);
        g.fillRoundedRectangle(rect, 6.0f);
        drawSketchRect(g, rect, theme.panelEdge, 1.6f, 9);
        g.setFont(displayFont(15.0f));
        g.setColour(theme.ink);
        g.drawText(title, juce::Rectangle<float>(rect.getX() + 12.0f, rect.getY() + 3.0f,
                                                 rect.getWidth() - 24.0f, 22.0f),
                   juce::Justification::centredLeft, false);
    };

    drawCard(studioInspectorRect, "PIECE INSPECTOR");
    drawCard(studioMixRect, "MIX STRIP");
    drawCard(studioMonitorRect, "MONITOR");

    if (instLearnButton.isVisible())
    {
        const int samplerIndex = getActiveSamplerIndex();
        const auto note = (learningInstrument == samplerIndex && samplerIndex >= 0)
                              ? juce::String("ARMED")
                              : noteLabelFor(samplerIndex);
        g.setFont(uiFont(8.5f));
        g.setColour(theme.inkSoft);
        g.drawText("NOTE", juce::Rectangle<float>(studioNoteRect.getX(), studioNoteRect.getY(),
                                                  30.0f, studioNoteRect.getHeight()),
                   juce::Justification::centredLeft, false);
        g.setFont(displayFont(12.5f));
        g.setColour(theme.accent);
        g.drawText(note, juce::Rectangle<float>(studioNoteRect.getX() + 30.0f, studioNoteRect.getY(),
                                                studioNoteRect.getWidth() - 30.0f, studioNoteRect.getHeight()),
                   juce::Justification::centredLeft, false);
    }

    {
        const int piece = selectedPieceIndex();
        if (piece >= 0)
        {
            const auto role = processor.getSampler().micStripRole(piece);
            const auto info = juce::String("STRIP  ")
                              + (role.isNotEmpty() ? role.toUpperCase() : juce::String("MIC"))
                              + "   ·   " + juce::String(countInserts(false, piece)) + " INSERTS";
            g.setFont(uiFont(8.0f));
            g.setColour(theme.inkSoft);
            g.drawText(info,
                       juce::Rectangle<float>(studioMixRect.getX() + 12.0f,
                                              studioMixRect.getBottom() - 24.0f,
                                              studioMixRect.getWidth() - 24.0f, 14.0f),
                       juce::Justification::centredLeft, false);
        }
    }

    drawStudioMonitor(g, studioMonitorRect);
}

void Editor::drawStudioMonitor(juce::Graphics &g, juce::Rectangle<float> area)
{
    auto &sampler = processor.getSampler();
    const auto content = area.reduced(12.0f, 10.0f);
    const auto master = sampler.getMasterStripParams();
    const auto knob = masterVolumeKnob != nullptr ? masterVolumeKnob->getBounds().toFloat()
                                                  : juce::Rectangle<float>();

    const juce::String preset = mixerView != nullptr ? mixerView->getActivePresetName() : juce::String("Balanced");
    g.setFont(uiFont(8.0f));
    g.setColour(theme.inkSoft);
    g.drawText("MIX", juce::Rectangle<float>(content.getX(), content.getY() + 24.0f, 26.0f, 14.0f),
               juce::Justification::centredLeft, false);
    g.setFont(uiFont(9.0f).boldened());
    g.setColour(theme.accent);
    g.drawFittedText(preset.toUpperCase(),
                     juce::Rectangle<float>(content.getX() + 28.0f, content.getY() + 24.0f,
                                            content.getWidth() - 32.0f, 14.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1, 0.7f);

    const bool compactMonitor = area.getHeight() < 180.0f;
    const float meterX = content.getX();
    const float meterW = juce::jmax(40.0f, knob.getX() - meterX - 10.0f);
    const float meterY = content.getY() + (compactMonitor ? 44.0f : 50.0f);
    const float barH = compactMonitor ? 12.0f : 14.0f;
    const float barGap = 5.0f;

    for (int side = 0; side < 2; ++side)
    {
        const float level = side == 0 ? minimalMasterLevelL : minimalMasterLevelR;
        const auto bar = juce::Rectangle<float>(meterX + 12.0f,
                                                meterY + static_cast<float>(side) * (barH + barGap),
                                                meterW - 12.0f, barH);
        g.setColour(theme.trough);
        g.fillRoundedRectangle(bar, 3.0f);
        g.setColour(theme.panelEdge);
        g.drawRoundedRectangle(bar, 3.0f, 1.0f);

        const float fillW = bar.getWidth() * juce::jlimit(0.0f, 1.0f, level);
        if (fillW > 0.5f)
        {
            g.setColour(side == 0 ? theme.accent : theme.accentAlt);
            g.fillRoundedRectangle(bar.withWidth(fillW), 3.0f);
        }

        g.setFont(uiFont(8.0f).boldened());
        g.setColour(theme.inkSoft);
        g.drawText(side == 0 ? "L" : "R",
                   juce::Rectangle<float>(meterX, bar.getY(), 12.0f, barH),
                   juce::Justification::centredLeft, false);
    }

    const float peak = std::max(minimalMasterLevelL, minimalMasterLevelR);
    const float peakDb = juce::Decibels::gainToDecibels(peak, -100.0f);
    g.setFont(displayFont(12.0f));
    g.setColour(theme.ink);
    g.setFont(displayFont(compactMonitor ? 11.0f : 12.0f));
    g.drawText(juce::String(peakDb, 1) + " dB",
               juce::Rectangle<float>(meterX, meterY + 2.0f * (barH + barGap) + 2.0f, meterW, 15.0f),
               juce::Justification::centredLeft, false);

    g.setFont(uiFont(7.5f));
    g.setColour(theme.inkSoft);
    g.drawFittedText(master.limiterEnabled ? "LIMITER ON" : "LIMITER OFF",
                     juce::Rectangle<float>(content.getX(), content.getBottom() - 30.0f,
                                            content.getWidth() - 96.0f, 12.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1, 0.7f);
    g.drawFittedText("REVERB " + juce::String(juce::roundToInt(master.reverbReturn * 100.0f)) + "%",
                     juce::Rectangle<float>(content.getX(), content.getBottom() - 16.0f,
                                            content.getWidth() - 96.0f, 12.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1, 0.7f);

    if (masterVolumeKnob != nullptr)
    {
        g.setFont(displayFont(13.0f));
        g.setColour(theme.ink);
        g.drawText("MASTER",
                   juce::Rectangle<float>(knob.getX(), knob.getY() - 18.0f, knob.getWidth(), 16.0f),
                   juce::Justification::centred, false);
    }
}

} // namespace glorp
