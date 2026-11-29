# Game time and placed books

Status: knowledge, written 2026-10-26 from OblivionWalkers' Black Horse
Courier news (`../OblivionWalkers`, src/News.cpp, src/NewsLogic.h, commits
6ab82fd and 92865e5; docs/walkers-spec.md 4.9). Nothing of this is built in
OBNG.

## The game clock (Oblivion.exe 1.2.0.416, Oblivion.esm)

- read: the time globals of Oblivion.esm are GLOBs `0x35` GameYear, `0x36`
  GameMonth, `0x37` GameDay, `0x38` GameHour, `0x39` GameDaysPassed, `0x3A`
  TimeScale (ESM values 433, 7, 27, 1.0, 1.0, 30.0; all FNAM `s`).
- read: a TESGlobal keeps its value as a float at `+0x24` (xOBSE
  GameForms.h: name `+0x18`, type `+0x20`, data `+0x24`).
- measured: at runtime GameDaysPassed counts **whole days only** - it read
  1.000 in three harness runs while GameHour ran from 12.927 to 13.503
  (2026-10-26 20:03 to 20:10, Linux headless). A clock in days is
  `floor(GameDaysPassed) + GameHour / 24`.
- measured: in the main menu, before a save is loaded, the globals hold
  the ESM values (GameHour 1.000).
- unverified: whether GameDaysPassed and GameHour change in the same frame
  at midnight.

## A placed book's base, swapped at runtime

- read: a reference's base form pointer is at `+0x1C` (TESObjectREFR).
- measured: writing another BOOK there for a placed book whose base has the
  same model changes what the engine shows: the crosshair's HUD name is the
  new book's FULL, and activating it opens the new book's DESC with its
  `<IMG>` header (harness news-courier 20:07 and 20:10: the Courier's
  office broadsheet the coc marker faces; which of its 20 references that
  is was not logged). The 3D is not rebuilt, so a different model would
  keep the old mesh until the cell reloads (derived, not tested).
- measured: persistent references (record flag `0x400`) are in the form
  table from the start - found by LookupFormByID (`0x0046B250`) in the main
  menu already; references that are not persistent only once their cell is
  loaded, and they stay found after the player leaves (Count's Arms in
  Anvil, still found out in Tamriel; derived: the cell stays cached).
- unverified: whether a save keeps a swapped base; OblivionWalkers sets it
  again within a second of a load either way.

## The console and books

- measured: the console's `activate player` opened no book in the harness
  (OBVR's HandScriptConsole lines, run through xOBSE's console interface) -
  neither `000564A5.activate player` (not persistent; also with `prid`
  first) nor `000738E4.activate player` (persistent). The player's own
  activation (OBVR's right-hand A on the HUD target) opened it.
- unverified: why. A common modding rule says a console line names only
  persistent references by ID, `prid` being the way to the others - not
  checked here, and the persistent one did not open either.
- derived (2026-11-29, from the reading below), unverified: the read itself
  is gated on the menu root's user0 being 2.0 (0x0057B740); with the console
  up that value may differ - a candidate cause, not checked.

## Reading a book: the activation and the book menu

Found for OBVR's "a book held in the hand, read with A" (../OBVR
docs/inventory-tablet-spec.md section 36, 2026-11-29). Source: dumpbin's
disassembly of Oblivion.exe 1.2.416 (the decompile export has no function at
0x004B5720: it is reached only through a vtable) and a plain walk of
Oblivion.esm's BOOK records.

- read: the BOOK's ActivateActionForReference is `0x004B5720` (thiscall on
  the BOOK, (ref, activator, a2, a3, a4), ret 14h). It reads the book unless
  it is a **magic scroll** (flags +0x88 bit 0 and an enchantment at +0x64) or
  the player's byte **+0x10C** is set - then it takes it through the item's
  pickup `0x004B28E0` and clears +0x10C. +0x10C is only ever written 0 in the
  EXE (the player's constructor at 0x0066A8DB, and that clear at 0x004B58A6):
  a search of the whole disassembly for byte writes at +0x10C - so its setter,
  if any, is outside the EXE or writes it another way (unverified which).
- read: before reading, an activator in combat (actor vtable +0x334 with 1)
  out of menu mode (`0x00578F60`, InterfaceManager+8 != 1) gets
  **sCanNotReadBook** - "You cannot read a book/scroll during combat!" (the
  setting at 0x00B38A68, its name and default at 0x00A60024) - through
  `0x0057ACC0(text, 0, 1, [0x00A30634])`, and nothing opens.
- read: the read is `0x0057B740(book, ref)` (cdecl): only with the
  interface manager's +0x1C and its menu root (+0x68) whose user0 (trait
  0xFAE) is 2.0; it closes a book menu already up and tail-jumps to
  `0x005962C0(book, ref)`, which builds book_menu.xml and sets its look and
  Take (`0x00596020`). After it, for the player: +0x69C counts books read, and
  a skill book teaches once (`0x004B52D0` the skill, `0x00668070` the raise;
  the BOOK's +0x89 set to 0xFF so it teaches no more, the form marked changed
  through its vtable +0x40 with 4).
- read: the book menu's vtable is at 0x00A6B334 (its RTTI locator 0x00AC1ECC
  in front; +0x34 `0x00595C30` answers 0x402, +0x28 the wheel `0x00595DA0`).
  +0x0C, HandleClick `0x00595FC0` (thiscall (id, tile), ret 8): id 31 (Exit)
  closes it (`0x00595F30`); id 32 (Take) calls the player's pickup (vtable
  +0x2CC) on the menu's reference (+0x30) with its ExtraCount (`0x0041E860`)
  and then closes it.
- read (Oblivion.esm): 887 BOOK records; 606 with the scroll flag (notes,
  letters and scrolls share the scroll look); 307 of those have an
  enchantment (magic scrolls), and 305 of the 307 have no text (DESC empty) -
  the two with text are DarkScrollRufio 0009190F and
  MS47ReverseInvisibilityScroll 0003001B. 112 BOOKs carry a script, 9 are
  "cannot be taken".
- derived: the game never shows a magic scroll's page - its activation takes
  it; opening `0x0057B740` on one shows the scroll look with (almost always)
  an empty sheet. Nothing in the read path casts or uses it up.
- derived: the engine's grab (Z, player+0x578) is kept and released only in
  the player's controls `0x00671620` (the grab handler `0x00671170`: control
  28 read up and the spring there, release `0x0066A670`; held, the update
  `0x0066D930`), which do not run in menu mode. So a grab held when a menu
  opens is neither updated nor released until the controls run again; the
  update releases on its own when the spring's body is out of its world
  (0x0066D974..0x0066D9CE). A pickup of a reference still in the grab leaves
  the spring on a body that is leaving its world until that update runs.

What a modern engine does instead: reading is a view on an item, not an
activation with side effects - the same "open the text" call from a shelf,
the hand or the inventory, and taking it a separate, explicit action; a
held item's grab belongs to the hand's interaction system and survives a UI
overlay (or the UI is diegetic and never pauses the hands). Derived, from how
VR titles such as Half-Life: Alyx treat readable props; no source read.
