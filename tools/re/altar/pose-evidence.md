# Rechecking the isolated cue and cell transition

**Measured.** Private evidence root at capture time was
`/tmp/altar-pose.orwPgVNK` on 2026-12-21. These trial numbers are
local to this directory. The earlier round-trip root has a different
numbering. See the [experiment](../../../knowledge/altar-hit.md#separating-the-visible-reaction-from-gameplay)
and [receiver instructions](README.md#separate-the-melee-pose).

## Pose controls

**Read.** 0x1447D9A0A reads the participant mesh at pawn+0x320.
0x143071921–0x143071954 and 0x143071DD0–0x143071DFD select the
active transform buffer via mesh+0x680 and +0x638 with stride 16,
then index 96-byte transforms. Root location is independent
(pawn+0x1A0, component+0x280, 0x14472F61D–0x14472F635).
**Measured.** The private sampler recorded 385 transforms on +0x320.
No second buffer was recorded from +0x748. For each event compare
the last sample before its submission tick to the largest joint
angle among samples strictly after it within 250 timer units.
Positions below are component units. These are functional observations
under debugger stops, not frame or latency measurements.

**Measured.** Pose trial 1, session 3983664315. No attack input,
source, or position command during the comparison. Five synthetic
accepted replies with loss 6.945 and identical outcome, different
swing IDs. In trials 1 and 2 only, the debugger took the attacker's
fall-through for marked events without changing any bytes. All five
target checks saw zero. Two unmarked controls peaked at 5.47° and
15.33°. Three marked events reached 0x144865960 with two listeners
each and no stop at 0x1447D9B77. Joint 10 turned 62.35°, 55.49°
and 58.03° respectively. PlayA0 and PlayFace1 show a bent upper
body and tilted head. The first face shot was missing. The first
two reactions faced away from the player, the third faced him.

**Measured.** Pose trial 2, session 201269532. Both genuine retail
contacts were isolated at 0x1448527DA. Native swing 1 expired,
swing 2 applied once at update 2022 and settled at 15 HP. The first
row below is the live acceptance. Four further events are synthetic
controls without swings. The split after the prologue omitted both
vocalization paths in all five cases. The listener-only cases also
omitted 0x144865AAB. The pawn-only cases skipped the listener loop.

| Route | Retail ticks | Peak joint angles |
|---|---|---|
| Pawn only | 15441204, 15446300, 15451398 | 4.55°, 6.85°, 6.69° |
| Listeners only | 15443698, 15448898 | 57.64°, 77.86° |

**Derived.** Trigger the target's bound animation listeners once for
an accepted ordinary melee cue. The general pawn event alone did not
produce the large deflection here. These first two trials do not distinguish individual
listeners or establish which clip plays. Trial 6 resolves the owner.

## Receiver revisions

**Measured.** Trial 3 rejected the late contact and accepted the second.
The private callback was submitted at 15758374. No listener stop.
The first version required the same Windows thread as the timer.
Trial 4 repeated a synthetic submission with this build. At 15941041
GameThread had TEB thread ID 460 versus timer 1360. Both listener
entries were present. Single stepping stalled the private run, the
duplicate wait expired, and the debugger was interrupted. No playback
inference from that run. **Derived.** The equality guard rejects this
thread arrangement. A submission counter cannot certify playback.

**Measured.** Trial 5 used the cross-thread ticket but required
both weak references to resolve with a cached pawn and active flag.
Trial 6 used the outer mesh owner and skipped expired slots, as in
58c860c. Only the private diagnostic added the AltarLive.cue writer
described in the README. Trials 2, 3, 5 and 6 used the same first-person
Vulkan binary as the earlier trial 3. Trial 3 needed a private quickload
when its first arrival stayed paused. The actual tests began only after
the new live binding. Trials 1 and 4 used synthetic data only. Do not
compare times under debugger stops.

## Transition controls

For the isolated retail return, start another clean private mirror
with the sampler enabled but no packets, input attacks or freeze.
Use the same disposable save and WeynonPrioryHouse setup. Toggle AI
off, enable 0001FC43 and position him at (351, 512, −147.744).
Allow gravity to settle. Attach only to this private child. Use
`coc ImperialDungeon01` (0001FBB9) then `coc WeynonPrioryHouse`
(000260DF). The initial save cell 000302F4 is a different room.
The requested cell and idle controller do not establish floor readiness.

Use passive hardware stops. At 0x144869741 record the pair entry in
RDX, timer at RSP+0x28 and component timer. At 0x146556268 record the
reference, entry, attacker, XMM1, +0x4B0 destination and process.
At 0x146883E6B match RBX to that process+0xD0, DIL to 8, XMM6 to
the new value. The latter covers only a new modifier. Trial 7 also
watched the player store 0x1465F7A70, filtered to negative changes.
Trials 8 and 9 instead observe the common AV call 0x1465A86C1 (RCX, EDX,
XMM2 and +0x5B8 destination), avoiding stops for ordinary player
regeneration. Recheck the independent timer samples after any stop.

**Measured.** Trial 7's first away wait mistakenly used the save
cell and was resumed manually after checking the actual cell. The
first two returns retained health. The third failed during detach
(see the knowledge file). Only the private timeout was terminated.
We did not submit a crash report. The private XML is required for the
crash check.

### The two detach failures

**Read.** 0x14665FED9 names Detach_Map_From_Persistant_World
(spelling in the image), 0x14665FF0C installs 0x1447058B0 and
0x144590DB8 calls the callback. 0x1447058BA–0x1447058EC can leave
RSI zero after lookup or type rejection. 0x144705941 passes RSI to
0x143322D50. This saves RCX in RBX and 0x143322D6F reads [RBX+0x20].
**Derived.** The crashing detach used a null receiver. **Unverified.**
Why the receiver was absent or whether the fall contributed. A
crash while unloading is separate evidence from a damage write.

**Measured.** Trial 8 also crashed with the same top three frames and
invalid address after a return with all three actors dropping. The
private crash reporter was closed with its timeout wrapper. Trial 9
added a check to the test driver before requesting another transition.
In ten consecutive samples the controller must be idle and the player
in the expected cell with −180 < Z < −50. In Weynon also require
the target linked with −180 < Z < −120. These ranges are specific
to the landing points in these two rooms. This is a lab stop
condition. It cannot certify collision or represent general gameplay.

**Measured.** Trial 9 reached two further player health calls.
The driver held in the dungeon after the second. The last sample
was in mode 2, reason 1038. The window was closed without issuing
another map command. Game processes ran only in private mirrors,
without deployment. Windows shutdown used the private timeout
wrappers where necessary. The only modified source checkout was
codex/altar-hit. Logs, images, crash records and executables stayed
local. The read-only shader-cache warnings remained.

**Measured.** With private inputs, the 58c860c and 051d84b changes
passed all 74 Python tests without skips, six C++ test programs,
Ruff lint and format on the 16 hit, loop, pose and fall Python files,
clang-tidy on HitSample, RoundTrip and Cue with tests, and six
warning-as-error Windows builds (Watch, Live, hit, loop, pose,
isolated cue). Both earlier manifests and regenerated replay plan
matched. The native harness binary was reused unchanged. No
performance or SteamVR test was run.

## Recheck

Set ALTAR_POSE, ALTAR_LOOP, ALTAR_EXE and the other original lab
paths as described in the README. Run the entire discovery suite
so the older controls and the transition checks run together.

**Measured.** All functional processes ran under the shared runs
lock, acquired after the shared exclusive gate. The gate was
released after acquisition. Each pair held the runs lock until
both processes exited. The retained local files are temporary.
SHA-256 below identifies the data and build actually used.
The file AB.dll was copied as AltarHit.dll for trials 1, 2 and
the transition controls. Trial 4 used trial 3's DLL. The later
relinks for build validation are distinct.

| Trial | Private file | SHA-256 |
|---|---|---|
| 1 | AltarLive.log | `ffae456b9a2fd252b314afd93f304e26650556592715938a2116f72942f8332f` |
| 1 | AltarLive.view | `c3c4f93e284b2f068acfe2aa140be47e4fa51d07f0505a1149696d60c21875b5` |
| 1 | AltarLive.bones | `60d9a05aa930df9d73e9d3504d73346313ea55b681d34b8124972710e739ee73` |
| 1 | events.txt | `9cf706b752c3f2ba6b33337b44b908eb38f3ffcf4e1db366f20bca0526db7fb5` |
| 1 | operations.jsonl | `c98a40fd786148edef12f2af29bdbd5c31ac293a598baa1d134dd824abc68256` |
| 1 | AltarHit.dll | `93c8aef9c8d3e22cfbabcfd2809232434f1fbec2ed79c96158d4fcfa3e8733b0` |
| 2 | AltarLive.log | `aad4f8bc30219fb7abf06fff4ec1349c1cab8cc5b19fce5c510a5949f0f3b51f` |
| 2 | AltarLive.view | `8a19597ae5d23f0dae432f1f77350305330d365ffe76493bcdadc48cd6dd2726` |
| 2 | AltarLive.bones | `7fb1c034d8ac6c4f4b19a1f0e1a6e339e46dc9bb21d505506221a5dc2e89f0a9` |
| 2 | events.txt | `c8e1758e57d790bcf4aa3b6cdb03cb4c1c5c5ba4076d8a648ca9d3641da3a0c5` |
| 2 | operations.jsonl | `7c292a4847cea7da2ebfcd74de8b23da93039f0fa8f60b3f1f7a006cede12fd9` |
| 2 | source/bin/AltarLoop.bin | `d79ddd3a36be27d5e875d51099ce22f4fd456ff30495cd02cb49e59d33b9c653` |
| 2 | source/bin/Harness.log | `1e32b5ab91c7f963d6e4b054d5523c2a1f8ad68b2c65141f0bda15fb409d509b` |
| 2 | source/bin/Oblivion | `18c12f7bdd110894bfd18a24529af6a365405e937e42ec22d96a943f6ff26e16` |
| 2 | AltarHit.dll | `93c8aef9c8d3e22cfbabcfd2809232434f1fbec2ed79c96158d4fcfa3e8733b0` |
| 3 | AltarLive.log | `e55707c68162e18d94304af1ca8a5e0234bfb270a89280f4576353334921953f` |
| 3 | AltarLive.view | `0fb6e79aa4d13bfed511877efb686b2edc5e1a965db2ad029a20f3a3071fefd8` |
| 3 | AltarLive.bones | `8d2274f4eef9399b5df1bb8aea1f56bf1a5571acbba1377628ee42579b2c7c4d` |
| 3 | events.txt | `345d525009d4535f75d59bd2a36ef674a41a2b03d189eb3c5b368a89e2082ab0` |
| 3 | operations.jsonl | `cbcf1b66095d91dd085f0624ba82eac5b3553edf440230fc57458b6387496e48` |
| 3 | source/bin/AltarLoop.bin | `ebeb6584cdb73d23f57cc3ba20b4eb03b46c02ead8597203aacce739f3fbbbe9` |
| 3 | source/bin/Harness.log | `6dffa0736ef82f8cfc453f2948cf208ba3157aa343ae32d3c1c541e162592fc1` |
| 3 | source/bin/Oblivion | `18c12f7bdd110894bfd18a24529af6a365405e937e42ec22d96a943f6ff26e16` |
| 3 | AltarHit.dll | `61a838cb5247103a0bc61afa5811a9d2c96ad69182e2418b0c093e2c7c987bd0` |
| 4 | AltarLive.log | `c16e27b062ef28349e8489fe5f911bff97d0f17cbedd89af65d9b2ddbe8991bc` |
| 4 | AltarLive.view | `52b2d299fc3f3ee46438c851378ec002448f6be9372fec845fed8701c522d579` |
| 4 | AltarLive.bones | `d591631be34af51d3e9649a9e9edf766899d7c96a04e8aef2d66f984a16b5239` |
| 4 | events.txt | `e1e5602e8a1aeb6060c7ef12d2f87498564983ffc01aafa652d72cd0724c0031` |
| 4 | operations.jsonl | `c0fece7cbe924519771a61df075d366332ebceea0792db4f5cc2e27502a36686` |
| 4 | AltarHit.dll | `61a838cb5247103a0bc61afa5811a9d2c96ad69182e2418b0c093e2c7c987bd0` |
| 5 | AltarLive.log | `bd8b9cf736c59daf736e3b87d855da378eb2d041701f3c73e8efcaa8b4883864` |
| 5 | AltarLive.view | `ce6fb0c9b0709f8fac17274c90bb4acf8b1aa6175187af5826cdcf7c29f7b424` |
| 5 | AltarLive.bones | `c14554963d8f1e5ffadb1b3be11cc06ca3008be30e9e7ab65aeb6cfb9e68b338` |
| 5 | events.txt | `20bcf01af15c292de58399903d7f990378e42fa4a4edb49a9904ceb335c883d6` |
| 5 | operations.jsonl | `63143dbdb5137969c0360292b1030f4f91ef20a1c7fb60f768b6320762ef7d63` |
| 5 | source/bin/AltarLoop.bin | `a2d720b6532230c50b29d1e5d926a136832c4e269a5fbe55e0a21798e222f201` |
| 5 | source/bin/Harness.log | `408ea1c43947875cb75ce4ab2e3a0369c52df6d75f91a544d5641dc0163ff95f` |
| 5 | source/bin/Oblivion | `18c12f7bdd110894bfd18a24529af6a365405e937e42ec22d96a943f6ff26e16` |
| 5 | AltarHit.dll | `b4d5fe4d9908b3ef5abd5ed6ccd6bde56352dab791deb21a98f38a5a9b31da76` |
| 6 | AltarLive.log | `8081d047f7a843bae39e901aff7beb31fb99c54157cc4afecf91767c8b84c9e9` |
| 6 | AltarLive.view | `4fee510c5ee2c0c3119507359884828b5dfbf03476951ab3174308e7334e6e8b` |
| 6 | AltarLive.bones | `449702779d0f400cb76dd24ad427f44051588d73ec321cffb6be37ea69bd34f7` |
| 6 | AltarLive.cue | `63d2cde6732aea15fcd8c0d261330370d541692b5badf05232ae93c3a0591843` |
| 6 | events.txt | `a77c5eeb4363703e7a7026d254f7fed77b242bed368fd95e50df7fef6a5b8bc4` |
| 6 | operations.jsonl | `3df982b9749dbafdd40b644e320d39b66b965b25d43110627a298b79f548e1b8` |
| 6 | source/bin/AltarLoop.bin | `a4148bf0bdddfae24d43f18e51208b364c67bba0c2dd2c8fee57a49b5631718e` |
| 6 | source/bin/Harness.log | `36b199b39bf3e50d8be336086d22b20e4a74c562b603a127034a6c996e5d5d35` |
| 6 | source/bin/Oblivion | `18c12f7bdd110894bfd18a24529af6a365405e937e42ec22d96a943f6ff26e16` |
| 6 | AltarHit.dll | `7eaad6331515d1922973cd0b39963f23324e0bc72973afbb73a2afacc640a2b9` |
| 7 | AltarLive.log | `7782a06c602324a234eeb2ea455dad5a43e29dd988aff798e36dd471b5b133ce` |
| 7 | AltarLive.view | `c7122aad5403efa33a0d478d88f4cc2946e50d2cb874dd671df1c9ef1f918bce` |
| 7 | events.txt | `8f0abc1479b4067a69c9d18a74a219330a9cc499b8833ae720328c5ef77d9067` |
| 7 | steps | `01aeb512708f6a5b4ec7c2308abf8f660b969cc59838b55da5dca4b2b16ec499` |
| 7 | CrashContext.runtime-xml | `7f2f8888cdd7a3786d75e407da2c1d4366b6672d943b41da93fcbdc8ff687ee0` |
| 7 | AltarHit.dll | `93c8aef9c8d3e22cfbabcfd2809232434f1fbec2ed79c96158d4fcfa3e8733b0` |
| 8 | AltarLive.log | `6d9250fc188c2b84bd2f15de5a83c25f9c3c4a3f70a70a638d9eb710fcf65496` |
| 8 | AltarLive.view | `c2a375e1bdea9eea356bb226042c9b775005deb4c5e2a591157e74a65344569e` |
| 8 | events.txt | `ca2031f274df2d46de7fdad3318a87c885b5031671aaa474b53a7edda209aeca` |
| 8 | steps | `534b49991b27cf9cf5029b180327eebdd5b33043e9d6d0993286dc5d0c03697d` |
| 8 | CrashContext.runtime-xml | `7cecc541960e24596b713354f42a0628c4176f3abe5d2c547934c01a0db63553` |
| 8 | AltarHit.dll | `93c8aef9c8d3e22cfbabcfd2809232434f1fbec2ed79c96158d4fcfa3e8733b0` |
| 9 | AltarLive.log | `e2b27f7508f30008c496cddcb99a5fd93d53e1b0ed5cca751f69404d9ca953ba` |
| 9 | AltarLive.view | `463f4628d78978a2cdc6959ad3e1993cf792f708854fb57fd9492c2290d2aa31` |
| 9 | events.txt | `085eac6fd9b5c55b0b661457caf381d6303e7c89b19ee0084b11aef0570d0d6e` |
| 9 | steps | `b3b0f5ccfb0565d66a940ab863a401eb0a2ebc7d6475dfe2e00474e4979bcb87` |
| 9 | AltarHit.dll | `93c8aef9c8d3e22cfbabcfd2809232434f1fbec2ed79c96158d4fcfa3e8733b0` |
