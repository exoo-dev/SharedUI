# Shared UI

**Shared UI** is a lightweight layered UI framework for keyboard/mouse and gamepad games: one HUD, one menu and one modal per local player, each declaring how input, cursor and focus behave while it is on screen.

Version 1.0.0 — supports Unreal Engine 5.8.

---

## Table of Contents

1. [Quick Start](#quick-start)
2. [Core Concepts](#core-concepts)
3. [API](#api)
4. [Project Settings Reference](#project-settings-reference)
5. [Troubleshooting](#troubleshooting)
6. [Version History](#version-history)

---

## Quick Start

1. **HUD** — set `Default Gameplay HUD Class` in `Project Settings → Plugins → Shared UI`. It is created automatically for every local player.
2. **Menu** — create a Widget Blueprint whose parent is `Shared Menu Widget`, set its `Input Policy`, then open it:

   ```cpp
   USharedUISubsystem* SharedUI = LocalPlayer->GetSubsystem<USharedUISubsystem>();
   SharedUI->OpenMenu(MenuClass);   // or ToggleMenu / CloseMenu
   ```

3. **Back and menu keys** — create a `Shared UI - Input Config` data asset, add action rules (e.g. Escape → `ToggleMenu` in Gameplay, `Back` in Menu and Modal), assign it as `Default Input Config`, and add a `Shared UI Input Component` to your PlayerController.
4. **Modal** — subclass `Shared Modal Widget` and open it with `OpenModal`. It sits above the menu and returns focus to it when closed.

---

## Core Concepts

### Layers

| Layer | Base class | Z-order | Rule |
|---|---|---|---|
| **HUD** | any `UUserWidget` | 0 | One per player. Stays visible under menus. |
| **Menu** | `USharedMenuWidget` | 100 | One at a time. The active menu decides whether another may replace it (`Replacement Policy`). Cannot open while a modal is active. |
| **Modal** | `USharedModalWidget` | 200 | One at a time; a second modal is refused until the first is closed. |

All layers belong to `USharedUISubsystem`, a local player subsystem, so each local player has its own stack.

### Input policy

Every layer requests an `FSharedInputPolicy`; the highest active layer wins:

**Modal** (Override, or Inherit → menu policy / its Standalone policy) → **Menu** → `Default Gameplay Input Policy`.

| Field | Effect |
|---|---|
| `Input Mode` | Game Only, Game and UI, or UI Only. Under **Game Only** the layer never takes focus — the game viewport keeps it. |
| `Show Cursor` | Shows the mouse cursor for keyboard/mouse input. |
| `Gamepad Cursor Mode` | Disabled, or a software cursor driven by the left or right thumbstick. |
| `Lock Mouse To Viewport` | Confines the mouse to the viewport. |
| `Hide Cursor During Capture` | Hides the cursor while the viewport captures the mouse (Game and UI). |
| `Ignore Look Input` / `Ignore Move Input` | Blocks gameplay look / movement without blocking the input actions themselves. |

> **Wheels and scoreboards** are menus too: use `Game Only` (or `Game and UI`) with `Ignore Look Input`, and `Allow Replacement` so a pause menu can take over.

### Focus and navigation

- `Navigation Entry Widget` receives focus on the first directional input; `Focus Navigation Entry On Open For Gamepad` focuses it immediately on gamepad.
- `Contain Navigation` keeps directional navigation inside the layer.
- Focus returns to the underlying menu when a modal closes, and to the active layer when the application regains focus.

### Input type

`USharedInputSubsystem` tracks whether the player is on keyboard/mouse or gamepad (`GetCurrentInputType`, `IsUsingGamepad`, `OnInputTypeChanged`). SharedUI uses it to switch between cursor and focus navigation.

`GetLastInputSource` splits that further into `Pointer`, `Keyboard` or `Gamepad`, from the latest press, wheel, stick past the analog threshold or mouse move past the move threshold. Use it to tell keyboard navigation from mouse interaction, for example to show a focus highlight only when focus did not come from a click. `OnLastInputSourceChanged` fires when it changes, e.g. to hide a keyboard highlight as soon as the mouse moves.

---

## API

Every function and property below is available in Blueprint.

### Subsystem — `USharedUISubsystem`

| Function | Description |
|---|---|
| `SetGameplayHUD` / `RemoveGameplayHUD` / `GetGameplayHUD` | Replace, remove or get the HUD. |
| `OpenMenu` / `ToggleMenu` / `CloseMenu` | Open (subject to the active menu's replacement policy), toggle the same class, or close. |
| `OpenModal` / `CloseModal` | Open or close the single modal. |
| `HandleBack` | Dismisses the modal if any, otherwise closes the menu. Returns false when nothing handled it. |
| `GetActiveMenu` / `HasActiveMenu`, `GetActiveModal` / `HasActiveModal`, `HasGameplayHUD` | Read the current layers. |
| `RefreshInputPolicy` / `GetCurrentInputPolicy` | Re-apply or read the effective policy. |
| `IsSoftwareCursorActive` | Whether the gamepad software cursor is active. |

### Menu — `USharedMenuWidget`

| Member | Description |
|---|---|
| `Input Policy` | Policy applied while this menu is the top layer. |
| `Replacement Policy` | Block or allow another menu to replace this one. |
| `CanBeReplacedBy` | Override for a per-class decision. |
| `HandleBackAction` | Override to intercept Back; the default closes the menu. |
| `Close Input Action` | Optional action whose mapped keys close the menu before child widgets consume them. |

### Modal — `USharedModalWidget`

| Member | Description |
|---|---|
| `Input Policy Mode` | **Inherit** the menu's policy (or `Standalone Input Policy` with no menu), or **Override** with `Input Policy Override`. |
| `Allow Back Action` | When false, Back is consumed but does not dismiss the modal. |
| `RequestDismiss` | Override for confirmation or to refuse dismissal; the default closes the modal. |
| `Close Input Action` | Same as on the menu. |

### Input Config and Component

`USharedUIInputConfig` maps Enhanced Input actions to UI operations; `USharedUIInputComponent` (on the PlayerController) binds them.

| Field | Description |
|---|---|
| `Menu Mapping Contexts` | Mapping contexts added while a menu or modal is active. |
| `Action Bindings` | Rules: `Input Action` + `Trigger Event` + `Context` (Gameplay / Menu / Modal) → `Operation` (Open Menu, Toggle Menu, Close Menu, Back). Each combination should appear once; duplicates are flagged by data validation. |

A component can use its own config through `Input Config Override` or `SetInputConfig`.

---

## Project Settings Reference

`Project Settings → Plugins → Shared UI` (saved to `DefaultGame.ini`).

| Setting | Default | Description |
|---|---|---|
| `Default Gameplay HUD Class` | — | HUD created for each local player. |
| `Default Input Config` | — | Input config used by components without an override. |
| `Default Gameplay Input Policy` | Game Only | Policy used when no menu or modal is active. |
| `Gamepad Analog Threshold` | 0.2 | Stick deflection needed to switch to gamepad. |
| `Mouse Move Threshold` | 4 | Mouse travel (Slate units) needed to switch to keyboard/mouse. |
| `Enable Tab Navigation` | false | Tab / Shift+Tab move focus. Keep off to bind Tab to an input action. |
| `Software Cursor Widget Class` | — | Widget drawn as the gamepad software cursor. |
| `Software Cursor Acceleration` / `Max Speed` / `Dead Zone` / `Hover Slowdown` / `Use Acceleration` | 1000 / 1500 / 0.15 / 0.5 / true | Software cursor feel. |

---

## Troubleshooting

All warnings and errors are logged to **`LogSharedUI`** — check the Output Log first.

**A menu does not open.** A modal is active, or the current menu uses `Block Replacement`. The log says which.

**Back or menu keys do nothing.** No `Shared UI Input Component` on the PlayerController, no `Default Input Config`, or no rule for the current context. Under **UI Only**, Enhanced Input actions do not reach the PlayerController — use the layer's `Close Input Action` for Back.

**No gamepad cursor.** The policy's `Gamepad Cursor Mode` is Disabled, or `Software Cursor Widget Class` is unset.

---

## Version History

### 1.0.0

- Initial release
