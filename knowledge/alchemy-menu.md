# The alchemy menu: how a potion is worked out and made, and the mortar's model

Status: knowledge, written 2026-12-03 (from OBVR's alchemy probes, ../OBVR docs/alchemy-bench-spec.md, branch
alchemy-1203). Marks: **read** = read in Oblivion.exe 1.2.0.416 or the reconstructed source tes4decomp-public,
**measured** = measured in the game, **derived** = follows from the two, **unverified** = not checked.

## The path (read)

- **Opening.** `Actor::EquipObject` 0x005FAEA0, APPA case (the inventory's use, the console's EquipItem): refused in
  combat unless `iAllowAlchemyDuringCombat`; `InventoryChanges::GetBestApparatus` for each of the four kinds (the
  highest quality the player carries); without a mortar the `sNoMortor` box; else `Interface::HideMenus` and
  `AlchemyMenu::Create(mortar, alembic, calcinator, retort)` 0x00593810 (cdecl).
- **Create** reads `Data\Menus\dialog\Alchemy.xml` (every time), `Menu::SetMenuTile` 0x00584880 pushes class 0x410
  onto InterfaceManager's enter stack (+0xE0) for a modal menu - `AddToEnterStack` 0x0057D640 sets menu mode (+0x08)
  3 and the menu background flag 0x00B42D54 - and `PrepForVisibility` 0x00585190 starts a fade timer. An alchemy
  menu already loaded is deleted first.
- **An ingredient chosen**: `RepairMenu::SelectIngredient` 0x005D0A20 sets `pIngredientItem[slot]` (menu +0xB0, four,
  `ItemChange` {extra lists, count, form}; the slot in the global 0x00B3B270; a kind in another slot is taken out)
  and calls `UpdateIngredient(full)` 0x00594F00 (weight = the ingredients' mean, +0x98; count +0x9C), which runs
  `UpdateListofEffects` 0x00593CD0.
- **UpdateListofEffects**: the known effects per ingredient by `MagicSystem::GetWortcraftEffectCount` 0x0041BA00 (the
  Alchemy skill's level -> `iWortcraftMaxEffects*`); every pair of ingredients compared over that many effects
  (`EffectItem::MatchesEffect`), each shared effect added once; a master's single ingredient gives its first effect.
  Strength `GamePlayFormulas::CalculatePotionStrength(mortar quality, luck-modified skill)`; per effect the apparatus
  set (retort for beneficial, alembic for hostile, calcinator for both) into the magnitude and duration formulas,
  each rounded, at least 1, area 0. Name: the first effect's name unless typed. Value `strength *
  fPotionGoldValueMult` as a cost override. Without an effect the Create button's user1 is 1 (off), else 2.
- **CreatePotion** 0x00594CA0 (read in the bytes): `UseSkill(ALCHEMY, 0)` (vtable +0x39C), the potions-made stat
  (player +0x688), `TESDataHandler::DoesPotionMatch` 0x0044A750 on [0x00B33A98] (same effects and same name -> the old
  form is given), else the new `AlchemyItem` registered (`AddFormToDataHandler`, `AddCreatedBaseObject` - so it is in
  the save), its weight, `Potion01.NIF` or `PotionPoison.NIF` and icon, added; `sPotionSucceded`, the create sound
  (0x0057DE50 with 0x12), one of each ingredient removed. **It checks nothing**: pressed without an effect it would
  add an empty potion; the menu relies on the button being off. `sPotionFailed` is defined but no reader was found
  in the reconstructed source (read: grep) - 1.2.0416 never fails a potion, it only refuses.
- **The destructor** (vtable 0x00A6B1B4 slot 0, 0x005936F0) frees the ingredients' entries (not the apparatus' -
  `Close` 0x005932B0 does that), `Menu::~Menu` 0x00585330 pops the menu (forced; an empty stack -> menu mode 4,
  background flag 1), unregisters it and deletes its tiles.

## Measured (OBVR's harness, Linux, Proton, no SteamVR, 2026-12-03)

- The menu made, filled and taken down within one call, never shown: menu mode 1 -> 3 -> 4 and the background flag
  0 -> 1 -> 1; the stack, cursor tiles, top menu and timers back as they were once the fade timer is cleared
  (0x00583CF0) before the destructor; putting menu mode and the flag back leaves nothing changed a second later.
  Its potion equals the open menu's (Apple + Carrot: "Restore Fatigue 3 pts for 4 secs on Self", weight 0.2).
- Cost: the first make in a session 59 ms (the XML), then 3.9-5.2 ms to make and fill, 2.6-6.5 ms for Create,
  0.15 ms to take down. Runs: ../OBVR artifacts/hand-script/alchemy-probe-create/20261203-120417-slot2,
  alchemy-probe-menu/20261203-120422-slot4 (untracked, Linux clone).

## The mortar's model (read in the BSA and measured in the game)

- Apprentice to Master (`MortarPestle<Quality>.NIF`): two `NiTriStrips`, bowl (185 vertices) and pestle (140), named
  "MortarPestleNovice:N" whatever the quality; one convex `bhkConvexVerticesShape` round both. Novice: one
  `NiTriStrips` with both pieces (442 vertices, two unconnected pieces). The Mixing Bowl (a mortar by its record):
  no pestle, seven boxes as collision.

## What a modern engine does instead

- (derived) The potion rule is pure data work - effect sets intersected, two formulas - and belongs in a function
  with no interface at all; the 1.2.0416 code ties it to the menu's tiles (the effect list is built as it computes),
  which is why a hand-made potion in VR has to make the menu or copy the rule. A rebuild separates "compute the
  potion" from "show it", and keeps menu XML parsed once (the cold 59 ms here, the Tab menus' in menu-open.md).
