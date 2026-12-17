// combo/rando/ExcludedItems.h
// ComboShip: Excluded Items — items the player takes out of the item pools (the combined randomizer menu's "Excluded
// Items"). Junk takes their place, and logic plays without them: the fill never owns them, so a seed that can't be
// finished without one fails to generate, naming the excluded items. Only pool items are affected: an item placed
// outside the pool (on its vanilla check, or a starting item) stays.
//
// Stored as two string CVars, JSON arrays of each game's pool item names (as the dumps name them). soh.dll copies
// them into its dump ("comboExcludedItems": { "oot": [...], "mm": [...] }), which is how the fill gets them (the
// launcher has no CVar access).
#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace ComboRando {

inline constexpr const char* kExcludedItemsOotCVar = "gCombo.Rando.ExcludedItems.Oot";
inline constexpr const char* kExcludedItemsMmCVar = "gCombo.Rando.ExcludedItems.Mm";

// A CVar's JSON array of names (empty on anything malformed).
inline std::vector<std::string> ExcludedItemsParse(const char* json) {
    std::vector<std::string> out;
    try {
        auto a = nlohmann::json::parse(json ? json : "[]");
        if (a.is_array())
            for (const auto& n : a)
                if (n.is_string() && !n.get<std::string>().empty())
                    out.push_back(n.get<std::string>());
    } catch (...) {}
    return out;
}

inline std::string ExcludedItemsSerialize(const std::vector<std::string>& names) {
    return nlohmann::json(names).dump();
}

} // namespace ComboRando
