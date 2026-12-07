# The start-up data load: three routes that make it cheaper (TopicSort, OwnerScanHint, FormCastCache)

Status: built 2026-12-07 on branch `orpf-startup-1207`, class A, all three default 0 (off), **no game run yet**.
Origin: `knowledge/remastered-perf-fix-prior-art.md` item 13 (OblivionPerfFix's `topic_sort`, `owner_scan_hint`,
`form_cast_cache`; its code is MIT, its offsets are for the x64 Remastered exe and do not apply here).
Marks: **read** = in the bytes of `Oblivion.exe.Backup` (md5 cdd2f0c5eff198d4f26b7b5b54ce4930, mapped through the PE
section table) or in the decompile `re/export/rea-all/functions/0x<addr>.c`; **derived**; **unverified**.
Code: `plugin/src/TopicSort*`, `OwnerScanHint*`, `FormCastCache*`, `StartupModeLogic.h`; tests
`plugin/tests/TopicSortLogicTest.cpp`, `OwnerScanHintLogicTest.cpp`, `FormCastCacheLogicTest.cpp`.
Modes of the INI keys under `[Route]` (`plugin/OBNG.ini`): 0 off (nothing patched), 1 observe (the game's code, counted
and timed, a summary line), 2 on, 3 check (both run, the game's result kept, the other compared, mismatches counted).

## When the plugin acts: before the data load (derived, not run)

- **Read**: the data load is `TESDataHandler::Load` 0x0044F3D0 (tes4decomp TESDataHandler.cpp; callers 0x004067C7 inside
  0x00406360 right after the "Loading Files..." status text, and 0x004645B0). It sets `bLoadingFiles` (`mov byte
  [esi+0xCD7],1` at 0x0044F72C, `,0` at 0x0044F785), calls `ConstructObjectList` for each file, then `SortTopics(0)`
  at 0x0044F8F6 when more than one file is active.
- **Measured** (`knowledge/npc-arrival.md`, run -182603): xOBSE loads its plugins on a thread that is neither the main
  thread (432) nor the loader's (584). `plugin/src/GrassFadeInstallLogic.h` (read from the game's setup 0x00498340, call
  at 0x00498519) says the renderer setup runs on the main thread after the plugins are loaded.
- **Derived**: plugin load comes before the game's main-thread start-up, so before this data load, and an entry detour or
  call patch written at `Load` is in place in time. Not run. The in-game gate that settles it: with `[Route] TopicSort=1`
  the first summary line after start-up must show `1 sorts` or more (more than one plugin active) - a patch that came too
  late writes no topic sort line at all (the summary is written only when a sort was counted).
- All three routes write nothing but code bytes, from the plugin's load, before the main thread reaches them; they are
  not "first use" patches. Another plugin that owns the same entry/site makes the byte check fail and the route is not
  installed (logged).

## TopicSort: `TESTopic::SortTopics` 0x0052F6D0 (class A)

- **Read** (bytes 0x0052F6D0 + decompile + tes4decomp TESTopic.cpp:1395): cdecl, one argument `BSSimpleList<TESTopic*>*`
  (0 = the data handler's list at [0x00B33A98] + 0x7C). n = nodes with an item; n - 1 passes, each over the nodes from the
  head up to the first node without an item; for neighbours `a`, `b`: swap items when `_mbsicmp(a+0x1C, b+0x1C) > 0`
  (a null name is replaced by the game's "" at 0x00A2F7EC). No early exit: (n-1)^2 comparisons (derived; 17.5 million for
  4182 topics). `_mbsicmp` = 0x009836C9, read: a wrapper that pushes a locale of 0 and calls `_mbsicmp_l` (the sort's call
  at 0x0052F745 targets it).
- **Callers, read** (call scan of .text): 0x0044F8F6 (the data load), 0x00666252 and 0x00669774 (PlayerCharacter, the
  save load; tes4decomp PlayerCharacter.cpp:3250, 3453, 3479 has three), 0x0066C6DB (`AddTopics` 0x0066C6A0, dialogue and
  the AddTopic command).
- **Derived (proof of identity)**: the swap is on a strict "above", so the game's sort is stable. With m the prefix of
  nodes with an item (m <= n) the n - 1 passes are at least the m - 1 a bubble sort needs: the prefix ends fully sorted,
  what follows the first empty node is untouched. A stable sort is unique for a total preorder, and the merge sort takes
  the right element only when the same call says "above 0". The test checks the merge sort against a model of the game's
  loops on 400 random lists (equal keys common, gaps inside) and on 4182 topics.
- **The comparison is the game's own `_mbsicmp`, called through its address**, so what it does with bytes above 127 under
  the game's locale is the game's. **Unverified**: that this comparison is a total preorder for every pair of strings in a
  multi-byte code page (for a single-byte one it folds byte by byte and is). Mode 3 compares the two orders on every sort.
- Cost (derived, not measured): 17.5 million `_mbsicmp` calls become at most 13 n = 54 000 (test bound) - 0.4 s on the
  Remastered build with `_stricmp` (ORPF's measure); `_mbsicmp` is heavier, so here it is at least that. **Unmeasured.**
- Gate: mode 3 on a load order with 2 or more plugins: `other orders 0` over start-up, the save load and some AddTopic;
  then mode 1 against mode 2: the summary's `ms in all` (a sort's time, the longest) before and after, same load order.

## OwnerScanHint: `TESTopic::GetOwnerTopic` 0x0052F690 (class A)

- **Read** (bytes + decompile + tes4decomp TESTopic.cpp:686): cdecl(info). Walk of the data handler's topic list (nodes
  {topic, next}, +0x7C, up to the first node without a topic); for each topic `GetInfoByID` 0x0052F5D0 (thiscall(topic;
  [info + 0xC] the form id, 0), `ret 8`, read) is asked and the topic returned when the info it finds is the info itself.
- **Read** (call scan): 15 call sites, among them 0x00530DEC in `TESTopicInfo::ClearData` 0x00530DB0 (tes4decomp
  TESTopicInfo.cpp:515; bytes `E8 9F E8 FF FF 83 C4 04 85 C0`). `ConstructObject` 0x0044DCF0 (callers 0x0044F21C,
  0x0045BFD7, 0x00461479, 0x004D14EE) runs `ClearData` then `InitializeData` on a form that is already loaded and not
  flagged 0x20 (tes4decomp TESDataHandler.cpp:1220), so each INFO override walks the topic list once.
- **What is built**: only that one call site is patched (a call patch, no entry detour): the hint is used only while
  `bLoadingFiles` (+0xCD7 of the instance at [0x00B33A98]) is set; any call outside the load drops the hint and runs the
  game's walk. Every other caller of the walk is untouched.
- **Derived (identity when an info is in at most one topic)**: then the walk's first match is the only match, so any topic
  that passes the game's per-topic test is the answer. Why an info is in at most one topic, read from the code: it enters a
  topic's array through `TESTopic::InsertInfo` 0x0052FD20 (tes4decomp TESTopic.cpp:1040) and a reloaded record goes first
  through `ClearData` (which removes it from its topic by this very function and `RemoveInfoFromTopic` 0x00530590) and
  `InitializeData` (0x00530560, slot index back to 0xFFFF). **Not proved over every path** (that would need every
  caller of `InsertInfo` and every way a topic's array is copied); mode 3 counts the calls where the hint holds the info and
  differs from the walk, which is the only case the route could change.
- **Unverified**: that no topic is freed during the load (the hint would then point to freed memory; the engine's pools do
  not unmap, and the per-topic test would read stale arrays). The code that frees a topic (`~TESTopic` 0x00530050) is
  reached from form deletion; its callers during `ConstructObjectList` were not traced. Outside the load the hint is dropped.
- Cost (derived): ORPF counted about 20 000 resets, 0.4 s on the Remastered build; the count here depends on the mod list's
  INFO overrides. **Unmeasured.**
- Gate: mode 3 with a big mod list: `other answers 0`, and the hint rate (`answered by the hint (x %)`) high; then mode 1
  against mode 2: `ms in all` of the summary line, same load order.

## FormCastCache: `FormComponentCollection::InitFormComponentArray` 0x00466E80 (class A)

- **Read** (bytes + decompile): thiscall, ECX = the collection (26 pointers, 0x68 bytes), one stack argument (`ret 4`).
  `memset(this, 0, 0x68)`; slot 0 = the form; slots 1..25 = `__RTDynamicCast` 0x009832E6 (form, 0, TESForm's type
  descriptor 0x00B02F9C, the target's, 0). The 25 targets (type descriptors read from the code): TESAIForm 0xB05D8C,
  TESAnimation 0xB05050, TESActorBaseData 0xB05D6C, TESAttackDamageForm 0xB05D48, TESAttributes 0xB05D2C,
  TESBipedModelForm 0xB036DC, TESContainer 0xB05D10, TESDescription 0xB03550, TESEnchantableForm 0xB03718, TESFullName
  0xB03298, TESHealthForm 0xB05CF4, TESTexture 0xB031D0, TESLeveledList 0xB05CD4, TESModel 0xB03304, TESProduceForm
  0xB05CB4, TESQualityForm 0xB05C94, TESRaceForm 0xB05C78, TESScriptableForm 0xB0331C, TESSpellList 0xB05C5C,
  TESUsesForm 0xB05C40, TESValueForm 0xB05C24, TESWeightForm 0xB0333C, TESSoundFile 0xB05C08, TESReactionForm 0xB05BE8,
  TESModelList 0xB05BCC (slot order 1..25 as in the decompile).
- **Callers, read**: 0x0046AD06, 0x0046AD17 (`TESForm::CopyAllComponents` 0x0046ACB0), 0x0046ADD7, 0x0046ADE1
  (`CompareAllComponents` 0x0046AD70), 0x0046B0FF (`InitializeDataAllComponents` 0x0046B090), 0x0046B1DF
  (`ClearDataAllComponents` 0x0046B170) - the last two skip SCPT, REFR, ACHR, ACRE, PGRD, LAND, PACK and CELL forms
  (tes4decomp TESForm.cpp:1440-1485), so each overridden non-reference form pays 2 x 25 casts in the data load.
- **Derived (why the results depend only on the vtable)**: `__RTDynamicCast` with a source of TESForm, VfDelta 0 and no
  reference cast finds the complete object through the complete-object locator before the vtable, searches its class
  hierarchy for the target and returns object + base offset (null when not a base or ambiguous). For bases reached without
  virtual inheritance that offset is a constant of the complete class.
- **Read, proof for this binary** (script `C:\Users\Nadi\.claude\jobs\d7595429\tmp\startup\rtti.py`, run with `python -I`
  over the exe): 1715 RTTI locators in .rdata (signature 0, a type descriptor named `.?A...`, a hierarchy descriptor with
  signature 0); 301 of them have TESForm among their bases; of those **none has the hierarchy attribute bit "virtual
  inheritance" (value 2)** (attributes seen: 5 = multiple + ambiguous in 218, 1 in 60, 0 in 23), **none has a constructor
  displacement (cdOffset) other than 0, and none of the 25 target classes or TESForm is a virtual base** (every base
  descriptor's PMD pdisp is -1). 86 of the 301 are at offset 0, the vtables a `TESForm*` points to; the other 215 are the
  component subobjects' vtables. Ambiguous (bit 4) hierarchies answer null for the ambiguous target every time, which is
  as constant as an offset.
- **What is built**: the first form of each vtable goes through the game's own function; its 25 results become offsets from
  the form (`FormCastCacheLogic.h` Shape) and serve every later form with that vtable. At run time a vtable is kept only if
  it, its locator (signature 0) and the locator's hierarchy descriptor lie inside the exe's image and the descriptor's
  attributes (+4) have no virtual-inheritance bit - so a class this proof did not cover (another plugin's form class,
  its vtable outside the image) is never cached. The table is 512 slots without a lock (claim by key, fill, publish).
- **Unverified**: that the vtable at the time of the call is the final one for every caller (a form under construction has
  a base class's vtable; it is a different key and gets its own entry, so this is only a concern for a form whose vtable
  changes between two calls with the same `this` - not seen in the callers above). Mode 3 compares all 26 slots on every
  call after the first of a vtable.
- Cost (derived, unmeasured): the game's function is 25 casts, each a walk of the class hierarchy (an MSVC 2005
  `__RTDynamicCast` is of the order of 100 ns, a **guess**); the cache is 26 stores after a hash probe. For N overridden
  forms 2 x N calls. Small unless N is in the tens of thousands.
- Gate: mode 3: `other slots 0`, `vtables learned` below 100, `left to the game` near 0; then mode 1 against mode 2:
  `ms in all` of the summary line over the start-up, same load order.
