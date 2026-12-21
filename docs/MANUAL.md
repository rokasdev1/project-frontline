# Project Frontline — Player Manual

## Launching the Game

- **macOS (GUI)**: Double-click `release/Frontline.app` or run `./release/frontline`.
- **Custom Battle / Side Selection**:
  - Play as Attacker (default): `./release/frontline --side attacker`
  - Play as Polish Defender: `./release/frontline --side defender`
  - Load HOI4 config JSON: `./release/frontline --config scenarios/warsaw_1939.json --result battle_result.json`

---

## Controls

| Key / Input | Action |
|---|---|
| `W` `A` `S` `D` | Move |
| `Mouse` | Aim / Look (Left/Right arrows also turn) |
| `Left Click` | Fire weapon |
| `Right Click` | Aim Down Sights (tighter accuracy & zoom) |
| `R` | Reload (or Respawn as Reinforcement when KIA) |
| `Shift` | Sprint (uses Stamina) |
| `Ctrl` or `C` | Crouch (duck behind sandbags & tighten aim) |
| `E` | Resupply ammo & bandages near wooden crates or friendly objectives |
| `1` `2` `3` | Switch weapon (1: Infantry Rifle, 2: Submachine Gun, 3: Sidearm) |
| `M` | Toggle tactical minimap |
| `F11` | Toggle fullscreen |
| `F12` | Toggle FPS / performance overlay |
| `Esc` | Pause / Back |

---

## Weapons

1. **Infantry Rifle** (`Karabiner 98k` / `kbk wz. 29`): High damage (68 body, 125 headshot), long range, 5-round clip, slow bolt cycle. Ideal for street corridors, windows, and plaza firefights.
2. **Submachine Gun** (`MP 38` / `pm wz. 39 Mors`): Full-auto rapid fire, 32-round magazine, deadly in the Railway Depot, tenement courtyards, and close-quarters assaults.
3. **Service Sidearm** (`P08 Luger` / `Vis wz. 35`): Fast draw and quick 1.3s reload backup weapon (8 rounds).

---

## Battle of Warsaw — Objectives & Tactics

The battlefield spans three interconnected Warsaw districts (~336m × 336m):

1. **I — Transport & Railway District**: Red-brick freight depot, east-west rail tracks, west warehouse, and freight car barricades. Use flanking alleys or shoot through depot windows.
2. **II — Central Market Square (Śródmieście)**: Multi-story Warsaw *kamienice* with pass-through courtyards (*podwórka*), enterable corner shops, and a derailed Warsaw tramcar in the central square.
3. **III — Administrative Palace**: Fortified stone plaza with sandbag redoubts and a four-story colonnaded government palace with an enterable command hall.

**Victory**: Capture all 3 objectives or exhaust hostile Manpower and Organisation.
**Defeat**: Friendly Manpower and Organisation are exhausted, or you are killed when no reinforcements remain.

---

## Settings

Open **Settings** from the Main Menu or Pause Menu (`Esc`) to adjust:
- Mouse Sensitivity (`0.25` – `3.00`)
- Invert Mouse Y (`ON` / `OFF`)
- Audio Volume (`0%` – `100%`)
- Internal Rendering Resolution (`320x180`, `480x270`, `640x360`)
- FPS & Telemetry Counter (`ON` / `OFF`)
