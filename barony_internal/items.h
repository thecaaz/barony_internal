#pragma once
#include "pch.h"

// Item names and data from the game's own files (items/items.json, lang/item_names.json).
namespace items {

enum class Category { Unknown, Weapon, Armor, Amulet, Ring, Potion, Scroll, Spellbook, MagicStaff, Gem, Tool, Food, Book, Thrown, Other };

bool load();

// "iron sword" (the true name, even for unidentified items); "item #123" if unknown.
const char* name(int type);
Category category(int type);
int value(int type); // gold value

} // namespace items
