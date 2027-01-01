param(
    [string]$OutputDirectory = (Join-Path $PSScriptRoot "dist")
)

$ErrorActionPreference = "Stop"
$emcc = Get-Command emcc -ErrorAction SilentlyContinue
if (-not $emcc) {
    throw "Emscripten emcc was not found. Activate emsdk, then rerun this script."
}

New-Item -ItemType Directory -Force $OutputDirectory | Out-Null

$root = Split-Path $PSScriptRoot -Parent
$sources = @(
    "$PSScriptRoot\src\simulator.cpp",
    "$root\src\display\driver\framebuffer.cpp",
    "$root\src\display\renderer\renderer.cpp",
    "$root\src\display\renderer\text_renderer.cpp",
    "$root\src\display\renderer\graphics_renderer.cpp",
    "$root\src\display\ui\theme\fonts.cpp",
    "$root\src\display\ui\ui.cpp",
    "$root\src\display\ui\components\footer.cpp",
    "$root\src\display\ui\components\header.cpp",
    "$root\src\display\ui\components\icons.cpp",
    "$root\src\display\ui\components\progress_bar.cpp",
    "$root\src\display\ui\components\status.cpp",
    "$root\src\display\ui\components\text.cpp",
    "$root\src\display\ui\layouts\standard.cpp",
    "$root\src\display\ui\layouts\metric.cpp",
    "$root\src\display\ui\layouts\notification.cpp",
    "$root\src\modes\mode.cpp",
    "$root\src\modes\clock\clock_mode.cpp",
    "$root\src\modes\weather\weather_mode.cpp",
    "$root\src\modes\rocket_tracker\rocket_tracker_mode.cpp",
    "$root\src\modes\timer\timer_mode.cpp",
    "$root\src\modes\notifications\notifications_mode.cpp"
)

$exports = @(
    "_sim_init", "_sim_tick", "_sim_framebuffer", "_sim_framebuffer_size",
    "_sim_width", "_sim_height", "_sim_select", "_sim_active_mode",
    "_sim_active_name", "_sim_input", "_sim_set_clock", "_sim_set_weather",
    "_sim_set_rocket", "_sim_set_timer_duration", "_sim_push_notification",
    "_sim_notification_count", "_sim_framebuffer_hash", "_malloc", "_free"
) -join "','"

& $emcc @sources -std=c++17 -O2 "-I$root\src" `
    "-sEXPORTED_FUNCTIONS=['$exports']" `
    "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','HEAPU8','UTF8ToString']" `
    -sMODULARIZE=1 -sEXPORT_ES6=0 -sALLOW_MEMORY_GROWTH=1 `
    -sEXPORT_NAME=displaySimulatorModule `
    -o "$OutputDirectory\display_simulator.js"

Copy-Item "$PSScriptRoot\index.html" "$OutputDirectory\index.html" -Force
