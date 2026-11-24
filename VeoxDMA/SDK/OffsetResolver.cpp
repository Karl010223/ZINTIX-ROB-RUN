#include "pch.h"
#include "OffsetResolver.h"
#include "RobRunSDK.h"
#include "Il2Cpp.h"
#include "DebugLog.h"

#include <cstdint>
#include <vector>

namespace OffsetResolver {
namespace {

// Ein Eintrag der Tabelle.  Die Feldnamen stehen als Kandidatenliste, weil
// IL2CPP Auto-Properties als "<Name>k__BackingField" ablegt und handgeschriebene
// Felder haeufig einen Unterstrich tragen.  Der erste Treffer gewinnt.
struct Entry {
    const char* klass;
    const char* candidates[4];
    std::uintptr_t* target;
};

const Entry kTable[] = {
    { "Game",                  { "<GameModel>k__BackingField" },        &rr::Game::GameModel },
    { "Game",                  { "_updaters" }, &rr::Game::ActiveUpdaters },

    { "GameModel",             { "_battleModel" },   &rr::GameModel::BattleModel },
    { "GameModel",             { "<GlobalModel>k__BackingField" },   &rr::GameModel::GlobalModel },

    { "RevealContainerModel",  { "_snapshot", "<Snapshot>k__BackingField" },                        &rr::RevealContainerModel::Snapshot },
    { "RevealContainerModel",  { "<Slot>k__BackingField", "_slot" },                                &rr::RevealContainerModel::Slot },
    { "RevealContainerModel",  { "<RevealingCount>k__BackingField", "_revealingCount" },            &rr::RevealContainerModel::RevealingCount },

    { "InventoryRevealModel",  { "_dictionary" },                                        &rr::InventoryRevealModel::Dictionary },

    { "GlobalModel",           { "<InventoryRevealModels>k__BackingField" },               &rr::GlobalModelFields::InventoryRevealModels },
    { "InventoryRevealModels", { "<Permanent>k__BackingField" },                           &rr::InventoryRevealModels::Permanent },
    { "InventoryRevealModels", { "<Temporary>k__BackingField" },                           &rr::InventoryRevealModels::Temporary },

    { "InventoryCellsRevealUpdater", { "_updaters" },                                               &rr::InventoryCellsRevealUpdater::Updaters },
    { "InventoryCellsRevealUpdater", { "_revealContainerModel" },                                   &rr::InventoryCellsRevealUpdater::RevealModel },
    { "InventoryCellsRevealUpdater", { "_viewDescriptions" },                                       &rr::InventoryCellsRevealUpdater::ViewDescriptions },

    { "InventoryCellsRevealSlotUpdater", { "_state" },                                              &rr::InventoryCellsRevealSlotUpdater::State },
    { "InventoryCellsRevealSlotUpdater", { "_scanDuration" },                                       &rr::InventoryCellsRevealSlotUpdater::ScanDuration },
    { "InventoryCellsRevealSlotUpdater", { "_shineDuration" },                                      &rr::InventoryCellsRevealSlotUpdater::ShineDuration },
    { "InventoryCellsRevealSlotUpdater", { "_iconRevealDuration" },                                 &rr::InventoryCellsRevealSlotUpdater::IconRevealDuration },
    { "InventoryCellsRevealSlotUpdater", { "_scanEndTime" },                                        &rr::InventoryCellsRevealSlotUpdater::ScanEndTime },
    { "InventoryCellsRevealSlotUpdater", { "_shineEndTime" },                                       &rr::InventoryCellsRevealSlotUpdater::ShineEndTime },
    { "InventoryCellsRevealSlotUpdater", { "_iconRevealEndTime" },                                  &rr::InventoryCellsRevealSlotUpdater::IconRevealEndTime },

    { "InventoryRevealViewDescriptions", { "<TimeToOneCellBorder>k__BackingField" },                &rr::InventoryRevealViewDescriptions_::TimeToOneCellBorder },
};

} // namespace

int Resolve()
{
    int resolved = 0, differed = 0, missing = 0;
    // Der erste Aufruf von FindClassByName fuer einen noch unbekannten Namen
    // laeuft die Klassentabelle durch und liest dabei jeden Klassennamen nach.
    // Danach sind Name und Klasse gecacht, die uebrigen Nachschlaege sind also
    // billig -- aber der erste kann spuerbar dauern, und das soll messbar sein
    // statt vermutet.  Laeuft auf dem Attach-Thread, blockiert also nicht die
    // Darstellung.
    const std::uint64_t startMs = GetTickCount64();

    for (const Entry& e : kTable) {
        const std::uintptr_t klass = Il2Cpp::FindClassByName(e.klass);
        if (!klass) {
            ++missing;
            DLOG("Offsets: Klasse %s nicht gefunden -- %s behaelt 0x%llx",
                 e.klass, "Feld", (unsigned long long)*e.target);
            continue;
        }

        bool hit = false;
        for (const char* name : e.candidates) {
            if (!name) break;
            Il2Cpp::Field f{};
            if (!Il2Cpp::FindField(klass, name, f)) continue;
            // Offset 0 kommt bei offenen generischen Typen vor und ist fuer
            // Instanzfelder nie plausibel -- dann lieber die Konstante.
            if (f.offset <= 0 || f.offset > 0x4000) break;
            const std::uintptr_t found = static_cast<std::uintptr_t>(f.offset);
            if (found != *e.target) {
                ++differed;
                DLOG("Offsets: %s.%s 0x%llx -> 0x%llx (Konstante war veraltet)",
                     e.klass, name, (unsigned long long)*e.target,
                     (unsigned long long)found);
                *e.target = found;
            }
            ++resolved;
            hit = true;
            break;
        }
        if (!hit) {
            ++missing;
            DLOG("Offsets: %s -- kein Feldname passte, behalte 0x%llx",
                 e.klass, (unsigned long long)*e.target);
        }
    }

    DLOG("Offsets: %d von %d per Name aufgeloest, %d davon wichen von der "
         "Konstante ab, %d nicht aufloesbar (%llu ms)",
         resolved, (int)(sizeof(kTable) / sizeof(kTable[0])), differed, missing,
         (unsigned long long)(GetTickCount64() - startMs));
    return differed;
}

} // namespace OffsetResolver
