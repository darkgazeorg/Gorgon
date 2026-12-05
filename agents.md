# Agent Guidelines for Gorgon (GGE4)

## Build Environment
- In Gorgon development environments, always build the **Maintainer** build configuration. The default build configuration is intended for deployment and client systems.

## Creating GitHub Issues
- When creating a GitHub issue, refer to [ISSUE_DRAFT.md](ISSUE_DRAFT.md) for checklist formatting and task markers (`[optional]`, `[extra]`, `[cancelled]`, and `no-subtask-automation`).

## UI System Design
- **Prefer unit sizing** (the default). One unit (`1u`) is the height of a single button, including its required spacing and borders.
- **Automatic spacing with unit/percentage sizing:** Placing widgets next to each other using unit sizing (or percentage sizing) automatically inserts the necessary spacing (e.g., placing a `2u`-wide element next to two `1u`-wide elements handles spacing gracefully).
- **Panel sizing:** Use `ResizeInterior` when resizing panels.
- **Root fullscreen panel:** Place UI elements inside a fullscreen panel rather than directly on top of the window; this handles both margins and background properly. Call `ResizeInterior` on the fullscreen panel, then use the fullscreen panel's pixel size to resize the window (`Window::Resize` always resizes the window's interior, not its exterior).
- **Text & fonts:** Use `WidgetRegistry` (via its `Printer` function) to access already-loaded fonts. Use `AdvancedPrinter` to print regular text, and `AdvancedPrinter::ParseMarkdown` to render Markdown text or `AdvancedTextBuilder` output.
