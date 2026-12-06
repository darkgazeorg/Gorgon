# Agent Guidelines for Gorgon (GGE4)

## Build Environment
- In Gorgon development environments, always build the **Maintainer** build configuration. The default build configuration is intended for deployment and client systems.

## Creating GitHub Issues
- When creating a GitHub issue, refer to [ISSUE_DRAFT.md](ISSUE_DRAFT.md) for checklist formatting and task markers (`[optional]`, `[extra]`, `[cancelled]`, and `no-subtask-automation`).

## UI System Design
- **Prefer organizers and unit sizing:** Place widgets inside `Widgets::Panel` containers using an organizer (such as `UI::Organizers::Flow`) rather than manual pixel placement. Prefer unit sizing (the default) over pixels, percentages, or fractions—though fraction (`_fr`) or percentage (`_perc`) sizing can still be useful when appropriate. One unit (`1u`) is the height of a single button, including its required spacing and borders.
- **Flow organizer ergonomics:** With `UI::Organizers::Flow`, stream unit widths before widgets (integers default to units; use `_u` for non-integers like `4.5_u`) and stream string literals directly for static labels (e.g., `org << 6 << "Scenarios"`) instead of instantiating `Widgets::Label` objects. When using unit widths, line breaks are automatic once an element cannot fit in the remaining row width (explicit breaks are only needed when breaking early or when using percentage/fraction sizing).
- **Automatic spacing with unit/percentage sizing:** Placing widgets next to each other using unit sizing (or percentage sizing) automatically inserts the necessary spacing (e.g., placing a `2u`-wide element next to two `1u`-wide elements handles spacing gracefully).
- **Panel sizing:** Use `ResizeInterior` (or `SetInteriorWidth` / `SetInteriorHeight`) when resizing panels.
- **Root fullscreen panel:** Place UI elements inside a fullscreen panel rather than directly on top of the window; this handles both margins and background properly. Call `ResizeInterior` on the fullscreen panel, then use the fullscreen panel's pixel size to resize the window (`Window::Resize` always resizes the window's interior, not its exterior).
- **Text & fonts:** Use `WidgetRegistry` (via its `Printer` function) to access already-loaded fonts. Use `AdvancedPrinter` to print regular text, and `AdvancedPrinter::ParseMarkdown` to render Markdown text or `AdvancedTextBuilder` output.
