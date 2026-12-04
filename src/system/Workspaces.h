/**
 * @file Workspaces.h
 * @brief Hyprland workspaces: polling via the Hyprland IPC socket and switching via hyprctl.
 */
#pragma once
#include "Common.h"
#include "System.h"
#include "Config.h"

#include <cstdint>
#include <string>
#include <cstdlib>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace Workspaces
{
    /// Checks for a running Hyprland (HYPRLAND_INSTANCE_SIGNATURE); clears RuntimeConfig::hasWorkspaces otherwise.
    void Init();

    /// Asks Hyprland (IPC socket) for the workspaces and monitors. Call before GetStatus. Not thread safe.
    void PollStatus(const std::string& monitor, uint32_t numWorkspaces);

    /// Status of workspace `workspaceId` (1-based) as of the last PollStatus.
    System::WorkspaceStatus GetStatus(uint32_t workspaceId);

    /// Highest workspace ID that has a window.
    uint32_t GetMaxUsedWorkspace();

    // Hyprland special (scratchpad) workspaces. 0/Dead when unsupported.
    size_t GetNumSpecialWorkspaces();
    System::WorkspaceStatus GetSpecialWorkspaceStatus(uint32_t index);
    std::string GetSpecialWorkspaceName(uint32_t index);

    /// Nothing to release (the IPC socket is opened per request)
    void Shutdown();

    /**
     * Runs `hyprctl dispatch <newSyntax>` and falls back to `hyprctl dispatch <legacySyntax>` if that fails.
     * Hyprland >= 0.55 interprets the dispatch payload as a Lua call (`hl.dsp...`), older versions
     * use the legacy "<dispatcher> <args>" form. The arguments are passed without a shell.
     */
    bool Dispatch(const std::string& newSyntax, const std::string& legacySyntax);

    /// Switches to workspace `workspace` (1-based ID).
    void Goto(uint32_t workspace);

    /// Switches to the next (`direction` '+') or previous ('-') workspace. See WorkspaceScrollOnMonitor.
    void GotoNext(char direction);

    /// Shows/hides the special workspace (scratchpad) with the given index (see GetSpecialWorkspaceName).
    void ToggleSpecialWorkspace(uint32_t index);
}
