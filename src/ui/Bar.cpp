/**
 * @file Bar.cpp
 * @brief The status bar and all its widgets (workspaces, time, tray, audio, network, sensors, power, ...).
 */
#include "Bar.h"

#include "System.h"
#include "Common.h"
#include "Config.h"
#include "SNI.h"
#include <memory>
#include <cstdlib>

namespace Bar
{
    enum Side
    {
        Left,
        Right,
        Center
    };

    Alignment SideToAlignment(Side side)
    {
        switch (side)
        {
        case Left: return Alignment::Left;
        case Right: return Alignment::Right;
        case Center: return Alignment::Center;
        }
        return Alignment::Right;
    }

    TransitionType SideToDefaultTransition(Side side)
    {
        switch (side)
        {
        case Right:
        case Center: return TransitionType::SlideLeft;
        case Left: return TransitionType::SlideRight;
        }
        return TransitionType::SlideLeft;
    }

    /// True if icons stay upright on a vertical bar (IconsAlwaysUp)
    bool RotatedIcons()
    {
        return (Config::Get().location == 'L' || Config::Get().location == 'R') && Config::Get().iconsAlwaysUp;
    }

    /// The monitor the bar is on (set by Create)
    static std::string monitor;

    /// State and timer callbacks of the widgets. The widgets are owned by the Window; pointers stored
    /// here are valid until the bar is recreated (monitor changes, reload).
    namespace DynCtx
    {
        constexpr uint32_t updateTime = 1000;
        constexpr uint32_t updateTimeFast = 100;

        static Revealer* powerBoxRevealer;
        static void PowerBoxEvent(EventBox&, bool hovered)
        {
            powerBoxRevealer->SetRevealed(hovered);
        }

        static Text* cpuText;
        static TimerResult UpdateCPU(Sensor& sensor)
        {
            double usage = System::GetCPUUsage();
            double temp = System::GetCPUTemp();

            std::string text = Config::Get().cpuIcon + " " + Utils::ToStringPrecision(usage * 100, "%0.1f") + "% " +
                               Utils::ToStringPrecision(temp, "%0.1f") + "°C";
            if (Config::Get().sensorTooltips)
            {
                sensor.SetTooltip(text);
            }
            else
            {
                cpuText->SetText(text);
            }
            sensor.SetValue(usage);
            return TimerResult::Ok;
        }

        static Text* batteryText;
        static bool wasCharging = false;
        static TimerResult UpdateBattery(Sensor& sensor)
        {
            double percentage = System::GetBatteryPercentage();

            std::string text = Config::Get().batteryIcon + " " + Utils::ToStringPrecision(percentage * 100, "%0.1f") + "%";
            if (Config::Get().sensorTooltips)
            {
                sensor.SetTooltip(text);
            }
            else
            {
                batteryText->SetText(text);
            }
            sensor.SetValue(percentage);

            bool isCharging = System::IsBatteryCharging();
            if (isCharging && !wasCharging && sensor.Get() != nullptr)
            {
                sensor.AddClass("battery-charging");
                if (batteryText)
                    batteryText->AddClass("battery-charging");
                wasCharging = true;
            }
            else if (!isCharging && wasCharging)
            {
                sensor.RemoveClass("battery-charging");
                if (batteryText)
                    batteryText->RemoveClass("battery-charging");
                wasCharging = false;
            }

            // Add warning if color falls below threshold
            if (!isCharging && percentage * 100 <= Config::Get().batteryWarnThreshold)
            {
                sensor.AddClass("battery-warning");
                if (batteryText)
                    batteryText->AddClass("battery-warning");
            }
            else
            {
                sensor.RemoveClass("battery-warning");
                if (batteryText)
                    batteryText->RemoveClass("battery-warning");
            }
            return TimerResult::Ok;
        }

        static Text* ramText;
        static TimerResult UpdateRAM(Sensor& sensor)
        {
            System::RAMInfo info = System::GetRAMInfo();
            double used = info.totalGiB - info.freeGiB;
            double usedPercent = used / info.totalGiB;

            std::string text = Config::Get().ramIcon + " " + Utils::ToStringPrecision(used, "%0.2f") + "GiB/" +
                               Utils::ToStringPrecision(info.totalGiB, "%0.2f") + "GiB";
            if (Config::Get().sensorTooltips)
            {
                sensor.SetTooltip(text);
            }
            else
            {
                ramText->SetText(text);
            }
            sensor.SetValue(usedPercent);
            return TimerResult::Ok;
        }

#ifdef WITH_AMD
        static Text* gpuText;
        static TimerResult UpdateGPU(Sensor& sensor)
        {
            System::GPUInfo info = System::GetGPUInfo();

            std::string text = Config::Get().gpuIcon + " " + Utils::ToStringPrecision(info.utilisation, "%0.1f") + "% " +
                               Utils::ToStringPrecision(info.coreTemp, "%0.1f") + "°C";
            if (Config::Get().sensorTooltips)
            {
                sensor.SetTooltip(text);
            }
            else
            {
                gpuText->SetText(text);
            }
            sensor.SetValue(info.utilisation / 100);
            return TimerResult::Ok;
        }

        static Text* vramText;
        static TimerResult UpdateVRAM(Sensor& sensor)
        {
            System::VRAMInfo info = System::GetVRAMInfo();

            std::string text = Config::Get().vramIcon + " " + Utils::ToStringPrecision(info.usedGiB, "%0.2f") + "GiB/" +
                               Utils::ToStringPrecision(info.totalGiB, "%0.2f") + "GiB";
            if (Config::Get().sensorTooltips)
            {
                sensor.SetTooltip(text);
            }
            else
            {
                vramText->SetText(text);
            }
            sensor.SetValue(info.totalGiB > 0 ? info.usedGiB / info.totalGiB : 0);
            return TimerResult::Ok;
        }
#endif

        static Text* diskText;
        static TimerResult UpdateDisk(Sensor& sensor)
        {
            System::DiskInfo info = System::GetDiskInfo();

            std::string text = Config::Get().diskIcon + " " + info.partition + " " + Utils::ToStringPrecision(info.usedGiB, "%0.2f") + "GiB/" +
                               Utils::ToStringPrecision(info.totalGiB, "%0.2f") + "GiB";
            if (Config::Get().sensorTooltips)
            {
                sensor.SetTooltip(text);
            }
            else
            {
                diskText->SetText(text);
            }
            sensor.SetValue(info.totalGiB > 0 ? info.usedGiB / info.totalGiB : 0);
            return TimerResult::Ok;
        }

        static TimerResult UpdatePackages(Button& text)
        {
            System::GetOutdatedPackagesAsync(
                [&text, weakLifetime = text.GetLifetime()](uint32_t numOutdatedPackages)
                {
                    if (weakLifetime.expired())
                        return;
                    if (numOutdatedPackages)
                    {
                        text.SetText(Config::Get().packageOutOfDateIcon);
                        text.SetVisible(true);
                        text.SetClass("package-outofdate");
                        text.SetTooltip("Click to update! (" + std::to_string(numOutdatedPackages) + " updates)");
                    }
                    else
                    {
                        text.SetText("");
                        text.SetVisible(false);
                        text.SetClass("package-empty");
                        text.SetTooltip("");
                    }
                });
            return TimerResult::Ok;
        }

        Widget* audioSlider;
        Widget* micSlider;
        Button* audioIcon;
        Button* micIcon;

        static AsyncAtomicContext<double> sinkAsyncContext;
        void OnChangeVolumeSink(Slider&, double value)
        {
            // Process async and atomically, so the event handler isn't filled up
            ExecuteAsyncAtomically(
                sinkAsyncContext,
                [](double volume)
                {
                    System::SetVolumeSink(volume);
                },
                value);
        }

        static AsyncAtomicContext<double> sourceAsyncContext;
        void OnChangeVolumeSource(Slider&, double value)
        {
            ExecuteAsyncAtomically(
                sourceAsyncContext,
                [](double volume)
                {
                    System::SetVolumeSource(volume);
                },
                value);
        }

        // For text
        double audioVolume = 0;
        void OnChangeVolumeSinkDelta(double delta)
        {
            audioVolume += delta;
            audioVolume = std::clamp(audioVolume, 0.0, 1.0);
            // Process async and atomically, so the event handler isn't filled up
            ExecuteAsyncAtomically(
                sinkAsyncContext,
                [](double volume)
                {
                    System::SetVolumeSink(volume);
                },
                audioVolume);
        }

        double micVolume = 0;
        void OnChangeVolumeSourceDelta(double delta)
        {
            micVolume += delta;
            micVolume = std::clamp(micVolume, 0.0, 1.0);
            // Process async and atomically, so the event handler isn't filled up
            ExecuteAsyncAtomically(
                sourceAsyncContext,
                [](double volume)
                {
                    System::SetVolumeSource(volume);
                },
                micVolume);
        }

        void OnToggleSink(UNUSED Button& button)
        {
            System::AudioInfo info = System::GetAudioInfo();
            System::SetMutedSink(!info.sinkMuted);
        }

        void OnToggleSource(UNUSED Button& button)
        {
            System::AudioInfo info = System::GetAudioInfo();
            System::SetMutedSource(!info.sourceMuted);
        }

        TimerResult UpdateAudio(Widget&)
        {
            System::AudioInfo info = System::GetAudioInfo();
            if (Config::Get().audioNumbers)
            {
                audioVolume = info.sinkVolume;
                static_cast<Text*>(audioSlider)->SetText(Utils::ToStringPrecision(info.sinkVolume * 100, "%0.0f") + "%");
            }
            else
            {
                static_cast<Slider*>(audioSlider)->SetValue(info.sinkVolume);
            }
            if (info.sinkMuted)
            {
                audioIcon->SetText(Config::Get().speakerMutedIcon);
            }
            else
            {
                audioIcon->SetText(Config::Get().speakerHighIcon);
            }
            if (Config::Get().audioInput)
            {
                if (Config::Get().audioNumbers)
                {
                    micVolume = info.sourceVolume;
                    static_cast<Text*>(micSlider)->SetText(Utils::ToStringPrecision(info.sourceVolume * 100, "%0.0f") + "%");
                }
                else
                {
                    static_cast<Slider*>(micSlider)->SetValue(info.sourceVolume);
                }
                if (info.sourceMuted)
                {
                    micIcon->SetText(Config::Get().micMutedIcon);
                }
                else
                {
                    micIcon->SetText(Config::Get().micHighIcon);
                }
            }
            return TimerResult::Ok;
        }

        Text* networkText;
        TimerResult UpdateNetwork(NetworkSensor& sensor)
        {
            double bpsUp = System::GetNetworkBpsUpload(updateTime / 1000.0);
            double bpsDown = System::GetNetworkBpsDownload(updateTime / 1000.0);

            std::string upload = Utils::StorageUnitDynamic(bpsUp, "%0.1f%s");
            std::string download = Utils::StorageUnitDynamic(bpsDown, "%0.1f%s");

            System::NetworkInfo network = System::GetNetworkInfo();
            const Config& config = Config::Get();
            const std::string* icon = &config.networkOtherIcon;
            switch (network.type)
            {
            case Detect::NetType::Wifi: icon = &config.networkWifiIcon; break;
            case Detect::NetType::Ethernet: icon = &config.networkEthernetIcon; break;
            case Detect::NetType::Vpn: icon = &config.networkVpnIcon; break;
            case Detect::NetType::None: icon = &config.networkDisconnectedIcon; break;
            case Detect::NetType::Other: break;
            }

            std::string text = *icon + " " + upload + config.networkUpIcon + " " + download + config.networkDownIcon;
            if (config.sensorTooltips)
            {
                sensor.SetTooltip((network.name.empty() ? "Disconnected" : network.name) + "\n" + upload + " Up / " + download + " Down");
            }
            else
            {
                networkText->SetText(text);
                sensor.SetTooltip(network.name.empty() ? "Disconnected" : network.name);
            }

            // The full scale follows the connection (link speed or fastest seen), unless configured
            sensor.SetLimitUp({(double)config.minUploadBytes, network.maxUploadBps});
            sensor.SetLimitDown({(double)config.minDownloadBytes, network.maxDownloadBps});

            sensor.SetUp(bpsUp);
            sensor.SetDown(bpsDown);

            return TimerResult::Ok;
        }

        TimerResult UpdateTitle(Text& text)
        {
            std::string title = System::GetActiveWindowTitle();
            if (title.size() > Config::Get().maxTitleLength)
            {
                constexpr std::string_view ellipsis = "...";
                uint32_t newLength = std::max(Config::Get().maxTitleLength - ellipsis.size(), (size_t)0);
                title.resize(newLength);
                title += ellipsis;
            }
            text.SetText(title);
            return TimerResult::Ok;
        }

        static std::vector<Button*> workspaces;
        static std::vector<Button*> specialWorkspaces;
        TimerResult UpdateWorkspaces(Box& box)
        {
            System::PollWorkspaces(monitor, workspaces.size());
            uint32_t maxWorkspace = Config::Get().workspaceHideUnused ? System::GetMaxUsedWorkspace() : 0;
            for (size_t i = 0; i < workspaces.size(); i++)
            {
                if (Config::Get().workspaceHideUnused)
                {
                    // Only show ws's, who are before the max used ws
                    workspaces[i]->SetVisible(i < maxWorkspace);
                }

                switch (System::GetWorkspaceStatus(i + 1))
                {
                case System::WorkspaceStatus::Dead: workspaces[i]->SetClass("ws-dead"); break;
                case System::WorkspaceStatus::Inactive: workspaces[i]->SetClass("ws-inactive"); break;
                case System::WorkspaceStatus::Visible: workspaces[i]->SetClass("ws-visible"); break;
                case System::WorkspaceStatus::Current: workspaces[i]->SetClass("ws-current"); break;
                case System::WorkspaceStatus::Active: workspaces[i]->SetClass("ws-active"); break;
                default: break;
                }
                workspaces[i]->SetText(System::GetWorkspaceSymbol(i));
            }

            // Hyprland special (scratchpad) workspaces live in a dedicated box (the
            // one this timer is attached to), separate from the regular workspace
            // buttons. They appear/disappear as the scratchpads are created/removed.
            size_t numSpecial = System::GetNumSpecialWorkspaces();
            if (specialWorkspaces.size() != numSpecial)
            {
                // Rebuild the special workspace buttons from scratch. Removing all
                // existing children first is safer than only trimming the front,
                // which could leave stale buttons (with old labels) behind.
                while (box.GetWidgets().size() > 0)
                {
                    box.RemoveChild(box.GetWidgets().size() - 1);
                }
                specialWorkspaces.clear();
                for (size_t i = 0; i < numSpecial; i++)
                {
                    auto special = Widget::Create<Button>();
                    Utils::SetTransform(*special, {8, false, Alignment::Fill});
                    special->OnClick(
                        [i](Button&)
                        {
                            System::ToggleSpecialWorkspace((uint32_t)i);
                        });
                    specialWorkspaces.push_back(special.get());
                    box.AddChild(std::move(special));
                }
            }
            for (size_t i = 0; i < specialWorkspaces.size(); i++)
            {
                if (System::GetSpecialWorkspaceStatus((uint32_t)i) == System::WorkspaceStatus::SpecialActive)
                    specialWorkspaces[i]->SetClass("ws-special-active");
                else
                    specialWorkspaces[i]->SetClass("ws-special-inactive");
                specialWorkspaces[i]->SetText(System::GetSpecialWorkspaceName((uint32_t)i));
            }
            return TimerResult::Ok;
        }

        void ScrollWorkspaces(EventBox&, ScrollDirection direction)
        {
            switch (direction)
            {
            case ScrollDirection::Up:
                if (Config::Get().workspaceScrollInvert)
                    System::GotoNextWorkspace('+');
                else
                    System::GotoNextWorkspace('-');
                break;
            case ScrollDirection::Down:
                if (Config::Get().workspaceScrollInvert)
                    System::GotoNextWorkspace('-');
                else
                    System::GotoNextWorkspace('+');
                break;
            default: break;
            }
        }
    }

    /// A circular sensor (disk, RAM, CPU, ...) that reveals its text on hover, or shows it as tooltip (SensorTooltips)
    void WidgetSensor(Widget& parent, TimerCallback<Sensor>&& callback, const std::string& sensorName, Text*& textPtr, Side side)
    {
        auto eventBox = Widget::Create<EventBox>();
        Utils::SetTransform(*eventBox, {-1, false, SideToAlignment(side)});
        {
            auto box = Widget::Create<Box>();
            auto widgetClass = sensorName + "-widget";
            box->SetSpacing({0, false});
            box->SetClass(widgetClass);
            box->AddClass("widget");
            box->AddClass("sensor");
            box->SetOrientation(Utils::GetOrientation());
            {
                std::unique_ptr<Revealer> revealer = nullptr;
                if (!Config::Get().sensorTooltips)
                {
                    revealer = Widget::Create<Revealer>();
                    revealer->SetTransition({Utils::GetTransitionType(SideToDefaultTransition(side)), 500});
                    // Add event to eventbox for the revealer to open
                    eventBox->SetHoverFn(
                        [textRevealer = revealer.get()](EventBox&, bool hovered)
                        {
                            textRevealer->SetRevealed(hovered);
                        });
                    {
                        auto text = Widget::Create<Text>();
                        text->SetAngle(Utils::GetAngle());
                        auto textClass = sensorName + "-data-text";
                        text->SetClass(textClass);
                        // Since we don't know, on which side the text is, add padding to both sides.
                        // This creates double padding on the side opposite to the sensor.
                        // TODO: Remove that padding.
                        Utils::SetTransform(*text, {-1, true, Alignment::Fill, 6, 6});
                        textPtr = text.get();
                        revealer->AddChild(std::move(text));
                    }
                }

                auto sensor = Widget::Create<Sensor>();
                double angle = -90;
                switch (Config::Get().location)
                {
                case 'T':
                case 'B': angle = -90; break;
                case 'L':
                case 'R': angle = RotatedIcons() ? -90 : 0; break;
                }
                sensor->SetStyle({angle});
                auto sensorClass = sensorName + "-util-progress";
                sensor->SetClass(sensorClass);
                sensor->AddTimer<Sensor>(std::move(callback), DynCtx::updateTime);
                Utils::SetTransform(*sensor, {(int)Config::Get().sensorSize, true, Alignment::Fill});

                switch (side)
                {
                case Side::Right:
                case Side::Center:
                {
                    if (!Config::Get().sensorTooltips)
                        box->AddChild(std::move(revealer));
                    box->AddChild(std::move(sensor));
                    break;
                }
                case Side::Left:
                {
                    // Invert
                    box->AddChild(std::move(sensor));
                    if (!Config::Get().sensorTooltips)
                        box->AddChild(std::move(revealer));
                    break;
                }
                }
            }
            eventBox->AddChild(std::move(box));
        }

        parent.AddChild(std::move(eventBox));
    }

    // Handles in and out
    /// Speaker (and optionally microphone) volume: icon and slider, scroll changes the volume, click mutes
    void WidgetAudio(Widget& parent, Side side)
    {
        enum class AudioType
        {
            Input,
            Output
        };
        auto widgetAudioVolume = [](Widget& parent, AudioType type)
        {
            if (Config::Get().audioNumbers)
            {
                auto eventBox = Widget::Create<EventBox>();
                auto text = Widget::Create<Text>();
                text->SetAngle(Utils::GetAngle());
                Utils::SetTransform(*text, {-1, true, Alignment::Fill});
                switch (type)
                {
                case AudioType::Input:
                    text->SetClass("mic-volume");
                    DynCtx::micSlider = text.get();
                    break;
                case AudioType::Output:
                    text->SetClass("audio-volume");
                    DynCtx::audioSlider = text.get();
                    break;
                }
                eventBox->SetScrollFn(
                    [type, text = text.get()](EventBox&, ScrollDirection direction)
                    {
                        double delta = (double)Config::Get().audioScrollSpeed / 100.;
                        delta *= direction == ScrollDirection::Down ? -1 : 1;
                        switch (type)
                        {
                        case AudioType::Input: DynCtx::OnChangeVolumeSourceDelta(delta); break;
                        case AudioType::Output: DynCtx::OnChangeVolumeSinkDelta(delta); break;
                        }
                    });
                eventBox->AddChild(std::move(text));
                parent.AddChild(std::move(eventBox));
            }
            else
            {
                auto slider = Widget::Create<Slider>();
                slider->SetOrientation(Utils::GetOrientation());
                Utils::SetTransform(*slider, {100, true, Alignment::Fill});
                slider->SetInverted(true);
                switch (type)
                {
                case AudioType::Input:
                    slider->SetClass("mic-volume");
                    slider->OnValueChange(DynCtx::OnChangeVolumeSource);
                    DynCtx::micSlider = slider.get();
                    break;
                case AudioType::Output:
                    slider->SetClass("audio-volume");
                    slider->OnValueChange(DynCtx::OnChangeVolumeSink);
                    DynCtx::audioSlider = slider.get();
                    break;
                }
                slider->SetRange({0, 1, 0.01});
                slider->SetScrollSpeed((double)Config::Get().audioScrollSpeed / 100.);

                parent.AddChild(std::move(slider));
            }
        };

        auto widgetAudioBody = [&widgetAudioVolume, side](Widget& parent, AudioType type)
        {
            auto box = Widget::Create<Box>();
            box->SetSpacing({8, false});
            box->AddClass("widget");
            switch (type)
            {
            case AudioType::Input: box->AddClass("mic"); break;
            case AudioType::Output: box->AddClass("audio"); break;
            }

            Utils::SetTransform(*box, {-1, false, SideToAlignment(side)});
            box->SetOrientation(Utils::GetOrientation());
            {
                auto icon = Widget::Create<Button>();
                icon->SetAngle(Utils::GetAngle());
                switch (type)
                {
                case AudioType::Input:
                    icon->SetClass("mic-icon");
                    icon->SetText(Config::Get().micHighIcon);
                    icon->OnClick(DynCtx::OnToggleSource);
                    DynCtx::micIcon = icon.get();
                    break;
                case AudioType::Output:
                    icon->SetClass("audio-icon");
                    icon->SetText(Config::Get().speakerHighIcon);
                    icon->OnClick(DynCtx::OnToggleSink);
                    if (!RotatedIcons())
                        Utils::SetTransform(*icon, {-1, true, Alignment::Fill, 0, 6});
                    DynCtx::audioIcon = icon.get();
                    break;
                }

                if (Config::Get().audioRevealer)
                {
                    EventBox& eventBox = static_cast<EventBox&>(parent);
                    auto revealer = Widget::Create<Revealer>();
                    revealer->SetTransition({Utils::GetTransitionType(SideToDefaultTransition(side)), 500});
                    // Add event to eventbox for the revealer to open
                    eventBox.SetHoverFn(
                        [slideRevealer = revealer.get()](EventBox&, bool hovered)
                        {
                            slideRevealer->SetRevealed(hovered);
                        });
                    {
                        widgetAudioVolume(*revealer, type);
                    }

                    box->AddChild(std::move(revealer));
                }
                else
                {
                    // Straight forward
                    widgetAudioVolume(*box, type);
                }

                box->AddChild(std::move(icon));
            }
            parent.AddChild(std::move(box));
        };

        if (Config::Get().audioRevealer)
        {
            // Need an EventBox
            if (Config::Get().audioInput)
            {
                auto eventBox = Widget::Create<EventBox>();
                widgetAudioBody(*eventBox, AudioType::Input);
                parent.AddChild(std::move(eventBox));
            }
            // Need an EventBox
            auto eventBox = Widget::Create<EventBox>();
            widgetAudioBody(*eventBox, AudioType::Output);
            parent.AddChild(std::move(eventBox));
        }
        else
        {
            // Just invoke it.
            if (Config::Get().audioInput)
            {
                widgetAudioBody(parent, AudioType::Input);
            }
            widgetAudioBody(parent, AudioType::Output);
        }
        parent.AddTimer<Widget>(DynCtx::UpdateAudio, DynCtx::updateTimeFast);
    }

    /// Out-of-date package count; hidden while there are none
    void WidgetPackages(Widget& parent, Side)
    {
        auto text = Widget::Create<Button>();
        text->SetText("");
        text->SetVisible(false);
        text->SetClass("package-empty");
        text->OnClick(
            [](Button&)
            {
                System::RunUpdateInTerminal();
            });
        text->AddClass("widget");
        text->SetAngle(Utils::GetAngle());
        text->AddTimer<Button>(DynCtx::UpdatePackages, 1000 * Config::Get().checkUpdateInterval, TimerDispatchBehaviour::ImmediateDispatch);

        // Fix alignment when icons are always upside
        if (RotatedIcons())
        {
            Utils::SetTransform(*text, Transform{}, 10, 0);
        }

        parent.AddChild(std::move(text));
    }

    // Shared layout of the two toggle widgets (night light, hypridle)
    template<typename UpdateFn>
    /// Shared layout of the two toggle widgets: an icon button that is refreshed by a timer (`update`) and toggles on click
    static void WidgetToggle(Widget& parent, Side side, const char* name, UpdateFn&& update, Callback<Button>&& onClick, uint32_t pollMS)
    {
        auto box = Widget::Create<Box>();
        box->SetSpacing({0, false});
        box->AddClass("widget");
        box->AddClass(name);
        box->SetOrientation(Utils::GetOrientation());
        Utils::SetTransform(*box, {-1, false, SideToAlignment(side)});
        {
            auto button = Widget::Create<Button>();
            button->SetAngle(Utils::GetAngle());
            if (RotatedIcons())
                Utils::SetTransform(*button, Transform{}, 0, 2);
            else
                Utils::SetTransform(*button, {-1, true, Alignment::Fill, 0, 0});
            button->OnClick(std::move(onClick));
            button->AddTimer<Button>(
                [update](Button& button)
                {
                    update(button);
                    return TimerResult::Ok;
                },
                pollMS);
            box->AddChild(std::move(button));
        }
        parent.AddChild(std::move(box));
    }

    /// Updates the night light button to show `enabled`
    static void ShowNightLight(Button& button, bool enabled)
    {
        button.SetClass(enabled ? "nightlight-on" : "nightlight-off");
        button.SetText(enabled ? Config::Get().nightLightOnIcon : Config::Get().nightLightOffIcon);
        button.SetTooltip(enabled ? "Night light on (" + std::to_string(Config::Get().nightLightTemperature) + "K), click to disable"
                                  : "Night light off, click to enable");
    }

    /// Night light toggle (hyprsunset)
    void WidgetNightLight(Widget& parent, Side side)
    {
        WidgetToggle(
            parent, side, "nightlight",
            [](Button& button)
            {
                // The state is queried asynchronously; this shows the last known state.
                System::RefreshNightLight();
                ShowNightLight(button, System::IsNightLightEnabled());
            },
            [](Button& button)
            {
                System::SetNightLight(!System::IsNightLightEnabled());
                ShowNightLight(button, System::IsNightLightEnabled());
            },
            3000);
    }

    /// Updates the hypridle button to show `enabled`
    static void ShowHypridle(Button& button, bool enabled)
    {
        button.SetClass(enabled ? "hypridle-enabled" : "hypridle-disabled");
        button.SetText(enabled ? Config::Get().hypridleEnabledIcon : Config::Get().hypridleDisabledIcon);
        button.SetTooltip(enabled ? "Screen idle handling (hypridle) active, click to disable temporarily"
                                  : "Screen idle handling (hypridle) disabled, click to enable");
    }

    /// Toggle that temporarily disables hypridle
    void WidgetHypridle(Widget& parent, Side side)
    {
        WidgetToggle(
            parent, side, "hypridle",
            [](Button& button)
            {
                ShowHypridle(button, System::IsHypridleEnabled());
            },
            [](Button& button)
            {
                bool enable = !System::IsHypridleEnabled();
                System::SetHypridle(enable);
                ShowHypridle(button, enable);
            },
            2000);
    }

    /// Upload/download arrows, colored by speed. Hovering shows the connection type icon and both speeds
    void WidgetNetwork(Widget& parent, Side side)
    {
        auto eventBox = Widget::Create<EventBox>();
        Utils::SetTransform(*eventBox, {-1, false, SideToAlignment(side)});
        {
            auto box = Widget::Create<Box>();
            box->SetSpacing({0, false});
            box->AddClass("widget");
            box->AddClass("network");
            box->SetOrientation(Utils::GetOrientation());
            {
                auto revealer = Widget::Create<Revealer>();
                if (!Config::Get().sensorTooltips)
                {
                    revealer->SetTransition({Utils::GetTransitionType(SideToDefaultTransition(side)), 500});
                    // Add event to eventbox for the revealer to open
                    eventBox->SetHoverFn(
                        [textRevealer = revealer.get()](EventBox&, bool hovered)
                        {
                            textRevealer->SetRevealed(hovered);
                        });
                    {
                        auto text = Widget::Create<Text>();
                        text->SetClass("network-data-text");
                        text->SetAngle(Utils::GetAngle());
                        // Margins have the same problem as the WidgetSensor ones...
                        Utils::SetTransform(*text, {-1, true, Alignment::Fill, 6, 6});
                        DynCtx::networkText = text.get();
                        revealer->AddChild(std::move(text));
                    }
                }

                auto sensor = Widget::Create<NetworkSensor>();
                sensor->SetAngle(Utils::GetAngle());
                sensor->AddTimer<NetworkSensor>(DynCtx::UpdateNetwork, DynCtx::updateTime);
                Utils::SetTransform(*sensor, {(int)Config::Get().networkIconSize, true, Alignment::Fill});

                switch (side)
                {
                case Side::Right:
                case Side::Center:
                {
                    if (!Config::Get().sensorTooltips)
                        box->AddChild(std::move(revealer));
                    box->AddChild(std::move(sensor));
                    break;
                }
                case Side::Left:
                {
                    // Invert
                    box->AddChild(std::move(sensor));
                    if (!Config::Get().sensorTooltips)
                        box->AddChild(std::move(revealer));
                    break;
                }
                }
            }
            eventBox->AddChild(std::move(box));
        }

        parent.AddChild(std::move(eventBox));
    }

    /// Shorthand for all sensors: disk, VRAM, GPU, RAM, CPU and battery
    void WidgetSensors(Widget& parent, Side side)
    {
        auto box = Widget::Create<Box>();
        box->SetClass("sensors");
        {
            WidgetSensor(*box, DynCtx::UpdateDisk, "disk", DynCtx::diskText, side);
#ifdef WITH_AMD
            if (RuntimeConfig::Get().hasAMD)
            {
                WidgetSensor(*box, DynCtx::UpdateVRAM, "vram", DynCtx::vramText, side);
                WidgetSensor(*box, DynCtx::UpdateGPU, "gpu", DynCtx::gpuText, side);
            }
#endif
            WidgetSensor(*box, DynCtx::UpdateRAM, "ram", DynCtx::ramText, side);
            WidgetSensor(*box, DynCtx::UpdateCPU, "cpu", DynCtx::cpuText, side);
            // Only show battery percentage if battery folder is set and exists
            if (System::GetBatteryPercentage() >= 0)
            {
                WidgetSensor(*box, DynCtx::UpdateBattery, "battery", DynCtx::batteryText, side);
            }
        }
        parent.AddChild(std::move(box));
    }

    /// Power menu: shutdown button that reveals logout, lock, suspend and restart. Each needs a second click to confirm
    void WidgetPower(Widget& parent, Side side)
    {
        // TODO: Abstract this (Currently not DRY)
        static bool activatedExit = false;
        static bool activatedLock = false;
        static bool activatedSuspend = false;
        static bool activatedReboot = false;
        static bool activatedShutdown = false;

        auto setActivate = [](Button& button, bool& activeBool, bool activate)
        {
            if (activate)
            {
                button.AddClass("system-confirm");
                button.AddTimer<Button>(
                    [&](Button& button)
                    {
                        button.RemoveClass("system-confirm");
                        activeBool = false;
                        return TimerResult::Delete;
                    },
                    2000, TimerDispatchBehaviour::LateDispatch);
            }
            else
            {
                button.RemoveClass("system-confirm");
            }
            activeBool = activate;
        };

        auto eventBox = Widget::Create<EventBox>();
        eventBox->SetHoverFn(DynCtx::PowerBoxEvent);
        Utils::SetTransform(*eventBox, {-1, false, SideToAlignment(side)});
        {
            auto powerBox = Widget::Create<Box>();
            powerBox->SetClass("power-box");
            powerBox->AddClass("widget");
            powerBox->SetSpacing({0, false});
            powerBox->SetOrientation(Utils::GetOrientation());
            {
                auto revealer = Widget::Create<Revealer>();
                DynCtx::powerBoxRevealer = revealer.get();
                revealer->SetTransition({Utils::GetTransitionType(SideToDefaultTransition(side)), 500});
                {
                    auto powerBoxExpand = Widget::Create<Box>();
                    powerBoxExpand->SetClass("power-box-expand");
                    if (!RotatedIcons())
                    {
                        powerBoxExpand->SetSpacing({0, true});
                        Utils::SetTransform(*powerBoxExpand, {-1, true, Alignment::Fill, 0, 6});
                    }
                    powerBoxExpand->SetOrientation(Utils::GetOrientation());
                    {
                        auto exitButton = Widget::Create<Button>();
                        exitButton->SetClass("exit-button");
                        exitButton->SetText(Config::Get().exitIcon);
                        exitButton->SetAngle(Utils::GetAngle());
                        if (RotatedIcons())
                        {
                            // Align in center
                            Utils::SetTransform(*exitButton, Transform{}, 0, 2);
                        }
                        exitButton->OnClick(
                            [setActivate](Button& but)
                            {
                                if (activatedExit)
                                {
                                    System::ExitWM();
                                    setActivate(but, activatedExit, false);
                                }
                                else
                                {
                                    setActivate(but, activatedExit, true);
                                }
                            });

                        auto lockButton = Widget::Create<Button>();
                        lockButton->SetClass("lock-button");
                        lockButton->SetText(Config::Get().lockIcon);
                        lockButton->SetAngle(Utils::GetAngle());
                        if (RotatedIcons())
                        {
                            // Align in center
                            Utils::SetTransform(*lockButton, Transform{}, 0, 2);
                        }
                        lockButton->OnClick(
                            [setActivate](Button& but)
                            {
                                if (activatedLock)
                                {
                                    System::Lock();
                                    setActivate(but, activatedLock, false);
                                }
                                else
                                {
                                    setActivate(but, activatedLock, true);
                                }
                            });

                        auto sleepButton = Widget::Create<Button>();
                        sleepButton->SetClass("sleep-button");
                        sleepButton->SetText(Config::Get().sleepIcon);
                        sleepButton->SetAngle(Utils::GetAngle());
                        if (RotatedIcons())
                        {
                            // Align in center
                            Utils::SetTransform(*sleepButton, Transform{}, 0, 2);
                        }
                        sleepButton->OnClick(
                            [setActivate](Button& but)
                            {
                                if (activatedSuspend)
                                {
                                    System::Suspend();
                                    setActivate(but, activatedSuspend, false);
                                }
                                else
                                {
                                    setActivate(but, activatedSuspend, true);
                                }
                            });

                        auto rebootButton = Widget::Create<Button>();
                        rebootButton->SetClass("reboot-button");
                        rebootButton->SetText(Config::Get().rebootIcon);
                        rebootButton->SetAngle(Utils::GetAngle());

                        if (!RotatedIcons())
                        {
                            Utils::SetTransform(*rebootButton, {-1, false, Alignment::Fill, 0, 6});
                        }
                        else
                        {
                            // Align in center
                            Utils::SetTransform(*rebootButton, Transform{}, 0, 2);
                        }

                        rebootButton->OnClick(
                            [setActivate](Button& but)
                            {
                                if (activatedReboot)
                                {
                                    System::Reboot();
                                    setActivate(but, activatedReboot, false);
                                }
                                else
                                {
                                    setActivate(but, activatedReboot, true);
                                }
                            });

                        powerBoxExpand->AddChild(std::move(exitButton));
                        powerBoxExpand->AddChild(std::move(lockButton));
                        powerBoxExpand->AddChild(std::move(sleepButton));
                        powerBoxExpand->AddChild(std::move(rebootButton));
                    }

                    revealer->AddChild(std::move(powerBoxExpand));
                }

                auto powerButton = Widget::Create<Button>();
                powerButton->SetClass("power-button");
                powerButton->SetText(Config::Get().shutdownIcon);
                powerButton->SetAngle(Utils::GetAngle());

                Utils::SetTransform(*powerButton, {24, false, Alignment::Fill}, RotatedIcons() ? 10 : 0, 0);

                powerButton->OnClick(
                    [setActivate](Button& but)
                    {
                        if (activatedShutdown)
                        {
                            System::Shutdown();
                            setActivate(but, activatedShutdown, false);
                        }
                        else
                        {
                            setActivate(but, activatedShutdown, true);
                        }
                    });

                switch (side)
                {
                case Side::Right:
                case Side::Center:
                {
                    powerBox->AddChild(std::move(revealer));
                    powerBox->AddChild(std::move(powerButton));
                    break;
                }
                case Side::Left:
                {
                    // Invert
                    powerBox->AddChild(std::move(powerButton));
                    powerBox->AddChild(std::move(revealer));
                    break;
                }
                }
            }
            eventBox->AddChild(std::move(powerBox));
        }

        parent.AddChild(std::move(eventBox));
    }

    /// Hyprland workspace buttons (and scratchpads)
    void WidgetWorkspaces(Widget& parent, Side side)
    {
        auto eventBox = Widget::Create<EventBox>();
        eventBox->SetScrollFn(DynCtx::ScrollWorkspaces);
        Utils::SetTransform(*eventBox, {-1, false, SideToAlignment(side)});
        {
            auto outerBox = Widget::Create<Box>();
            outerBox->SetSpacing({8, false});
            outerBox->AddClass("widget");
            outerBox->SetOrientation(Utils::GetOrientation());
            {
                auto box = Widget::Create<Box>();
                box->SetSpacing({8, true});
                box->AddClass("workspaces");
                box->AddClass("widget");
                box->SetOrientation(Utils::GetOrientation());
                {
                    DynCtx::workspaces.resize(Config::Get().numWorkspaces);
                    for (size_t i = 0; i < DynCtx::workspaces.size(); i++)
                    {
                        auto workspace = Widget::Create<Button>();
                        Utils::SetTransform(*workspace, {8, false, Alignment::Fill});
                        workspace->OnClick(
                            [i](Button&)
                            {
                                System::GotoWorkspace((uint32_t)i + 1);
                            });
                        DynCtx::workspaces[i] = workspace.get();
                        box->AddChild(std::move(workspace));
                    }
                }
                outerBox->AddChild(std::move(box));

                // Special (scratchpad) workspaces are kept in their own box so the
                // regular workspace buttons stay evenly sized regardless of the
                // (wider text) special workspace buttons.
                auto specialBox = Widget::Create<Box>();
                specialBox->SetSpacing({8, false});
                specialBox->AddClass("workspaces-special");
                specialBox->AddClass("widget");
                specialBox->SetOrientation(Utils::GetOrientation());
                specialBox->AddTimer<Box>(DynCtx::UpdateWorkspaces, DynCtx::updateTimeFast);
                outerBox->AddChild(std::move(specialBox));
            }
            eventBox->AddChild(std::move(outerBox));
        }
        parent.AddChild(std::move(eventBox));
    }

    /// Splits a leading symbol (a non-ASCII glyph followed by a space, e.g. "󰥔 %I:%M %p") from a time format.
    /// The symbol gets its own label, so that it can be as large as the other icons of the bar.
    static void SplitFormatIcon(const std::string& format, std::string& icon, std::string& rest)
    {
        icon.clear();
        rest = format;
        if (format.empty() || static_cast<unsigned char>(format[0]) < 0x80)
            return;
        size_t glyphEnd = 1;
        while (glyphEnd < format.size() && (static_cast<unsigned char>(format[glyphEnd]) & 0xC0) == 0x80)
            glyphEnd++;
        icon = format.substr(0, glyphEnd);
        size_t textStart = format.find_first_not_of(' ', glyphEnd);
        rest = textStart == std::string::npos ? "" : format.substr(textStart);
    }

    /// A clock label: [symbol] [formatted time]. The time is updated every second.
    static std::unique_ptr<Widget> CreateClock(const std::string& format)
    {
        std::string icon, rest;
        SplitFormatIcon(format, icon, rest);

        auto box = Widget::Create<Box>();
        box->SetSpacing({4, false});
        box->SetOrientation(Utils::GetOrientation());
        if (!icon.empty())
        {
            auto symbol = Widget::Create<Text>();
            symbol->SetClass("time-icon");
            symbol->SetAngle(Utils::GetAngle());
            symbol->SetText(icon);
            box->AddChild(std::move(symbol));
        }
        auto time = Widget::Create<Text>();
        time->SetClass("time-text");
        time->SetAngle(Utils::GetAngle());
        time->SetText("Uninitialized");
        time->AddTimer<Text>(
            [rest](Text& text)
            {
                text.SetText(System::GetTime(rest));
                return TimerResult::Ok;
            },
            1000, TimerDispatchBehaviour::ImmediateDispatch);
        box->AddChild(std::move(time));
        return box;
    }

    /// Clock, optionally with the additional date label on hover
    void WidgetTime(Widget& parent, Side side)
    {
        if (!Config::Get().timeFullOnHover)
        {
            auto time = CreateClock(Config::Get().dateTimeStyle);
            Utils::SetTransform(*time, {-1, side == Side::Center, SideToAlignment(side)});
            time->SetClass("widget");
            parent.AddChild(std::move(time));
            return;
        }

        auto eventBox = Widget::Create<EventBox>();
        Utils::SetTransform(*eventBox, {-1, side == Side::Center, SideToAlignment(side)});
        eventBox->SetClass("widget");
        // Put the event box window above its children, so the revealer animation
        // doesn't fire enter/leave crossings that make the reveal flicker on hover.
        eventBox->SetOnCreate(
            [](Widget& w)
            {
                gtk_event_box_set_above_child(GTK_EVENT_BOX(w.Get()), TRUE);
            });
        {
            auto box = Widget::Create<Box>();
            box->SetSpacing({5, false});
            box->SetOrientation(Utils::GetOrientation());
            {
                // The date is revealed to the left of the (fixed) time on hover.
                auto revealer = Widget::Create<Revealer>();
                revealer->SetTransition({Utils::GetTransitionType(SideToDefaultTransition(side)), 500});
                // Add event to eventbox for the revealer to open
                eventBox->SetHoverFn(
                    [timeRevealer = revealer.get()](EventBox&, bool hovered)
                    {
                        timeRevealer->SetRevealed(hovered);
                    });
                auto dateBox = CreateClock(Config::Get().dateTimeStyleFull);
                Utils::SetTransform(*dateBox, {-1, true, Alignment::Fill});
                dateBox->SetClass("widget");
                revealer->AddChild(std::move(dateBox));
                box->AddChild(std::move(revealer));
            }
            {
                // The time stays fixed, regardless of whether the date is revealed or not.
                auto time = CreateClock(Config::Get().dateTimeStyle);
                Utils::SetTransform(*time, {-1, true, Alignment::Fill});
                time->SetClass("widget");
                box->AddChild(std::move(time));
            }
            eventBox->AddChild(std::move(box));
        }
        parent.AddChild(std::move(eventBox));
    }

    /// Title of the focused window
    void WidgetTitle(Widget& parent, Side side)
    {
        auto title = Widget::Create<Text>();
        Utils::SetTransform(*title, {-1, side == Side::Center, SideToAlignment(side)});
        title->SetAngle(Utils::GetAngle());
        title->SetClass("widget");
        title->AddClass("title-text");
        title->SetText("Uninitialized");
        title->AddTimer<Text>(DynCtx::UpdateTitle, DynCtx::updateTimeFast);
        parent.AddChild(std::move(title));
    }

    /// Creates the widget called `widgetName` (as used in the WidgetsLeft/Center/Right options) in `parent`
    void ChooseWidgetToDraw(const std::string& widgetName, Widget& parent, Side side)
    {
        if (widgetName == "Workspaces")
        {
            if (RuntimeConfig::Get().hasWorkspaces)
            {
                WidgetWorkspaces(parent, side);
            }
            return;
        }
        if (widgetName == "Time")
        {
            WidgetTime(parent, side);
            return;
        }
        if (widgetName == "Title")
        {
            WidgetTitle(parent, side);
            return;
        }
        if (widgetName == "Tray")
        {
#ifdef WITH_SNI
            SNI::WidgetSNI(parent);
#endif
            return;
        }
        if (widgetName == "Packages")
        {
            WidgetPackages(parent, side);
            return;
        }
        if (widgetName == "Audio")
        {
            WidgetAudio(parent, side);
            return;
        }
        if (widgetName == "Bluetooth")
        {
            LOG("Warning: The Bluetooth widget has been removed; remove it from your widget lists.");
            return;
        }
        if (widgetName == "NightLight")
        {
            WidgetNightLight(parent, side);
            return;
        }
        if (widgetName == "Hypridle")
        {
            WidgetHypridle(parent, side);
            return;
        }
        if (widgetName == "Network")
        {
            if (Config::Get().networkWidget && RuntimeConfig::Get().hasNet)
                WidgetNetwork(parent, side);
            return;
        }
        // Cheeky shorthand for all sensors
        if (widgetName == "Sensors")
        {
            WidgetSensors(parent, side);
            return;
        }
        if (widgetName == "Disk")
        {
            WidgetSensor(parent, DynCtx::UpdateDisk, "disk", DynCtx::diskText, side);
            return;
        }
        if (widgetName == "VRAM")
        {
#ifdef WITH_AMD
            if (RuntimeConfig::Get().hasAMD)
                WidgetSensor(parent, DynCtx::UpdateVRAM, "vram", DynCtx::vramText, side);
            return;
#endif
        }
        if (widgetName == "GPU")
        {
#ifdef WITH_AMD
            if (RuntimeConfig::Get().hasAMD)
                WidgetSensor(parent, DynCtx::UpdateGPU, "gpu", DynCtx::gpuText, side);
            return;
#endif
        }
        if (widgetName == "RAM")
        {
            WidgetSensor(parent, DynCtx::UpdateRAM, "ram", DynCtx::ramText, side);
            return;
        }
        if (widgetName == "CPU")
        {
            WidgetSensor(parent, DynCtx::UpdateCPU, "cpu", DynCtx::cpuText, side);
            return;
        }
        if (widgetName == "Battery")
        {
            // Only show battery percentage if battery folder is set and exists
            if (System::GetBatteryPercentage() >= 0)
                WidgetSensor(parent, DynCtx::UpdateBattery, "battery", DynCtx::batteryText, side);
            return;
        }
        if (widgetName == "Power")
        {
            WidgetPower(parent, side);
            return;
        }
        LOG_ERROR("Unknown widget name in the config: "
                  << widgetName << "!"
                  << "\n\tKnown names are: Workspaces, Time, Tray, Packages, Audio, NightLight, Hypridle, Network, Sensors, Disk, "
                     "VRAM, GPU, RAM, CPU, Battery, Power, Title");
    }

    void Create(Window& window, const std::string& monitorName)
    {
        DynCtx::workspaces.clear();
        DynCtx::specialWorkspaces.clear();
        ASSERT(!window.GetName().empty(), "Error: The bar requires a specified monitor. Use 'gBar bar <monitor>' instead!");
        monitor = monitorName;

        auto mainWidget = Widget::Create<Box>();
        mainWidget->SetOrientation(Utils::GetOrientation());
        mainWidget->SetSpacing({0, false});
        mainWidget->SetClass("bar");
        {
            // Calculate how much space we need have for the left widget.
            // The center widget will come directly after that.
            // This ensures that the center widget is centered.
            bool topToBottom = Config::Get().location == 'L' || Config::Get().location == 'R';
            int windowCenter = (topToBottom ? window.GetHeight() : window.GetWidth()) / 2;
            int endLeftWidgets = windowCenter - Config::Get().centerSpace / 2;

            if (!Config::Get().centerWidgets)
            {
                // Don't care if time is centered or not.
                endLeftWidgets = -1;
            }

            auto leftWithPadding = Widget::Create<Box>();
            leftWithPadding->SetSpacing({6, false});
            leftWithPadding->SetClass("left-with-padding");
            leftWithPadding->SetOrientation(Utils::GetOrientation());
            // For centerTime the width of the left widget handles the centering.
            // For not centerTime we want to set it as much right as possible. So let this expand as much as possible.
            Utils::SetTransform(*leftWithPadding, {endLeftWidgets, !Config::Get().centerWidgets, Alignment::Left, 12, 0});

            auto left = Widget::Create<Box>();
            left->SetClass("left");
            left->SetOrientation(Utils::GetOrientation());
            Utils::SetTransform(*left, {-1, false, Alignment::Left});

            for (auto& widget : Config::Get().widgetsLeft)
            {
                ChooseWidgetToDraw(widget, *left, Side::Left);
            }
            leftWithPadding->AddChild(std::move(left));

            auto center = Widget::Create<Box>();
            center->SetClass("center");
            center->SetOrientation(Utils::GetOrientation());
            Utils::SetTransform(*center, {(int)Config::Get().centerSpace, false, Alignment::Left});
            center->SetSpacing({6, false});

            for (auto& widget : Config::Get().widgetsCenter)
            {
                ChooseWidgetToDraw(widget, *center, Side::Center);
            }

            auto right = Widget::Create<Box>();
            right->SetClass("right");
            right->SetSpacing({4, false});
            right->SetOrientation(Utils::GetOrientation());
            Utils::SetTransform(*right, {-1, true, Alignment::Right, 0, 10});

            for (auto& widget : Config::Get().widgetsRight)
            {
                ChooseWidgetToDraw(widget, *right, Side::Right);
            }

            mainWidget->AddChild(std::move(leftWithPadding));
            mainWidget->AddChild(std::move(center));
            mainWidget->AddChild(std::move(right));
        }

        Anchor anchor;
        switch (Config::Get().location)
        {
        case 'T': anchor = Anchor::Top | Anchor::Left | Anchor::Right; break;
        case 'B': anchor = Anchor::Bottom | Anchor::Left | Anchor::Right; break;
        case 'L': anchor = Anchor::Left | Anchor::Top | Anchor::Bottom; break;
        case 'R': anchor = Anchor::Right | Anchor::Top | Anchor::Bottom; break;
        default: LOG_ERROR("Invalid location char \"" << Config::Get().location << "\"!"); anchor = Anchor::Top | Anchor::Left | Anchor::Right;
        }
        window.SetAnchor(anchor);
        // An auto-hiding bar reserves the space it currently occupies, so windows resize as it expands and collapses.
        window.SetAutoHide(Config::Get().autoHide, Config::Get().autoHideDelay, Config::Get().autoHideTriggerSize);
        window.SetExclusive(true);
        window.SetMainWidget(std::move(mainWidget));
    }
}
