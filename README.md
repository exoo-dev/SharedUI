# Shared UI

A lightweight layered UI framework for keyboard/mouse and gamepad games: one HUD, one menu and one modal per local player, each declaring how input, cursor and focus behave while it is on screen.

**Version** 1.0.0 · **Unreal Engine** 5.8 · **Platform** Win64 · **Requires** Enhanced Input

## Features

- HUD, menu and modal layers per local player, with replacement rules between menus.
- An input policy per layer: input mode, cursor, gamepad cursor, mouse lock, and blocking look or move input.
- Gamepad-ready focus: navigation entry widget, contained navigation, and focus restored when a modal closes.
- Keyboard/mouse versus gamepad detection, down to the last input source.
- Works for pause menus, wheels and scoreboards alike.

## Installation

1. Copy the `SharedUI` folder into your project's `Plugins` folder.
2. Open the project and enable **Shared UI** in **Edit → Plugins**, then restart the editor.

## Links

- [Documentation](Docs/DOCUMENTATION.md)
- [Changelog](CHANGELOG.md)

---

Copyright 2026 Nicolas Pauchet. All rights reserved.
