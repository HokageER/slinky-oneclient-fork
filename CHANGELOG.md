# Slinky — Changelog

Everything changed on top of the original OneClient fork baseline (commit `ad7f1e9`,
"An OpenSlinky fork dedicated to support OneClient's 1.8.9 Legacy Fabric injection").
The baseline already included Calamus mappings, Pylon input/camera compatibility,
Target HUD and nametag fixes, configuration persistence and the standalone injector;
this log covers only the work done after that point, listed newest first.

Source credits for the ported UI packs are in [targethud/NOTICE.txt](targethud/NOTICE.txt).

---

## Vape ClickGUI style
- New **Vape v4 style** for the GUI module, ported from OpenVape 4.21 (CC0): its category
  frames, module/toggle/slider/dropdown components, client-settings search frame and
  theme colours, drawn natively with NanoVG on the GUI's HUD frame.
- Vape's Proxima Nova font and its icons are embedded in the client (`vape_assets.inc`).
- Layout and input match Vape; clicks are matched against the previous frame's areas.
  Module settings are collected from each module's own settings function, so every
  module works in the Vape layout without per-module edits.
- Existing GUI input routing now hands events to the Vape style (or Raven style) when
  active, and blocks game key presses those GUIs consume.

## Raven B4 ClickGUI style
- New **Raven B4 style** for the GUI module, from the OpenB4 restoration: ClickGui,
  CategoryComponent, ModuleComponent, SliderComponent, ButtonComponent, BindComponent
  and Watermark, with Raven's blur and animations.
- Layout and input are native; a Java helper (`RavenClickGui.java`) only draws the rows
  with Minecraft's font.
- Slinky's modules, settings, keybinds and profiles drive the panels. Panel positions
  are always saved when the GUI closes.
- Additions on top of Raven: "Reset positions", colour / range / list setting widgets,
  typed slider values and click-again confirmations. Raven's Lite mode, command line
  and HUD editor are left out. The watermark names Slinky and shows no user id.

## Sigma notifications style
- New **Sigma style** for the Notifications module (Style: Default / Myau / Sigma),
  from the Slinky-Notifications pack's Sigma/Jello HUD notifications element.
- Card settings: position, scale, colours, font, animations, a maximum-visible cap and
  the disabled/error colour.
- Notification sounds: built-in cues plus custom WAV files loaded from
  `%USERPROFILE%\.slinky\sounds`, played through WinMM. Sound playback is stopped and
  the voices closed before the DLL is freed on unload.
- Enabled/disabled module toggles get their own card kinds with a time bar; a stacking
  option controls repeated sounds. Settings persist under the Notifications module's
  profile entry with a `sigma_` prefix.
- The style is chosen inside Notifications rather than as a separate "Sigma HUD" module.

## Myau styles (Mod Overlay, Notifications, Target HUD)
- **Mod Overlay — Myau style**: the module list follows OpenMyau's HUD (GPLv3), drawn at
  the end of the frame and hidden while a screen other than chat is open.
- **Notifications — Myau style**: Myau has no pop-up boxes, so notifications become chat
  lines and a click sound, with Myau's wording for module toggles, profile events,
  errors and friend add/remove. The chat prefix is `[Slinky]`.
- **Target HUD — Myau style**: ported from OpenMyau's TargetHUD with Slinky module
  controls and persistence. Java reflection handles MCP/SRG/Badlion mappings; target
  selection uses native outgoing attack packets and direct HUD rendering instead of
  Myau's KillAura and event bus. Preview shows while chat is open; Position X/Y choose
  anchors, Offset X/Y and Scale adjust placement, and targets stay visible for 1.5 s
  after an attack.

## Raven B4 Target HUD styles
- Target HUD gains **Raven Modern** and **Raven Legacy** styles (Style: Myau / Raven
  Modern / Raven Legacy), from OpenB4's TargetHudModule and its editor and theme utils.
- Shows the entity attacked last (from outgoing attack packets) rather than a KillAura
  target. "Edit position" drags the HUD while chat is open instead of a separate screen.
- The blur copies the framebuffer that is bound when the HUD is drawn. Raven's global
  options are fixed at their defaults (Frost theme, 0.5 time multiplier, no hearts).

## Raven B4 Mod Overlay style
- New Raven style for Mod Overlay from OpenB4's HudModule, with Slinky's modules, names
  and infos, filtered by Slinky's visible categories.
- "Edit position" drags the list while chat is open. Offset X counts from the right
  edge when the list is aligned right. Raven's closet and script filters are left out.

## Raven B4 Player ESP style
- New Raven style for Player ESP (Default / Raven): OpenB4's PlayerESPModule with its
  box, outline and glow shaders.
- Slinky's bot detection replaces Raven's Hypixel BotCheck; "Disable in lobby" is left
  out. Name tags are kept out of the outline mask by hiding the GUI while the mask is
  drawn, and the mask and glow use the framebuffer bound during the world pass.
- Known issue, left unfixed on request: with Argentum's "Entity Instancing" enabled,
  the held-item outline can mismatch, because instanced players are drawn through
  Argentum's batch while the ESP mask re-renders them through the vanilla path.

## Bed Plates module
- New **Bed Plates** module: Raven B4's BedESP "Covering blocks" panel above every bed
  showing the blocks that cover it, plus its bed box and beam.
- The panel is on from the start and the box has its own switch. Beds are found by
  reading chunk block arrays over a few ticks. Options needing Raven's Hypixel
  detection (own bed, lobby, Optimize for Bed Wars) are left out; the plate doubles
  with any zoom, not only OptiFine's.

## Raven B4 Auto Block style
- Auto Block gains a **Style** choice (Slinky / Raven B4). The Raven style follows
  OpenB4's AutoBlockModule: block/unblock timing, hold and cooldown durations, hurt-time
  gating, range, lag chance/duration and its knockback handling on the incoming S12.
- Runs at B4's own moments: the post-motion point after the movement packet, B4's
  onSendPacket tests (C08 face 255, C02 action ATTACK, read via reflected fields so
  every mapping works) and B4's fake block animation.
- Differences from B4: only players count as enemies (no mobs), filtered with Slinky's
  Friends / Anti Bot / Teams flags; B4's ray to the target's box is the distance to its
  nearest point; lag also runs in singleplayer; no "Disable block out of range" and no
  KillAura to defer to.
- Switching styles hands back the use key and any held packets first, so neither style
  leaves input or packets stuck. An Astralis style was also developed later and then
  fully removed; saved profiles that still reference it fall back to Slinky.

## Module priority system
- New **Priority** page in the click GUI (button at the bottom left): "Add" returns to
  the module cards to pick modules (a click adds or removes), "Done" returns, rows are
  dragged into order, "Reset" restores Slinky's own order and "Back" closes the page.
- Modules consult the list before acting: Auto Clicker, Aim Assist, Block In and Clutch
  respect modules above them, and the hotbar is claimed/released by priority so a
  higher module takes it over from a lower one.
- The list is saved with the profile (as its own key beside the modules, so the
  original profile reader skips it harmlessly) and restored on load.

## GUI framework improvements
- Sliders can be **typed into after Ctrl+click**, with the tooltip showing the text
  being typed, values rounded to step and clamped, and scaled values handled correctly
  (typing into a scaled slider doesn't change later normal drags). Ctrl state is read
  through the real key state so a missed key release can't leave typing stuck.
- Fixed the GUI backdrop stacking to solid black: frames are now drawn straight into
  the framebuffer the game has bound, instead of an offscreen NanoVG framebuffer whose
  `nvgluBindFramebuffer(0)` rebound the first-seen buffer forever. Pylon (WindowAlpha)
  tracks the binding from Java and cannot see native binds, so no native rebinding.
- Module cards cooperate with the priority picker (a click on a card adds/removes it
  while picking, with a highlight).

## Injection safety
- New **retransform guard**: refuses an injection the JVM could not undo. Repeated
  inject/unload cycles grow HotSpot's merged constant pool on some classes (seen on
  Fabric 1.8.9: Entity's class file growing ~3x per cycle), and past 65535 merged
  entries `RetransformClasses` fails mid-install, leaving the client half loaded and
  the game unrecoverable. The guard checks before defining or retransforming anything
  and aborts a risky install up front.
- Java helper classes are now defined in a fresh child `URLClassLoader` per injection,
  since classes cannot be redefined within one loader and sharing the game's loader
  would keep helpers from an earlier injection. Helpers attach only after all their
  nested classes are defined.

## Engine and compatibility fixes
- `java_minecraft_has_screen` reports any open screen (the old helper only reported
  inventories), used by the ported styles to hide while a screen is open.
- `java_call_minecraft_set_ingame_focus` resolves its method under MCP, SRG and Fabric
  names and returns false when it doesn't exist, for focus handling across mappings.
- Settings store: profiles save and restore the priority list and the GUI's own style
  settings; older profiles without those keys keep current defaults.
- Sigma notification audio is stopped and its WinMM voices closed during unload so no
  buffer in the freed DLL is still playing.

## Housekeeping
- Added [targethud/NOTICE.txt](targethud/NOTICE.txt) documenting the source, license and
  local changes of every ported pack (OpenMyau GPLv3, OpenB4 unlicensed restoration,
  OpenVape CC0, Slinky-Notifications pack).
- Client names shown in ported UI (watermarks, chat prefixes, Myau brackets) read
  "Slinky" rather than the source client's name, text only.
- Added `tests/default_slider.cpp`, a harness covering slider dragging, Ctrl+click
  typing, scaled values and stuck-modifier cases.

---

*Slinky v1.0.0 build of record: `build/Slinky.exe`, SHA-256
`2f5f958db6963c5ff16c1a58e2984db279448cb59e6e2d2f650680c6773e9e98` (after the
Astralis style was removed).*
