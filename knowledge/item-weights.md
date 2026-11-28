# Item weights: where a weapon's, an armour's and a light's weight lives

Status: knowledge, written 2026-11-28 from OBVR (`../OBVR`: `src/game/GameAddresses.h`
`kWeaponWeightOffset` / `kArmorWeightOffset`, `src/game/MeleeHits.cpp` `WeaponWeightOf` /
`ShieldWeightOf`, `src/vr/HeldItemWeight.h`; docs/physical-combat-spec.md, "The weight of
shields, bows, staffs and torches").

Marks:
- **read**: read in Oblivion.exe 1.2.0.416 (its RTTI, and the decompiled export
  `re/export/rea-all/functions/`).
- **measured**: measured in the game.
- **derived**: follows from what was read or measured.
- **unverified**: not checked.

## TESWeightForm in the item forms (read)

Every item that has a weight carries a `TESWeightForm` component: a vtable and a float, 8
bytes, the weight at +4. Its offset inside each form class was read from the EXE's RTTI: the
complete object locator of the class, its class hierarchy descriptor and the base class
descriptors' member displacements (`mdisp`), with each base's type descriptor name. RTTI type
descriptor of TESWeightForm: 0x00B0333C (`.?AVTESWeightForm@@`).

| Form | COL | TESWeightForm | The weight |
|---|---|---|---|
| TESObjectWEAP | 0x00ABBC74 | 0x078 | 0x07C |
| TESObjectARMO | 0x00ABB050 | 0x054 | 0x058 |
| TESObjectLIGH | 0x00ABAAB8 | 0x060 | 0x064 |

The other components' offsets from the same read:

- **TESObjectWEAP:** TESFullName 0x024, TESModel 0x030, TESIcon 0x048, TESScriptableForm
  0x054, TESEnchantableForm 0x060, TESValueForm 0x070, TESHealthForm 0x080,
  TESAttackDamageForm 0x088. This matches xOBSE's GameForms.h, which OBVR had used since
  2026-10-09.
- **TESObjectARMO:** TESFullName 0x024, TESScriptableForm 0x030, TESEnchantableForm 0x03C,
  TESValueForm 0x04C, TESHealthForm 0x05C, TESBipedModelForm 0x064.
- **TESObjectLIGH:** (TESBoundAnimObject first) TESFullName 0x024, TESModel 0x030, TESIcon
  0x048, TESScriptableForm 0x054, TESValueForm 0x068.

## Where the weight is loaded (read)

- **0x0046BDA0**, the shared DATA sub-record reader. It casts the form with `__RTDynamicCast`
  (0x009832E6) to TESUsesForm, TESValueForm, TESHealthForm, TESWeightForm, TESQualityForm,
  TESAttackDamageForm and TESAttributes. Each one found takes its field from the record in
  that order. The weight is the 4-byte value written at the TESWeightForm's +4.
- **0x004B4D90** loads an ARMO (form type 0x14): on `DATA` it calls 0x0046BDA0 with the
  armour rating's place (+0xE4) and 2 bytes for it, `BMDT` into +0x68 (the biped flags).
- **0x004B5DB0** loads a CLOT (form type 0x16), the same reader without the rating.

## In OBVR (derived)

- The shield's weight is the worn ARMO's float at +0x58. The bow's and the staff's are their
  WEAP's at +0x7C. A figure that cannot be a weight (not a number, negative, 1000 or more) is
  refused.
- The torch does not use its LIGH weight (+0x64): a torch weighs about 1 (unverified, the
  vanilla Torch02's row), too light for OBVR's lag. It lags by a fixed 12 instead, a guess.
- OBVR logs each weight once per equip ("Weapon weight: ...", "Off-hand weight: ..."). Not yet
  checked against the items' rows in a run (unverified).

## A modern engine (derived)

Weight is plain data on an item definition: one field in a data-driven item record, read
once at load, with no per-class component offsets to find.
