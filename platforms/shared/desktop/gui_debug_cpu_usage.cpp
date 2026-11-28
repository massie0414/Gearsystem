/*
 * Gearsystem - Sega Master System / Game Gear Emulator
 * Copyright (C) 2013 Ignacio Sanchez
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

#include "gui_debug_cpu_usage.h"

#include "imgui.h"
#include "implot.h"
#include "config.h"
#include "emu.h"

static const int CPU_USAGE_HISTORY_SIZE = 600;
static const double CPU_USAGE_SAMPLE_SECONDS = 0.1;
static const double CPU_USAGE_HISTORY_SECONDS = 60.0;

static double sample_times[CPU_USAGE_HISTORY_SIZE];
static double sample_usage[CPU_USAGE_HISTORY_SIZE];
static int sample_count = 0;
static int sample_offset = 0;
static double elapsed_seconds = 0.0;
static double current_usage = 0.0;
static bool graph_paused = false;
static bool counters_valid = false;
static Processor::CpuUsageCounters previous_counters = {};

void gui_debug_cpu_usage_reset(void)
{
    sample_count = 0;
    sample_offset = 0;
    elapsed_seconds = 0.0;
    current_usage = 0.0;
    counters_valid = false;
}

void gui_debug_cpu_usage_update(void)
{
    if (!config_debug.debug || !config_debug.show_cpu_usage || emu_is_empty())
    {
        gui_debug_cpu_usage_reset();
        graph_paused = false;
        return;
    }

    GearsystemCore* core = emu_get_core();
    Processor::CpuUsageCounters counters = core->GetProcessor()->GetCpuUsageCounters();

    if (!counters_valid || counters.generation != previous_counters.generation)
    {
        gui_debug_cpu_usage_reset();
        previous_counters = counters;
        counters_valid = true;
        return;
    }

    if (graph_paused)
    {
        previous_counters = counters;
        return;
    }

    Cartridge* cartridge = core->GetCartridge();
    double clock_rate = cartridge->IsPAL()
        ? (cartridge->IsSG1000() ? GS_MASTER_CLOCK_PAL_SG1000 : GS_MASTER_CLOCK_PAL)
        : GS_MASTER_CLOCK_NTSC;
    u64 total_cycles = counters.total_cycles - previous_counters.total_cycles;
    double seconds = (double)total_cycles / clock_rate;

    // Use emulated time: pausing must not append zeroes or dilute the usage.
    if (seconds < CPU_USAGE_SAMPLE_SECONDS)
        return;

    u64 halt_cycles = counters.halt_cycles - previous_counters.halt_cycles;
    current_usage = 100.0 * (double)(total_cycles - halt_cycles) / (double)total_cycles;
    elapsed_seconds += seconds;
    sample_times[sample_offset] = elapsed_seconds;
    sample_usage[sample_offset] = current_usage;
    sample_offset = (sample_offset + 1) % CPU_USAGE_HISTORY_SIZE;
    if (sample_count < CPU_USAGE_HISTORY_SIZE)
        sample_count++;
    previous_counters = counters;
}

void gui_debug_window_cpu_usage(void)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::SetNextWindowPos(ImVec2(80, 160), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(640, 350), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(420, 260), ImVec2(FLT_MAX, FLT_MAX));

    if (ImGui::Begin("CPU Usage", &config_debug.show_cpu_usage))
    {
        if (ImGui::Button(graph_paused ? "Resume Graph" : "Pause Graph"))
        {
            graph_paused = !graph_paused;
            previous_counters = emu_get_core()->GetProcessor()->GetCpuUsageCounters();
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
            gui_debug_cpu_usage_reset();

        ImGui::SameLine();
        if (sample_count > 0)
            ImGui::Text("Z80: %.1f%%   HALT: %.1f%%", current_usage, 100.0 - current_usage);
        else
            ImGui::TextDisabled("Waiting for emulation...");

        ImGui::TextWrapped("Usage = cycles outside HALT / total cycles. Busy-wait loops count as active.");

        double time_max = elapsed_seconds > CPU_USAGE_HISTORY_SECONDS ? elapsed_seconds : CPU_USAGE_HISTORY_SECONDS;
        if (ImPlot::BeginPlot("##cpu_usage", ImVec2(-1, -1), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus))
        {
            ImPlot::SetupAxes("Emulated time (s)", "CPU usage", ImPlotAxisFlags_Lock, ImPlotAxisFlags_Lock);
            ImPlot::SetupAxesLimits(time_max - CPU_USAGE_HISTORY_SECONDS, time_max, 0.0, 100.0, ImPlotCond_Always);
            ImPlot::SetupAxisFormat(ImAxis_Y1, "%.0f%%");

            if (sample_count > 0)
            {
                ImPlotSpec spec;
                spec.LineColor = ImGui::GetStyleColorVec4(ImGuiCol_PlotLines);
                spec.LineWeight = 2.0f;
                spec.Offset = sample_count == CPU_USAGE_HISTORY_SIZE ? sample_offset : 0;
                ImPlot::PlotLine("Z80 usage", sample_times, sample_usage, sample_count, spec);
            }
            ImPlot::EndPlot();
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
}
