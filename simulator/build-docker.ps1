param(
    [string]$OutputDirectory = (Join-Path $PSScriptRoot "dist")
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$outputName = Split-Path $OutputDirectory -Leaf
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null

$sources = @(
    "simulator/src/simulator.cpp",
    "src/display/driver/framebuffer.cpp",
    "src/display/renderer/renderer.cpp",
    "src/display/renderer/text_renderer.cpp",
    "src/display/renderer/graphics_renderer.cpp",
    "src/display/ui/theme/fonts.cpp",
    "src/display/ui/ui.cpp",
    "src/display/ui/components/footer.cpp",
    "src/display/ui/components/header.cpp",
    "src/display/ui/components/icons.cpp",
    "src/display/ui/components/progress_bar.cpp",
    "src/display/ui/components/status.cpp",
    "src/display/ui/components/text.cpp",
    "src/display/ui/layouts/standard.cpp",
    "src/display/ui/layouts/metric.cpp",
    "src/display/ui/layouts/notification.cpp",
    "src/modes/mode.cpp",
    "src/modes/clock/clock_mode.cpp",
    "src/modes/weather/weather_mode.cpp",
    "src/modes/rocket_tracker/rocket_tracker_mode.cpp",
    "src/modes/timer/timer_mode.cpp",
    "src/modes/notifications/notifications_mode.cpp"
) -join " "

$exports = @(
    "_sim_init", "_sim_tick", "_sim_framebuffer", "_sim_framebuffer_size",
    "_sim_framebuffer_hash", "_sim_width", "_sim_height", "_sim_select",
    "_sim_active_mode", "_sim_active_name", "_sim_input", "_sim_set_clock",
    "_sim_set_weather", "_sim_set_rocket", "_sim_set_timer_duration",
    "_sim_push_notification", "_sim_notification_count", "_malloc", "_free"
) -join "','"

$command = @(
    "emcc $sources -std=c++17 -O2 -I/src/src",
    "-sEXPORTED_FUNCTIONS=`"['$exports']`"",
    "-sEXPORTED_RUNTIME_METHODS=`"['ccall','cwrap','HEAPU8','UTF8ToString']`"",
    "-sMODULARIZE=1 -sEXPORT_ES6=0 -sEXPORT_NAME=displaySimulatorModule",
    "-sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web,node",
    "-o /src/simulator/$outputName/display_simulator.js"
) -join " "

docker run --rm -v "${root}:/src" -w /src emscripten/emsdk:3.1.74 `
    bash -lc $command
Copy-Item "$PSScriptRoot\index.html" "$OutputDirectory\index.html" -Force
