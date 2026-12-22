// Included only by the private Linux FpsUnlock.cpp, before HarnessTick.
#include "Guard.h"
#include "Harm.h"
#include "Swing.h"
#include "Oblivion/AI/BaseProcess.h"
#include "Oblivion/AI/CombatController.h"
#include "TESShared/TESObjectCELL.h"
#include "TESShared/TESObjectWEAP.h"
#include "TESShared/CombatFormulas.h"
#include "TESShared/TESContainer.h"
#include "TESShared/InventoryChanges.h"
#include "TESShared/TESAnimGroup.h"
#include "TESShared/BSAnimGroupSequence.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace altar { namespace loop {
// The game's own hit, past the wrapper at the end of this file.
void strike(Actor* a, bool useAnimMult, ArrowProjectile* arrow, Actor* victim)
    asm("__real__ZN5Actor14AttackHandlingEbP15ArrowProjectilePS_");
bool setBlock(Actor* a, bool up) asm("_ZN5Actor8SetBlockEb"); // Protected there. Test driver only.

struct Slot {
    Word command;
    Key key;
    Pose from, to;
    Word done, tick, count, heading;
    Reply reply;
    Pose player, target, control;
    float reach;
    Word facing, action, tid;
};
static_assert(sizeof(Slot) == 212 && offsetof(Slot, done) == 72, "Loop slot");
struct Wire { Word tag, run; Slot rows[128]; };

static Wire* connect()
{
    auto* f = fopen("AltarLoop.bin", "r+b");
    if (!f) return nullptr;
    struct stat s {};
    void* memory = MAP_FAILED;
    if (fstat(fileno(f), &s) == 0 && s.st_size == sizeof(Wire))
        memory = mmap(nullptr, sizeof(Wire), PROT_READ | PROT_WRITE, MAP_SHARED, fileno(f), 0);
    fclose(f);
    if (memory == MAP_FAILED) return nullptr;
    auto* w = static_cast<Wire*>(memory);
    return w->tag == 0x48495431 && w->run ? w : nullptr;
}

static Actor* lookup(Word id)
{
    auto* form = TESForm::GetFormByNumericID(id);
    return form && form->GetFormType() == ACHR_ID && form->GetFormID() == id
        ? static_cast<Actor*>(form) : nullptr;
}

static bool available(Actor* a)
{
    return a && !a->GetDeleted() && !a->GetDisabled() && a->GetCurrentAIProcess() &&
        a->GetCurrentAIProcess()->GetProcessLevel() == 0 && a->Get3D() && !a->IsDead(false);
}

static Pose readPose(Actor* a)
{
    if (!available(a)) return {};
    const auto& p = a->GetLocationOnReference();
    return { a->GetActorFloatValue(ActorValue::HEALTH), p.x, p.y, p.z };
}

static stream::Stand readStand(Actor* a)
{
    return { readPose(a), available(a) ? a->GetHeading() : 0 };
}

struct Instance {
    Actor* actor = nullptr;
    const void *process = nullptr, *model = nullptr;
    Word serial = 0;
    bool refresh(Actor* next) {
        const void* p = next ? next->GetCurrentAIProcess() : nullptr;
        const void* m = next ? next->Get3D() : nullptr;
        if (actor == next && process == p && model == m) return false;
        actor = next;
        process = p;
        model = m;
        if (next) ++serial;
        return true;
    }
};

struct Source {
    Authority authority;
    Instance player, target;
    TESObjectCELL* cell = nullptr;
    Word epoch = 0, index = 0, count = 0, applied = 0;
    Settle settle;
    float loss = 0;
    stream::History past;
    bool followed = false, walking = false;
    swing::Attacks attacks;
    swing::Judge judge;
    harm::Wounds wounds;
    guard::Parries mine, his;
    bool covering = false, shielding = false;
    Word asked = 0;
    Word clock = 0;

    void retire() {
        authority.retire();
        past.clear();
        judge.clear();
        walking = false;
        player.refresh(nullptr);
        target.refresh(nullptr);
        cell = nullptr;
    }

    World refresh(Word session) {
        if (!pPlayer || Interface::GetLoadingMenuVisible() || Interface::GetMenuMode()) {
            retire();
            return {};
        }
        auto* room = pPlayer->GetParentCell();
        if (!room || room->GetFormID() != roomId || pPlayer->GetFormID() != playerId) {
            retire();
            return {};
        }
        if (cell != room) {
            retire();
            cell = room;
            ++epoch;
        }
        auto* npc = lookup(npcId);
        if (!available(npc) || npc->GetParentCell() != room || !npc->GetObjectReference() ||
            npc->GetObjectReference()->GetFormID() != 0x25200) npc = nullptr;
        const bool changed = player.refresh(available(pPlayer) ? pPlayer : nullptr);
        if (target.refresh(npc) || changed) {
            authority.retire();
            past.clear();
            judge.clear();
        }
        return { session, roomId, epoch, playerId, player.actor ? player.serial : 0,
            npcId, npc ? target.serial : 0 };
    }

    stream::Act attack(Actor* a) {
        if (!available(a)) return attacks.observe(false, 0, false);
        auto* sequence = a->GetCurrentAIProcess()->GetAnimActionAnimSeq();
        auto* group = sequence ? sequence->GetAnimGroup() : nullptr;
        return attacks.observe(a->GetAnimAction() == ANIM_ACTION_ATTACK, group ? group->GetType() : 0,
            a->IsWeaponDrawn());
    }

    // Viblivion's own hit moment of the target. True keeps it back until Remastered has reported.
    bool keeps(Actor* a, bool useAnimMult) {
        if (!a || a != target.actor) return false;
        attacks.landed();
        const bool kept = judge.hold(attacks.serial(), clock, useAnimMult);
        char line[80];
        snprintf(line, sizeof(line), "Altar blow %u at %u %s", attacks.serial(), clock, kept ? "kept" : "alone");
        HarnessLog(line);
        return kept;
    }

    // What a's guard would stop of b's blow, asked just before with the numbers AttackHandling uses.
    static float cover(Actor* a, Actor* b) {
        auto* process = a->GetCurrentAIProcess();
        const bool shield = process->GetCurrentShield(true), weapon = process->GetCurrentWeapon(true);
        const bool hands = !shield && !weapon;
        if (hands && b->GetCurrentAIProcess()->GetCurrentWeapon(true)) return 0;
        return CombatFormulas::CalcBlock(a->GetActorValue(ActorValue::BLOCK), a->GetActorValue(ActorValue::LUCK),
            a->GetFatiguePercentage(), !shield && weapon, hands);
    }

    // One blow by the game's own function, and whether it ended on the other one's guard.
    static void exchange(Actor* a, Actor* b, bool useAnimMult, Actor* victim, guard::Parries& parries) {
        const bool up = available(a) && available(b) && b->GetBlocked();
        const float part = up ? cover(b, a) : 0, before = readPose(b).hp;
        strike(a, useAnimMult, nullptr, victim);
        if (!up) return;
        // Only a guard throws the attacker back in there. A block with a counter blow starts group 29 instead.
        const bool recoil = a->GetAnimAction() == ANIM_ACTION_RECOIL;
        auto* sequence = b->GetCurrentAIProcess() ? b->GetCurrentAIProcess()->GetAnimActionAnimSeq() : nullptr;
        auto* group = sequence ? sequence->GetAnimGroup() : nullptr;
        const bool counter = b->GetAnimAction() == ANIM_ACTION_ATTACK && group && group->GetType() == ANIM_GROUP_BLOCK_ATTACK;
        if (!recoil && !counter) return;
        parries.took(part, before, readPose(b).hp, recoil);
        char line[128];
        snprintf(line, sizeof(line), "Altar parry by %08x number %u part %.6f loss %.6f recoil %d", b->GetFormID(),
            parries.state().hits, part, parries.state().loss, recoil);
        HarnessLog(line);
    }

    // The target's blow as Viblivion carries it out. What it cost the player is shown over there.
    void land(bool useAnimMult, Actor* victim) {
        const float before = readPose(player.actor).hp;
        exchange(target.actor, player.actor, useAnimMult, victim, mine);
        wounds.took(before, readPose(player.actor).hp);
    }
    bool owns(Actor* a) const { return a && a == target.actor; }

    // The numbers of HUDMainMenu's health bar.
    float bar() const {
        if (!player.actor) return 0;
        const float extra = pPlayer->GetModifier(PlayerCharacter::MAGIC, ActorValue::HEALTH);
        return harm::part(static_cast<float>(pPlayer->GetActorValue(ActorValue::HEALTH)),
            pPlayer->GetBaseActorValue(ActorValue::HEALTH) + (extra > 0 ? extra : 0));
    }

    void settleBlow(World world, Word now) {
        static const int in = open("AltarBlow.bin", O_RDONLY | O_CLOEXEC);
        swing::Note note {};
        if (in >= 0 && pread(in, &note, sizeof(note), 0) == sizeof(note)) judge.hear(note, world, now);
        const auto call = judge.poll(now);
        if (call != swing::Call::contact && call != swing::Call::miss) return;
        const auto& n = judge.contact();
        const auto before = readPose(player.actor);
        const bool close = call == swing::Call::contact && past.saw(now, n.to, n.from);
        const bool lands = close && faces(target.actor, player.actor);
        if (lands) land(judge.heavy(), player.actor);
        char line[128];
        snprintf(line, sizeof(line), "Altar blow %u settled at %u contact %d close %d lands %d HP %.6f -> %.6f",
            judge.settled(), now, call == swing::Call::contact, close, lands, before.hp, readPose(player.actor).hp);
        HarnessLog(line);
    }

    static float reachOf(Actor* a) {
        auto* item = a->GetCurrentAIProcess()->GetCurrentWeapon(true);
        auto* weapon = item ? dynamic_cast<TESObjectWEAP*>(item->GetContainerObject()) : nullptr;
        return (weapon ? CombatFormulas::CalcWeaponReach(weapon->GetData()->fReach) : a->GetReach()) * a->GetScale();
    }
    static bool faces(Actor* a, Actor* b) {
        return available(a) && available(b) && CombatController::GetFacingTarget(a, reachOf(a)) == b;
    }

    // Every update, whether or not a command waits.
    void publish(World world, Word now) {
        static const int out = open("AltarPose.bin", O_WRONLY | O_CLOEXEC);
        auto a = readStand(player.actor), b = readStand(target.actor);
        if (world.valid()) {
            timespec t {};
            clock_gettime(CLOCK_MONOTONIC, &t);
            past.add(now, a.at, b.at, t.tv_sec * 1000ull + t.tv_nsec / 1000000);
            a.pace = past.pace(true);
            b.pace = past.pace(false);
        }
        const auto act = attack(target.actor);
        const auto frame = stream::seal({ world.valid() ? world : World {}, now, a, b, act, wounds.state(bar()), guards(), 0 });
        if (out >= 0 && pwrite(out, &frame, sizeof(frame), 0) != sizeof(frame)) HarnessLog("Altar stream failed");
    }

    stream::Guard guards() const {
        const auto up = [](Actor* a) { return available(a) && a->GetBlocked(); };
        return { guard::raised(up(player.actor), up(target.actor)), mine.state(), his.state() };
    }

    // Test driver: the player holds the game's own block key, the target is told to keep its guard up.
    void ward() {
        if (covering && available(player.actor)) {
            // Without a shield the game blocks only with a drawn weapon.
            const bool drawn = player.actor->IsWeaponDrawn();
            if (drawn || clock - asked > 90) {
                if (!drawn) asked = clock;
                port::InputVirtualKey(
                    appMain->GetControls()->GetControl(drawn ? UACTN_BLOCK : UACTN_RDYITEM, DEVICE_KEYBOARD));
            }
        }
        if (shielding && available(target.actor) && !target.actor->GetBlocked()) setBlock(target.actor, true);
    }

    // Test driver: the player walks up to the target with the game's own forward key.
    void walk() {
        const auto from = readPose(player.actor), to = readPose(target.actor);
        if (!walking || !live(from) || !live(to)) return;
        const float x = to.x - from.x, y = to.y - from.y;
        player.actor->SetHeading(atan2f(x, y));
        if (x * x + y * y > 105 * 105)
            port::InputVirtualKey(appMain->GetControls()->GetControl(UACTN_FORWARD, DEVICE_KEYBOARD));
    }

    bool validate(Slot& r, Word now) {
        auto* a = player.actor;
        auto* b = target.actor;
        if (!a || !b || !past.saw(now, r.from, r.to)) return false;
        r.reach = reachOf(a);
        auto* selected = CombatController::GetFacingTarget(a, r.reach);
        r.facing = selected ? selected->GetFormID() : 0;
        return selected == b && !b->GetExtra()->GetGhost();
    }

    bool resolve(Slot& r, World world, Word now) {
        if (applied) {
            const auto pose = readPose(target.actor);
            // A presentation that follows needs no final place, and a walking target never has one.
            if (world == r.key.world && !followed && !settle.ready(now, pose)) {
                if (now - applied == 6) rhi::RequestScreenshot("SourceMotion.png");
                if (now - applied == 18) rhi::RequestScreenshot("SourceMoving.png");
                return false;
            }
            applied = 0;
            authority.finish(r.key, world, pose, loss, followed || settle.stable());
        } else {
            auto* saved = authority.saved(r.key);
            const bool check = saved && saved->status == Status::armed && world == r.key.world;
            const auto outcome = authority.report(r.key, world, now, check && validate(r, now));
            if (outcome == Status::apply) {
                ++count;
                const auto before = readPose(target.actor);
                exchange(player.actor, target.actor, false, target.actor, his);
                const auto impact = readPose(target.actor);
                loss = before.hp - impact.hp;
                applied = now;
                settle.start(now, impact);
                char line[128];
                snprintf(line, sizeof(line), "Altar swing %u applied at %u HP %.6f -> %.6f",
                    r.key.swing, now, before.hp, impact.hp);
                HarnessLog(line);
                rhi::RequestScreenshot("SourceImpact.png");
                return false;
            }
        }
        if (const auto* saved = authority.saved(r.key)) r.reply = *saved;
        return true;
    }

    void control(Word op) {
        const char* text = nullptr;
        switch (op) {
        case 4: text = "player.setangle z 160"; break;
        case 5: text = "player.setangle z 77"; break;
        case 6: retire(); text = "coc ImperialDungeon01"; break;
        case 7: retire(); text = "coc WeynonPrioryHouse"; break;
        case 8: HarnessQuit(); return;
        case 9: text = "\"0001FC43\".setpos x 397"; break;
        case 10: text = "player.setangle z 340"; break;
        case 11: text = "\"0001FC43\".setpos y 635"; break;
        case 12: text = "\"0001FC43\".setpos x 348"; break;
        case 13: text = "\"0001FC43\".setpos y 510"; break;
        case 14: text = "player.setpos z 1500"; break;
        case 15: walking = true; return;
        case 16: walking = false; return;
        case 17: followed = true; return;
        case 18: run("\"0001FC43\".setrestrained 0"); text = "\"0001FC43\".startcombat player"; break;
        case 20: covering = true; return;
        case 21: covering = false; return;
        case 22: shielding = true; return;
        case 23:
            shielding = false;
            if (available(target.actor)) setBlock(target.actor, false);
            return;
        case 19: run("\"0001FC43\".stopcombat"); text = "\"0001FC43\".setrestrained 1"; break;
        default: return;
        }
        run(text);
    }

    static void run(const char* text) {
        if (!s_pHarnessCompiler) s_pHarnessCompiler = new ScriptCompiler;
        Script command;
        command.SetTemporary();
        command.SetText(text);
        command.CompileAndRun(s_pHarnessCompiler, SYSTEM_WINDOW_COMPILER, 0);
    }

    void tick(Wire& w, Word now) {
        clock = now;
        const auto world = refresh(w.run);
        settleBlow(world, now);
        publish(world, now);
        walk();
        ward();
        if (index >= 128) return;
        Slot& r = w.rows[index];
        const Word op = __atomic_load_n(&r.command, __ATOMIC_ACQUIRE);
        if (!op) return;
        if (op == 2) {
            r.reply.key = authority.begin(world, now);
            if (r.reply.key.swing) r.reply.status = Status::armed;
        } else if (op == 3) {
            if (!resolve(r, world, now)) return;
        } else if (op > 3) {
            control(op);
        }
        if (op == 1) r.reply.key.world = world;
        r.tick = now;
        r.count = count;
        r.heading = pPlayer ? static_cast<Word>(pPlayer->GetHeading() * 57.29578f + 360.5f) % 360 : 0;
        r.player = readPose(player.actor);
        r.target = readPose(target.actor);
        r.control = readPose(lookup(0x1cb97));
        r.action = target.actor ? static_cast<Word>(target.actor->GetAnimAction()) : 0;
        r.tid = static_cast<Word>(gettid());
        if (world.valid() && op <= 3) {
            char name[48];
            snprintf(name, sizeof(name), "Source%03u.png", index);
            rhi::RequestScreenshot(name);
        }
        ++index;
        __atomic_store_n(&r.done, index, __ATOMIC_RELEASE);
    }
};

static Source source;
static void update()
{
    static Wire* wire = connect();
    static Word tick = 0;
    if (wire) source.tick(*wire, ++tick);
}

// Every virtual call arrives here, linked with --wrap. Only the target's own melee hit can be kept.
void wrapped(Actor* a, bool useAnimMult, ArrowProjectile* arrow, Actor* victim)
    asm("__wrap__ZN5Actor14AttackHandlingEbP15ArrowProjectilePS_");
void wrapped(Actor* a, bool useAnimMult, ArrowProjectile* arrow, Actor* victim)
{
    if (arrow || victim || !source.owns(a)) strike(a, useAnimMult, arrow, victim);
    else if (!source.keeps(a, useAnimMult)) source.land(useAnimMult, nullptr);
}
} }
