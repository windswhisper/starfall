# ArtSp visual effects

[Manual home](../manual.md)

## Extended sprites

Set `SHP.ExtendedFormats=yes` under `[AudioVisual]` in rulesmd.ini to enable high-color images for non-tiled AnimTypes, infantry, SHP vehicles, building bodies, buildups and bibs. The default is off. Lookup tries WebP, PNG, then native SHP. For each format, unit bodies try the resolved SHP basename before the art section name. A loose file takes priority over the same filename in a mounted MIX. Invalid images fall back to the next candidate.

Use a .png filename for APNG or a .webp filename for animated WebP. Starfall detects animation data and composes each frame automatically. Static PNG and WebP files each supply one frame. Playback follows the game clock and loop settings, ignoring embedded delays and loop counts. Keep native start, end and loop indices within range. Use identical assets for every player because frame counts can affect animation events.

Preserve the original frame count, sequence order, damage frames and shadows when replacing an existing unit SHP. For example, GI.png needs all 744 frames. Custom infantry can use a complete animated file without a placeholder SHP. GGPOWR.png takes priority over GAPOWR.png when the game resolves GGPOWR.SHP.

Building construction, sale and ground images use the filenames in `Buildup` and `BibShape`. Preserve the original frame count including shadows. A new component without an SHP needs paired body and shadow frames. The bib does not change the foundation.

```ini
[GAPOWR]
Buildup=GAPOWRMK

[GAWEAP]
BibShape=GAWEAPBB
```

With the native art setting `Remapable=yes` and no mask, pure reds matching the vanilla unit palette indices 16–31 select player colors. Use G=B=0 and R=`252,236,220,208,192,176,164,148,132,120,104,88,76,60,44,32` from light to dark. Matching uses exact decoded RGB before 16-bit conversion and retains source alpha. Use PNG or lossless WebP. RGB `255,0,0` remains red.

An explicit grayscale mask takes priority over red detection for the entire image. For example, `GI.png` uses `GI.remap.webp` or `GI.remap.png` in that order. Match frame dimensions, order and count. Black and transparent pixels preserve the original RGB. Nonzero grays select the current drawing palette's 16 player shades from dark to light. Mask alpha controls blend strength. An invalid mask leaves the base image intact. The native shadow pass ignores masks.

Scene sprites use the game's light levels, owner colors, status tints and cloak visibility. Visible SHP projectiles keep their direction frames, shadows and scale. Inviso and voxel projectiles are skipped. Terrain objects, overlays and smudges can replace an existing SHP. Preserve the original frame count. Additional building layers include `DeployingAnim`, `RoofDeployingAnim`, `UnderDoorAnim`, `UnderRoofDoorAnim`, `DoorAnim` and `Rubble`.

Supported interface sprites include `Cameo`, `AltCameo`, superweapon sidebar icons, the `mouse` sprite and Starfall command bar icons. Keep the original canvas dimensions and frame count. New command icons require at least three frames in normal, pressed and disabled order.

A file may contain up to 4096 frames, with canvas dimensions up to 4096 pixels and file size up to 32 MiB. Decoded sprites and masks share a 96 MiB budget. Scaled frames have a separate 12 MiB cache. The renderer uses the game's 16-bit surface. Voxel models, tiled animations and other interface SHPs are outside this feature.

## Unit status indicators

Configure each indicator on a passive. A passive containing only these fields needs no trigger. Indicators read existing state without changing it. The default progress bar matches the native health bar. Infantry use 8 pips (18×4), vehicles and aircraft use 17 (36×4), and buildings use a diagonal row along the roof. Buildings show the number just outside the lower-left end of the health bar and place the first buff icon just above and to the left of that end. Additional icons follow the bar up and to the right. One bar and one number win independently by highest priority. The next eligible indicator returns when its predecessor expires.

```ini
[Growth]
StatusBar.Value=$(This.Stack)
StatusBar.Max=10
StatusNumber.Value=$(Self.Rank+1)
Buff.Icon=sfrdefault.png
Buff.Name=Growth
Buff.Description=Each stack increases speed.
```

| Fields | Behavior |
| --- | --- |
| `StatusBar.Value`, `StatusBar.Max` | Constants or formulas. The maximum defaults to 100. Clamp the ratio to 0–1 and hide the bar for a nonpositive maximum. |
| `StatusBar.Frame`, `StatusBar.Texture`, `StatusBar.Color` | Native-size frame and fill. Reveal the fill from the left. Set an RGB color to replace the default blue when no custom texture is supplied. |
| `StatusNumber.Value`, `StatusNumber.Frame`, `StatusNumber.Color` | Round down the value or formula and center the number over the frame. |
| `StatusNumber.FontSize`, `StatusNumber.TextOffset` | Font size 8–32 (default 12) and relative text offset in pixels. |
| `StatusBar.Offset`, `StatusNumber.Offset` | X,Y in pixels. Positive values move right and down. |
| `Buff.Icon`, `Buff.Name`, `Buff.Description` | Borderless icon with hover text. Transparent pixels remain clear. One icon per passive. |
| `Buff.ShowStacks`, `Buff.ShowDuration` | Both default to yes. Stacks above one appear in the corner. A dark mask grows as a temporary grant expires. |
| `Buff.Display` | `Active` (default) follows WhileState activation. `Owned` shows the icon while held. Event passives display while held. |

Each prefix (`StatusBar`, `StatusNumber`, `Buff`) supports `.Priority` (default 0, highest first) and `.Audience` (`Self`, `Allies` including self, `All`). Vision and cloaking rules still apply. The bar and number appear only while the unit is selected. Hovering alone does not show them.

Under `[AudioVisual]`, set `.Audience` (default `Self`) on `StatusBar`, `StatusNumber` and `BuffIcons`. Only icons use `BuffIcons.Display` (`Selected` by default, `Hover`, `SelectedOrHover` or `Always`). Use `StatusBar.Color` and `StatusNumber.Color` for RGB defaults. `BuffIcons.Size` (8–64), `BuffIcons.Spacing` (0–32), and `BuffIcons.MaxCount` (1–24) default to 16, 2 and 6. Extra icons collapse into a count. For global artwork, replace the files by name. `sfbar.png` and `sfbarfill.png` are 36×4. `sflevel.png` is 18×18. Individual overrides accept loose or MIX-based PNG and PCX files.

Passive formulas can also read `This.Count` (progress toward Condition.Count), `This.TriggerCount` (successful activations), `This.Cooldown`, `This.RemainingCooldown`, `This.Duration` and `This.RemainingDuration`. Times are in frames, and a permanent grant has duration −1. `Self.Passive.ID.Stack` and `Self.Passive.ID.Count` return zero if the named passive is absent. Indicators read live holder values, without an event target or damage snapshot.

## Scaled voxel projectiles

Set `Voxel.FastScale=yes` on a voxel projectile type in rules. Default: `no`. It rounds the displayed scale to the nearest 10 percentage points (minimum 1%) and reuses scaled images of matching native poses. The native renderer uses 32 horizontal facings. Pitch and HVA frames remain visible, and the projectile moves every frame. Damage, piercing radius and explosion spread use the exact launch scale.

## Vehicle turret models

Set these keys on a single-turret VXL vehicle in `rulesmd.ini` or the map. Each basename selects both its `.vxl` and its matching `.hva` from the game files or MIX archives. The body keeps its own art.

```ini
[HTNK]
Turret=yes
TurretModel=GTNKTUR
BarrelModel=none
```

| Key | Meaning |
| --- | --- |
| `TurretModel` | Replacement turret basename without an extension. Omitted or empty uses the native turret. |
| `BarrelModel` | Replacement barrel basename. Omitted or empty uses the native barrel. Use `none` when the turret includes the barrel or should have no separate barrel. |

The vehicle supplies facing, turret placement, barrel elevation, recoil and the animation frame. A static single-frame HVA works for a rotating turret. Each HVA must match its VXL's sections. If either configured part fails to load, both parts revert to the vehicle's original art and `Starfall.log` names the failed resource. Gunner/IFV, gattling, charge turrets, multiple-turret and alternate no-spawn art use their native models. For muzzle alignment, adjust the existing weapon FLH in the vehicle's art.

Lua recipes accept the same keys. For example, `ctx:registerType("HTNK", {TurretModel="GTNKTUR", BarrelModel="none"})` creates or reuses a Rhino variant with the Grizzly turret. Models are chosen per type and restored after loading a save.

## Cloaked silhouettes

Fully cloaked, undetected enemy infantry and vehicles can show a faint silhouette in the current player's visible terrain. Native selection, targeting, detection, and allied visibility still apply. Set these keys in rulesmd.ini or the map.

```ini
[AudioVisual]
Cloak.Visible=no
Cloak.Opacity=60%

[MTNK]
Cloak.Visible=yes
```

`Cloak.Visible` on a unit type overrides the global default in either direction. Omission inherits the default. Opacity is global, from 0% (hidden) to 100% (full native cloak silhouette).

## Unit labels

Set `TipsLabel` on an infantry, vehicle, aircraft or building type in `rulesmd.ini`. A map can override the label in the same type section. Each visible instance displays the text above its health bar, even when unselected. The label has a blue-black background and light lettering. Leave it empty or omit it to hide the label.

```ini
[MTNK]
TipsLabel=Grizzly $(Self.Health)/$(Self.MaxHealth)
```

Embed one or more `$(...)` expressions in the text. Each visible unit supplies its own `Self` and current attack target (`Target`). A missing required target hides the line. Numbers show up to two decimal places. Use `$(Self.Passive.Boost.Stack)` to read a named passive. Type labels have no current passive for `This.*`.

## Continuous beams

Add one line to the existing weapon section in `rulesmd.ini`. For example, the Tesla coil's regular electric weapon uses this setting.

```ini
[CoilBolt]
ContinuousBeam=yes
```

ArtSp is included in `Starfall.dll`. Configure each weapon ID separately, including elite or overcharged weapons.

```ini
[WeaponID]
ContinuousBeam=(boolean)
; Keeps a supported beam visible between shots at the locked target.
; Default: no
```

The weapon must have `IsLaser=yes`, `IsElectricBolt=yes`, or `IsRadBeam=yes`. When multiple flags are enabled, ArtSp selects laser first, then electric bolt, then radiation beam. An unsupported weapon is reported in `Starfall.log`. ArtSp reads the weapon's existing flags and colors directly.

| Existing weapon flag | Appearance during reload |
| --- | --- |
| `IsLaser=yes` | A steady line using the laser's color or the firing house's color. |
| `IsElectricBolt=yes` | A flickering arc that follows both endpoints and uses the bolt colors. |
| `IsRadBeam=yes` | A traveling wave using the beam color and amplitude. Its phase continues across shots at the same target. |

The first actual shot at the firer's locked unit or building establishes the beam. The muzzle and aim point follow their units between shots. Losing detection of the target, leaving range, switching targets, deactivation or stopping ends the connection. A new target requires a new shot. Each successful `MultiShot` branch also holds a beam on its own target during reload. Losing one secondary target breaks only that beam. Its replacement connects on the next actual volley. Ground fire keeps its normal shot visuals. The weapon continues to spend ammunition and deal damage on its usual firing schedule. After loading a save, the next shot establishes the visual lock again.

## Resumable weapon reports

```ini
[CoilBolt]
Report=TeslaCoilAttack
Report.Resume=yes
Report.ResumeTimeout=30

[AGGattling]
Report=GattlingGunAttackLoop1
Report.Resume=yes
Report.StopSound=GattlingGunDecreaseLoop1
```

`Report.Resume` defaults to `no`. When enabled, the game manages the sound event for each firer and weapon. Repeated shots keep that event playing until the engine selects a different report ID. While firing, the report ignores the `Loop` count and loops even without `Control=loop`. The native sound manager handles sample selection, volume, pitch, delays, priority and concurrency limits from `soundmd.ini`.

For Gattling units and buildings, enable `Report.Resume` on each desired weapon ID, including separate ground, air and elite weapons. A resumable report starts on the first shot and pauses on spin-down regardless of `Gattling.ReportOnFire`.

Playback pauses after the actual rearm delay plus three frames. A stop or move order or loss of the attack target pauses it earlier. `Report.ResumeTimeout` counts game frames from that pause. In this example, firing again before 30 frames resumes playback. At 30 frames or later the event expires. The default of `0` disables expiration.

Optional `Report.StopSound` takes a sound ID from `soundmd.ini` and defaults to empty. With `Report.Resume=yes`, stopping fire, Gattling spin-down or a successful transformation plays the tail once at the firer's position. Firing again cuts the tail short. The tail is independent of `Report.ResumeTimeout`. Reloads, Gattling stage increases, death, unstarted reports and reclaimed channels do not trigger a tail.

When a sound reaches its `Limit`, the game reclaims a paused report for that sound first. When all effects channels are busy, it reclaims the lowest-priority paused report first. Ties go to the report paused longest. The next shot starts a reclaimed report from the beginning. Playback position is local and is not stored in saved games.

## Motion trails

Define styles and permanent slots in artmd.ini. A [WhileState passive](passives.md) can add temporary slots with Modifier.MotionTrail0.Type, Modifier.MotionTrail0.FLH and Modifier.MotionTrail0.IsOnTurret. Trails follow actual movement and fade after the source stops or disappears. They are purely visual and can coexist with weapon tracers and Phobos laser trails.

```ini
[BlueWake]
Color=155,235,255
Gradient=yes
TailColor=28,90,235
Width=3
Length=384
FadeDuration=18

[GoldStreak]
Color=255,205,96
Width=2
Length=256
FadeDuration=6

[MTNK]
MotionTrail0.Type=BlueWake
MotionTrail0.FLH=-96,48,32
MotionTrail0.IsOnTurret=no
MotionTrail1.Type=BlueWake
MotionTrail1.FLH=-96,-48,32

[120MM]
MotionTrail=GoldStreak
```

Units and projectiles follow their actual movement. A [weapon tracer](#weapon-tracers) can use the same style with a separate `Tracer.Speed`. Projectile image sections accept one style through `MotionTrail`. Inviso projectiles are skipped.

Infantry, vehicles and aircraft use consecutive slots 0–7 in the image section. The first missing Type ends the list. FLH defaults to 0,0,0, with each component in −4096 to 4096 leptons. IsOnTurret defaults to no and falls back to body facing without a turret.

| Style key | Default | Meaning |
|---|---|---|
| Color | 255,205,96 | RGB head color |
| IsHouseColor | no | Use the owner's color, or the firing house for projectiles |
| Gradient | no | Blend toward TailColor and fade along the path |
| TailColor | 210,92,28 | RGB tail color when Gradient is enabled |
| Width | 2 for lines, image height capped at 64 for textures | 1–8 pixels for lines, 1–64 for textures |
| Texture | empty | Image name with an optional extension. An explicit extension selects only that format. Leave empty for a line. |
| Texture.Mode | Stretch | Stretch maps the full image once along the current path. Tile repeats from the head at the image aspect ratio. |
| Texture.Blend | Alpha | Alpha uses normal transparency. Additive adds light to the background, with black contributing no light. |
| Texture.FrameDelay | 1 | Game frames per animation frame, 1–120. Multi-frame textures loop. |
| Length | 256 | Maximum path length, 1–4096 leptons |
| JetLength | 0 | Idle exhaust length in leptons, 0–Length. Permanent and passive unit slots only. The jet points back from the body or turret mount. Movement extends the trail up to Length, and stopping retracts it to JetLength within FadeDuration frames. |
| FadeDuration | 12 | Segment lifetime, 1–120 frames |
| SegmentLength | 32 | Merge short, nearly straight segments up to this length, 1–4096 leptons |
| IgnoreVertical | no | Break the trail on purely vertical movement |
| BreakDistance | 1024 | Restart after a larger single-frame move, 1–8192 leptons |

The left edge of the image is the tail and the right edge is the head. Texture colors are multiplied by the tint. Both Color and TailColor default to white for textures. Omit the extension to search WebP, PNG (including APNG), then SHP. Each format checks loose files before mounted MIX archives. SHP uses anim.pal with index 0 transparent. Textures work independently of SHP.ExtendedFormats.

The decoded texture cache holds up to 32 MiB. Styles share a single copy of each file. If a texture cannot load, the game logs the error and skips that style.

```ini
; Copy examples/ArtSp/sfglow.png into the game directory.
[HTNK]
MotionTrail0.Type=GlowWake
MotionTrail0.FLH=-96,0,32

[GlowWake]
Texture=sfglow
Texture.Mode=Stretch
Texture.Blend=Additive
Width=12
Length=512
JetLength=192
FadeDuration=16
```

Cloaking, transport and fog interrupt the trail. Loading a save starts a fresh trail at the object's current position.

## Weapon tracers

A tracer travels in a straight line from the firing position to the original aim point. In `rulesmd.ini`, reference a [motion trail](#motion-trails) defined in `artmd.ini`. Multiple weapons can share a style and use different speeds and firing intervals.

```ini
[WeaponID]
Tracer=(motion trail style ID)
; Omit to disable weapon tracers.

Tracer.Speed=(positive integer, leptons per frame)
; Visual speed. One cell is 256 leptons.
; Default 192, range 1..2147483647.

Tracer.Every=(positive integer)
; Number of shots between visible tracers.
; Default 1, range 1..2147483647.
```

This example draws a gold tracer every third shot, starting with the first. The tracer travels 20 leptons per frame.

```ini
; rulesmd.ini
[M60]
Tracer=GoldTrail
Tracer.Speed=20
Tracer.Every=3

; artmd.ini
[GoldTrail]
Color=255,205,96
Length=256
Width=3
FadeDuration=6
```

Each unit counts shots separately for each weapon. Each round in a native burst counts once. Extra targets from `MultiShot` share the original shot's tracer decision. For `ShrapnelWeapon`, set `Tracer` on the child weapon. Each launched fragment counts separately and draws from the impact point toward its own target.

Tracers work with `Inviso=yes`. A visible projectile can also draw its own trail independently of the tracer.

The endpoint stays fixed if the target moves. For an instant `Inviso` projectile with `FlakScatter`, the endpoint uses the projectile's scattered location. The streak ends at its recorded point even when the weapon uses a curved or tracking projectile. Damage and impact timing follow the weapon. Only currently visible cells show the effect. Up to 512 streaks can be active at once. Loading a save clears existing streaks and restarts the visual shot counters. A missing style or an invalid setting is reported with its weapon and style ID in `Starfall.log`. The weapon continues to fire.
