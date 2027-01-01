# Display and Mode Architecture

## 1. Purpose

This document defines a modular display architecture for an ESP32-C3
firmware project using a small monochrome OLED display (initially 128×64
pixels, typically 1.3 inches).

The architecture separates:

-   **Hardware access** --- communication with the physical OLED.
-   **Pixel storage** --- the framebuffer representing the complete
    screen.
-   **Rendering** --- drawing primitives, text and graphics into the
    framebuffer.
-   **UI framework** --- reusable components, layouts and shared visual
    rules.
-   **Display modes** --- application-specific screens such as Rocket
    Tracker, Clock and Weather.
-   **Assets** --- fonts and bitmap icons shared by the UI and modes.

The central rule is:

> Modes describe the information to display. They must not implement
> low-level drawing or communicate directly with the OLED hardware.

This keeps every mode visually consistent and allows the display
controller, rendering implementation or UI theme to change without
rewriting application modes.

------------------------------------------------------------------------

## 2. Architectural overview

``` text
Application / Mode Manager
          |
          v
   Display Mode
          |
          v
     UI Framework
   - Components
   - Layouts
   - Theme / design tokens
          |
          v
       Renderer
   - General primitives
   - Text rendering
   - Graphics / bitmaps
          |
          v
      Framebuffer
       128 × 64
       1,024 bytes
          |
          v
      OLED Driver
       I2C / SPI
          |
          v
   Physical OLED module
```

### Layer responsibilities

  Layer         Main responsibility                                     Hardware-dependent?
  ------------- ----------------------------------------------------- ---------------------
  Mode          Select and present application information                               No
  UI            Compose screens using shared components and layouts                      No
  Renderer      Convert drawing operations into pixels                                   No
  Framebuffer   Store the screen's pixel data                                            No
  OLED driver   Transfer pixel data to the display controller                           Yes
  Assets        Provide fonts and bitmap resources                                       No

### Dependency direction

Dependencies should point downwards:

``` text
modes -> ui -> renderer -> framebuffer
                         |
                         v
                    graphics/text

framebuffer -> oled_driver (flush boundary)
```

The OLED driver must not depend on modes, UI components or application
data. The renderer must not depend on the OLED driver.

A practical implementation can use dependency injection or constructor
references so each layer receives the lower-level object it needs.

------------------------------------------------------------------------

## 3. Display constraints and design assumptions

Initial hardware target:

  Property           Initial target
  ------------------ ----------------------------------------
  Resolution         128 × 64 pixels
  Display type       Monochrome OLED
  Pixel format       1 bit per pixel
  Framebuffer size   1,024 bytes
  Interface          Usually I2C; confirm module/controller
  Physical size      Approximately 1.3 inches
  Orientation        Configurable, initially landscape
  Color model        Pixel on / pixel off

Framebuffer size:

\[ 128 `\times 64`{=tex} `\div 8`{=tex} = 1024 `\text{ bytes}`{=tex} \]

The exact controller and module must be confirmed. A 1.3-inch 128×64
module is often based on SH1106, but modules vary. The driver should
encapsulate controller-specific initialization, addressing and transfer
behavior.

### UI constraints

The UI framework should enforce:

-   Screen bounds: coordinates outside 0--127 or 0--63 are clipped or
    rejected safely.
-   Monochrome output: components use foreground/background or on/off
    pixels, not arbitrary colors.
-   Standard margins and spacing.
-   A small, approved set of fonts and sizes.
-   Predictable text overflow behavior.
-   Shared header, footer and content-area rules.
-   Bounded redraw and animation rates.
-   No dynamic memory allocation in frequently executed drawing paths
    unless there is a clear reason.

------------------------------------------------------------------------

# 4. Directory structure

``` text
src/
├── display/
│   ├── driver/
│   │   ├── oled_driver.cpp
│   │   └── framebuffer.cpp
│   │
│   ├── renderer/
│   │   ├── renderer.cpp
│   │   ├── text_renderer.cpp
│   │   └── graphics_renderer.cpp
│   │
│   ├── ui/
│   │   ├── ui.cpp
│   │   ├── components/
│   │   │   ├── text.cpp
│   │   │   ├── header.cpp
│   │   │   ├── footer.cpp
│   │   │   ├── progress_bar.cpp
│   │   │   ├── status.cpp
│   │   │   └── icons.cpp
│   │   │
│   │   ├── layouts/
│   │   │   ├── standard.cpp
│   │   │   ├── metric.cpp
│   │   │   └── notification.cpp
│   │   │
│   │   └── theme/
│   │       ├── theme.h
│   │       ├── fonts.h
│   │       └── dimensions.h
│   │
│   └── assets/
│       ├── fonts/
│       └── icons/
│
├── modes/
│   ├── rocket_tracker/
│   ├── clock/
│   ├── weather/
│   ├── timer/
│   └── notifications/
```

Header files (`.h` or `.hpp`) should accompany implementation files
where appropriate. They are omitted from the tree above for readability.

------------------------------------------------------------------------

# 5. `display/driver/` --- Hardware and pixel storage

This directory contains the lowest-level display implementation.

It has two distinct responsibilities:

1.  Store the logical screen image in memory.
2.  Transfer that image to the physical OLED.

## 5.1 `framebuffer.cpp`

### Responsibility

Owns the in-memory representation of the screen.

The framebuffer is a monochrome pixel array. Each bit represents one
pixel. It should not know which OLED controller is connected or how
bytes are transmitted.

### Expected interface

``` cpp
class Framebuffer {
public:
    static constexpr int WIDTH = 128;
    static constexpr int HEIGHT = 64;
    static constexpr size_t SIZE = WIDTH * HEIGHT / 8;

    void clear(bool pixelOn = false);
    void setPixel(int x, int y, bool pixelOn);
    bool getPixel(int x, int y) const;

    const uint8_t* data() const;
    uint8_t* data();

    void clearRegion(int x, int y, int width, int height);

private:
    uint8_t buffer[SIZE];
};
```

### Responsibilities

-   Allocate and own the pixel buffer.
-   Clear the full screen.
-   Set and read individual pixels.
-   Provide access to the underlying buffer for rendering and flushing.
-   Apply consistent coordinate-to-byte/bit mapping.
-   Reject or safely clip out-of-range coordinates.
-   Optionally clear rectangular regions.

### Important implementation details

-   Choose and document one pixel packing convention.
-   Confirm whether the selected controller expects page-oriented data
    and whether the driver needs to reorder or offset data.
-   Keep controller-specific layout conversion out of the general
    framebuffer if possible.
-   Avoid allocating a second full framebuffer unless double buffering
    is actually needed.

### Must not

-   Initialize I2C.
-   Send commands to the OLED.
-   Know about fonts, text or UI components.
-   Know which mode is currently active.

## 5.2 `oled_driver.cpp`

### Responsibility

Communicates with the physical OLED controller.

The driver takes a framebuffer (or byte buffer) and transfers it to the
display. It encapsulates hardware-specific behavior.

### Expected interface

``` cpp
class OLEDDriver {
public:
    bool begin();

    void displayOn();
    void displayOff();
    void setContrast(uint8_t value);

    bool flush(const uint8_t* buffer, size_t size);
};
```

The exact interface may also accept a `Framebuffer` reference instead of
a raw pointer.

### Responsibilities

-   Initialize the selected display controller.
-   Configure the I2C or SPI bus, or use a shared bus abstraction
    supplied by the system.
-   Send controller initialization commands.
-   Transfer framebuffer data.
-   Handle controller-specific page addressing, column offsets and
    transfer chunk sizes.
-   Control display on/off and contrast where supported.
-   Report initialization and transfer failures.

### Must not

-   Draw text or shapes.
-   Calculate UI layouts.
-   Know about modes or application data.
-   Implement font or icon handling.

### Controller abstraction

If the project later supports multiple OLED controllers, keep the public
driver interface stable and isolate controller-specific implementations
behind it, for example:

``` text
driver/
├── oled_driver.h
├── oled_driver.cpp
└── controllers/
    ├── sh1106.cpp
    └── ssd1306.cpp
```

Do not add multiple controller implementations until the hardware
requirement exists.

------------------------------------------------------------------------

# 6. `display/renderer/` --- Drawing engine

The renderer converts drawing requests into framebuffer changes. It is
hardware-independent.

It should expose simple primitives that higher layers can reuse.

## 6.1 `renderer.cpp`

### Responsibility

Provides general-purpose drawing operations.

### Expected interface

``` cpp
class Renderer {
public:
    explicit Renderer(Framebuffer& framebuffer);

    void clear();

    void pixel(int x, int y, bool on = true);
    void line(int x1, int y1, int x2, int y2);

    void rectangle(int x, int y, int width, int height);
    void filledRectangle(int x, int y, int width, int height);

    void circle(int x, int y, int radius);
    void filledCircle(int x, int y, int radius);

    void horizontalLine(int x, int y, int width);
    void verticalLine(int x, int y, int height);
};
```

### Responsibilities

-   Implement drawing algorithms.
-   Draw pixels, lines, rectangles and circles.
-   Apply clipping against the framebuffer dimensions.
-   Provide consistent primitive behavior.
-   Support pixel-on and pixel-off drawing.
-   Avoid hardware communication.

### Design considerations

Drawing functions should be deterministic and should not call `flush()`.
A screen should normally be composed completely before being transferred
to the OLED.

## 6.2 `text_renderer.cpp`

### Responsibility

Renders text using the project's registered fonts.

Text rendering is separate from general geometry because text requires
font metrics, glyph lookup and alignment calculations.

### Expected interface

``` cpp
enum class TextAlign {
    Left,
    Center,
    Right
};

class TextRenderer {
public:
    explicit TextRenderer(Renderer& renderer);

    void draw(
        int x,
        int y,
        const char* text,
        FontId font,
        TextAlign align = TextAlign::Left
    );

    int measureWidth(const char* text, FontId font) const;
    int fontHeight(FontId font) const;
};
```

### Responsibilities

-   Look up glyph data in the selected font.
-   Render glyphs into the framebuffer through the renderer.
-   Calculate text width and font height.
-   Support left, centered and right-aligned text.
-   Provide predictable handling of unsupported characters.
-   Support truncation or wrapping through an explicit policy.
-   Avoid writing outside the framebuffer.

### Coordinate convention

Choose one convention and use it everywhere:

-   Baseline coordinates, where `y` represents the text baseline; or
-   Top-left coordinates, where `y` represents the top of the glyph
    area.

Top-left coordinates are often easier for fixed screen layouts. Document
the choice in the API.

### Text overflow

Text components should not silently draw beyond their assigned area.
Provide explicit options such as:

-   Clip.
-   Truncate.
-   Wrap.
-   Reject or report that the text does not fit.

For a small OLED, truncation is often preferable for labels and wrapping
is useful for notifications.

## 6.3 `graphics_renderer.cpp`

### Responsibility

Handles graphics that are more specialized than basic geometric
primitives.

Examples include:

-   Monochrome bitmaps.
-   Icons and sprites.
-   Animation frames.
-   Inverted bitmap drawing.
-   Optional simple dithering.

### Expected interface

``` cpp
class GraphicsRenderer {
public:
    explicit GraphicsRenderer(Renderer& renderer);

    void drawBitmap(
        int x,
        int y,
        const uint8_t* bitmap,
        int width,
        int height
    );
};
```

The bitmap format must be documented, including bit order, row/page
layout and whether the bitmap is stored row-major or in another packed
format.

### Responsibilities

-   Render bitmap assets.
-   Draw sprite frames.
-   Clip images to the screen.
-   Support simple transformations only if needed.
-   Keep bitmap format conversion out of individual modes.

### Scope for the first release

Start with static monochrome bitmaps and a small set of icons. Add
sprite animation only when a mode needs it.

------------------------------------------------------------------------

# 7. `display/ui/` --- Shared UI framework

The UI framework is the public drawing API used by modes.

It combines the renderer, theme, components and layouts. It is
responsible for consistent screen composition.

Modes should normally call UI methods rather than calling renderer
primitives directly.

## 7.1 `ui.cpp`

### Responsibility

Acts as the facade for the UI subsystem. It provides a convenient API
and coordinates shared components and layouts.

### Example interface

``` cpp
class UI {
public:
    UI(
        Renderer& renderer,
        TextRenderer& text,
        GraphicsRenderer& graphics
    );

    void beginFrame();
    void endFrame();

    void header(const char* title);
    void footer(const char* left, const char* right);

    void text(
        int x,
        int y,
        const char* value,
        FontId font
    );

    void centeredText(
        int y,
        const char* value,
        FontId font
    );

    void progressBar(
        int x,
        int y,
        int width,
        int height,
        uint8_t percentage
    );

    void statusIndicator(Status status);
};
```

This is an illustrative API, not a requirement to put every component
implementation inside `ui.cpp`. Component implementations should remain
in their own files.

### Responsibilities

-   Expose the stable API available to modes.
-   Coordinate component and layout calls.
-   Provide frame-level operations such as begin/clear and finish.
-   Apply the global theme.
-   Prevent modes from needing direct access to hardware.
-   Keep component behavior consistent.

### Frame lifecycle

A typical rendering cycle:

``` cpp
ui.beginFrame();

ui.header("CLOCK");
ui.centeredText(30, "12:45", FontId::Large);
ui.footer("FRI 01 JAN", "WIFI");

ui.endFrame();
```

`endFrame()` should complete composition. The application or display
manager should decide when to flush the framebuffer to the OLED. Keeping
presentation separate allows the same rendering code to target a browser
simulator.

## 7.2 `ui/components/` --- Reusable visual elements

Components are small, reusable drawing functions. They should use the
renderer and theme rather than defining their own fonts, margins or
styling.

### `text.cpp`

Reusable text component.

Responsibilities:

-   Draw text using approved fonts.
-   Support alignment.
-   Support bounded text areas.
-   Apply overflow policies.
-   Use theme-defined typography.

Example:

``` cpp
ui.text(x, y, "MISSION READY", FontId::Small);
```

### `header.cpp`

Draws the standard screen header.

Typical contents:

-   Mode or screen title.
-   Optional right-side status indicator.
-   Standard separator line.

Example:

``` text
CLOCK                         WIFI
--------------------------------
```

The header height and title font come from the theme.

### `footer.cpp`

Draws the standard footer.

Typical contents:

-   Date, time or contextual information.
-   Connection state or small status text.
-   Optional navigation hint.

The footer should respect the global footer height and safe area.

### `progress_bar.cpp`

Reusable progress indicator.

Potential uses:

-   Timer completion.
-   Launch countdown progress.
-   Battery level.
-   Download or synchronization progress.

Example:

``` cpp
ui.progressBar(4, 55, 120, 4, 75);
```

The component should clamp percentages to 0--100 and use theme-defined
thickness and style.

### `status.cpp`

Displays standardized system or application statuses.

Examples:

-   Connected / disconnected.
-   Go / Hold / Scrub.
-   Online / offline.
-   Running / paused.
-   Success / warning / error.

Since the display is monochrome, statuses should not depend on color.
Use combinations of text, icons, borders or simple symbols.

### `icons.cpp`

Provides access to standardized icons.

Examples:

-   Wi-Fi.
-   Battery.
-   Rocket.
-   Weather conditions.
-   Play / pause.
-   Warning.
-   Connection state.

Icons should be stored as shared assets and rendered through
`GraphicsRenderer`. The component maps semantic identifiers such as
`IconId::Wifi` to the corresponding bitmap.

------------------------------------------------------------------------

# 8. `display/ui/layouts/` --- Screen templates

Layouts define the arrangement of components. They are not application
modes and should not fetch data.

They provide a consistent starting point for common screen types.

## 8.1 `standard.cpp`

General-purpose screen layout.

Suggested structure:

``` text
+------------------------------+
| MODE TITLE             WIFI  |  Header
|------------------------------|
|                              |
|          CONTENT             |
|                              |
|                              |
|------------------------------|
| LEFT INFO           RIGHT    |  Footer
+------------------------------+
```

Suitable for:

-   Clock.
-   Weather.
-   System monitor.
-   Simple information screens.

Responsibilities:

-   Draw the standard header and footer.
-   Define the content area.
-   Apply standard margins and separators.

## 8.2 `metric.cpp`

Designed around one prominent value and supporting information.

Example:

``` text
+------------------------------+
| TIMER                        |
|------------------------------|
|                              |
|            24:38             |
|                              |
|       [==========---]        |
|------------------------------|
| FOCUS             SESSION 1  |
+------------------------------+
```

Suitable for:

-   Countdown.
-   Stopwatch.
-   Temperature.
-   Battery percentage.
-   Numeric measurements.

Responsibilities:

-   Position the primary value.
-   Define secondary-information areas.
-   Provide a consistent place for progress indicators.

## 8.3 `notification.cpp`

Designed for short messages and alerts.

Example:

``` text
+------------------------------+
| NOTIFICATION                 |
|------------------------------|
|                              |
| SERVER ALERT                 |
| Backend connection lost.     |
|                              |
|------------------------------|
| 12:45:32                     |
+------------------------------+
```

Suitable for:

-   MQTT messages.
-   Server alerts.
-   System warnings.
-   Short custom notifications.

Responsibilities:

-   Allocate a readable message area.
-   Handle wrapping and truncation.
-   Optionally display a timestamp and severity indicator.

Layouts should expose content areas or composition helpers. They should
not own notification data, weather data or rocket telemetry.

------------------------------------------------------------------------

# 9. `display/ui/theme/` --- Design system and constraints

The theme is the single source of truth for visual dimensions and
styles.

A mode or component should not invent its own arbitrary font sizes,
spacing or standard margins.

## 9.1 `theme.h`

Defines the shared visual theme and groups related design tokens.

Example:

``` cpp
struct DisplayTheme {
    uint8_t marginX;
    uint8_t marginY;
    uint8_t headerHeight;
    uint8_t footerHeight;

    uint8_t spacingXS;
    uint8_t spacingSM;
    uint8_t spacingMD;

    uint8_t borderThickness;
    uint8_t progressBarHeight;
};
```

The initial theme can be a compile-time constant. Runtime theme
switching is unnecessary for the first release.

## 9.2 `fonts.h`

Defines the fonts available to the UI.

Example:

``` cpp
enum class FontId {
    Small,
    Medium,
    Large
};
```

The enum identifies fonts; the actual glyph data belongs in
`assets/fonts/`.

The font registry should provide:

-   Font bitmap data.
-   Glyph dimensions.
-   Character range.
-   Spacing and line-height metrics.
-   Any font-specific metadata needed by `TextRenderer`.

Use a small, deliberately selected font set. A large number of font
variants consumes flash and increases layout complexity.

## 9.3 `dimensions.h`

Defines display and layout dimensions.

Example:

``` cpp
namespace DisplayDimensions {
    constexpr int WIDTH = 128;
    constexpr int HEIGHT = 64;

    constexpr int MARGIN_X = 4;
    constexpr int MARGIN_Y = 3;

    constexpr int HEADER_HEIGHT = 12;
    constexpr int FOOTER_HEIGHT = 9;

    constexpr int CONTENT_TOP = 15;
    constexpr int CONTENT_BOTTOM = 53;
}
```

These are initial design values. Validate them against the actual font
metrics and physical display before treating them as final.

The dimensions file should be the source of truth for:

-   Screen width and height.
-   Safe margins.
-   Header and footer regions.
-   Standard content boundaries.
-   Common spacing values.

------------------------------------------------------------------------

# 10. `display/assets/` --- Shared visual resources

Assets are data, not rendering logic.

## 10.1 `assets/fonts/`

Contains bitmap font definitions.

Examples:

``` text
fonts/
├── small_5x7.h
├── medium_7x10.h
└── large_11x18.h
```

These names are illustrative. Select actual fonts based on readability,
available glyphs and flash usage.

Font data should be stored in flash/constant memory where supported by
the ESP32 toolchain. Avoid copying font tables into RAM.

## 10.2 `assets/icons/`

Contains monochrome bitmap icons.

Examples:

``` text
icons/
├── wifi.h
├── battery.h
├── rocket.h
├── weather_sun.h
├── weather_cloud.h
├── warning.h
├── play.h
└── pause.h
```

Keep icon dimensions standardized where practical, for example 8×8 or
16×16 pixels.

Icons should have a documented bitmap format and be accessed through
semantic IDs rather than hard-coded bitmap pointers scattered through
modes.

------------------------------------------------------------------------

# 11. `modes/` --- Application-specific screens

Each mode owns its application-specific state and decides what
information should be displayed.

A mode must use the shared UI framework. It must not:

-   Access the OLED driver.
-   Write directly to the framebuffer.
-   Implement its own font rendering.
-   Define independent global margins or typography.
-   Initialize its own display hardware.
-   Flush the OLED independently.

A mode may receive data from application services, such as the rocket
backend, weather API, NTP service or MQTT event handler.

## 11.1 Common mode interface

A simple common interface:

``` cpp
class IDisplayMode {
public:
    virtual ~IDisplayMode() = default;

    virtual void onEnter() = 0;
    virtual void onExit() = 0;

    virtual void update() = 0;
    virtual void render(UI& ui) = 0;

    virtual void handleInput(InputEvent event) = 0;
};
```

### Method responsibilities

  -----------------------------------------------------------------------
  Method                              Responsibility
  ----------------------------------- -----------------------------------
  `onEnter()`                         Initialize mode-specific state when
                                      selected

  `onExit()`                          Release or reset mode-specific
                                      resources

  `update()`                          Update state using
                                      already-available data and elapsed
                                      time

  `render()`                          Compose the current screen using
                                      shared UI components

  `handleInput()`                     Respond to encoder, button or other
                                      user input
  -----------------------------------------------------------------------

Do not perform blocking network requests inside `render()`. Rendering
should be quick and deterministic. Network services should update cached
data asynchronously or through scheduled tasks, and modes should render
the latest available state.

## 11.2 `modes/rocket_tracker/`

Displays launch information.

Possible responsibilities:

-   Maintain the current mission display state.
-   Show mission and vehicle labels.
-   Display the countdown.
-   Display Go / Hold / Scrub status.
-   Show a simple launch animation or trajectory graphic.
-   Respond to launch and status events supplied by the application
    layer.

It should consume launch data from shared services rather than implement
HTTP or MQTT transport itself.

## 11.3 `modes/clock/`

Displays local time and date.

Possible responsibilities:

-   Format time and date.
-   Display 12-hour or 24-hour time according to configuration.
-   Show optional seconds.
-   Handle unavailable or unsynchronized time.
-   Refresh the displayed time at an appropriate interval.

Time synchronization belongs to a shared system service, not the clock
mode.

## 11.4 `modes/weather/`

Displays a compact weather summary.

Possible responsibilities:

-   Display current temperature.
-   Display a weather-condition icon.
-   Display high/low temperature or another secondary metric.
-   Indicate stale or unavailable weather data.

Weather retrieval and API credentials belong to shared
integration/configuration services, not the display mode.

## 11.5 `modes/timer/`

Provides a local countdown or stopwatch.

Possible responsibilities:

-   Maintain timer state.
-   Start, pause and reset.
-   Display remaining or elapsed time.
-   Display a progress bar.
-   Generate a timer-finished event.

Use a monotonic clock for measuring elapsed time. Do not rely on
wall-clock time for timer accuracy.

## 11.6 `modes/notifications/`

Displays short messages received from the application.

Possible responsibilities:

-   Display message text and timestamp.
-   Display a severity or source label.
-   Handle message expiration.
-   Support scrolling or multiple message pages if needed.

The MQTT client should receive and validate messages outside the mode.
The mode should consume a notification queue or notification service.

------------------------------------------------------------------------

# 12. Rendering lifecycle

A typical screen update should follow this sequence:

1.  The application scheduler decides that a mode needs updating.
2.  Shared services update cached application data independently.
3.  The active mode updates its local presentation state.
4.  The display manager starts a new frame.
5.  The mode calls the UI framework to compose its screen.
6.  UI components call the renderers.
7.  Renderers modify the framebuffer.
8.  The display manager decides whether a flush is necessary.
9.  The OLED driver transfers the framebuffer to the display.

Illustrative pseudocode:

``` cpp
void DisplayManager::renderActiveMode() {
    framebuffer.clear();

    ui.beginFrame();

    activeMode->render(ui);

    ui.endFrame();

    if (framebufferChanged()) {
        oledDriver.flush(
            framebuffer.data(),
            Framebuffer::SIZE
        );
    }
}
```

`framebufferChanged()` is illustrative: it could be implemented using a
dirty flag, a comparison with the previous frame, or an explicit
invalidation mechanism. Do not compare the entire framebuffer every
frame unless the cost is justified.

### Refresh strategy

Avoid continuously redrawing the entire display at an unnecessarily high
rate.

Suggested starting points:

  Screen content          Refresh approach
  ----------------------- ----------------------------------------------
  Clock without seconds   Once per minute
  Clock with seconds      Once per second
  Weather                 When new data arrives, or on a slow interval
  Countdown               Once per second
  Timer                   Once per second
  Static notification     On message change
  Animation               Only while animation is active

The actual rate should be measured against OLED bus speed, power
consumption and perceived responsiveness.

------------------------------------------------------------------------

# 13. Example: Clock mode using the shared UI

The mode should contain presentation logic, not drawing implementation.

``` cpp
void ClockMode::render(UI& ui) {
    ui.header("CLOCK");

    ui.centeredText(
        29,
        formattedTime_.c_str(),
        FontId::Large
    );

    ui.footer(
        formattedDate_.c_str(),
        wifiConnected_ ? "WIFI" : "OFFLINE"
    );
}
```

The clock mode does not calculate glyph widths, draw pixels, define
header separators or communicate with the OLED.

The shared UI framework handles those details.

------------------------------------------------------------------------

# 14. Browser simulator and testability

A useful future extension is a browser-based display simulator.

The renderer and framebuffer should be independent of the OLED driver.
This allows the same rendering code to target:

-   The physical OLED on the ESP32.
-   A host-side test program.
-   A browser preview, potentially through WebAssembly.

The simulator can display the exact 128×64 monochrome framebuffer and
optionally scale it with nearest-neighbor interpolation to resemble
physical OLED pixels.

### Benefits

-   Test layouts without flashing the ESP32.
-   Check clipping and text overflow.
-   Preview all modes.
-   Compare screen output after UI changes.
-   Test animations and component behavior.
-   Catch regressions in automated tests.

Do not create a separate browser-only implementation of the UI if the
objective is pixel-identical output. Reuse the same rendering code where
practical.

------------------------------------------------------------------------

# 15. Memory and performance considerations

For the initial 128×64 display:

  Resource                        Approximate size
  ----------------------------- ------------------
  One monochrome framebuffer           1,024 bytes
  Two monochrome framebuffers          2,048 bytes
  8×8 monochrome bitmap                    8 bytes
  16×16 monochrome bitmap                 32 bytes
  32×32 monochrome bitmap                128 bytes

Actual font and icon storage depends on the glyph set and bitmap
encoding.

Recommendations for ESP32-C3:

-   Keep static assets in flash/constant memory.
-   Avoid heap allocation during rendering.
-   Prefer fixed-size buffers for text and notifications.
-   Avoid expensive full-screen animations.
-   Flush only when the screen changes.
-   Measure I2C transfer time and rendering time.
-   Keep display operations out of time-critical network callbacks.
-   Ensure the UI layer does not block MQTT or other communication
    tasks.

------------------------------------------------------------------------

# 16. Design rules and architectural boundaries

These rules should be treated as project conventions.

### Rule 1 --- Modes never access hardware

No mode may call `Wire`, an OLED library or `OLEDDriver`.

### Rule 2 --- Modes never manipulate the framebuffer

All screen composition goes through UI components and layouts.

### Rule 3 --- Theme values are centralized

Fonts, spacing, margins, header/footer dimensions and common component
sizes come from the theme.

### Rule 4 --- Renderer is hardware-independent

It draws into a framebuffer and does not communicate with the OLED.

### Rule 5 --- Driver is UI-independent

It transfers bytes to the physical display and does not know what those
bytes represent.

### Rule 6 --- Network operations are outside rendering

Modes consume cached data. Rendering must not wait for HTTP, MQTT or
other network operations.

### Rule 7 --- Screen composition is bounded

Components respect screen boundaries and their assigned content regions.

### Rule 8 --- Shared components are preferred

If two modes need the same visual element, implement it once in the UI
framework.

### Rule 9 --- Exceptions must be deliberate

A mode may need a custom graphic or layout, but it should still use the
common renderer and theme. Custom composition is not permission to
bypass the architecture.

------------------------------------------------------------------------

# 17. Recommended implementation order

Implement the architecture in small, testable stages.

  Stage   Work              Expected result
  ------- ----------------- -----------------------------------------------
  1       Framebuffer       Can set, clear and read pixels
  2       OLED driver       Can display a test framebuffer
  3       Basic renderer    Can draw pixels, lines and rectangles
  4       Text renderer     Can render and measure text
  5       Theme             Shared fonts, dimensions and spacing
  6       UI components     Text, header, footer, status and progress bar
  7       Layouts           Standard, metric and notification templates
  8       Mode interface    Modes can be selected and rendered
  9       First modes       Clock and Rocket Tracker use the framework
  10      Simulator/tests   Rendering can be validated without hardware

Build and test each stage before adding the next. In particular, verify
framebuffer orientation, pixel packing and controller offsets on the
physical OLED before building the UI components.

------------------------------------------------------------------------

# 18. Suggested acceptance criteria

The architecture is ready for additional modes when:

-   [x] The framebuffer correctly represents a 128×64 monochrome screen.
-   [x] The OLED driver can display a supplied framebuffer.
-   [x] The renderer clips drawing to screen boundaries.
-   [x] Text measurement and alignment are predictable.
-   [x] All standard UI components use the global theme.
-   [x] Standard layouts fit within the safe screen area.
-   [x] A mode can render without accessing the driver or framebuffer.
-   [x] Network operations do not block rendering.
-   [x] The same mode can be rendered repeatedly without unnecessary
    allocations.
-   [x] A new mode can be added without modifying the OLED driver or
    existing components.

## Final architectural principle

The display subsystem should behave like a small platform inside the
firmware:

-   The **driver** knows how to operate the hardware.
-   The **framebuffer** knows how pixels are stored.
-   The **renderer** knows how to draw.
-   The **UI framework** knows how screens should look.
-   The **modes** know what information to present.

This separation provides a consistent visual language for every shipped
and future mode while keeping the implementation small enough for an
ESP32-C3 and a 128×64 OLED.
