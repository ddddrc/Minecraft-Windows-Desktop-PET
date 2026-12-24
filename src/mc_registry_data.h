



#pragma once
#include "registry.h"

namespace mcdata {

inline const mc::BlockProps kBlocks[] = {
    
    { 0, "grass_block", 0.6f, 0.6f, false, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 1, "stone", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 2, "dirt", 0.5f, 0.5f, false, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 3, "cobblestone", 2.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 4, "oak_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 5, "spruce_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 6, "birch_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 7, "jungle_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 8, "acacia_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 9, "dark_oak_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 10, "mangrove_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 11, "cherry_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 12, "bamboo_planks", 2.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 13, "bricks", 2.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 14, "stone_bricks", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 15, "granite", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 16, "diorite", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 17, "andesite", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 18, "deepslate", 3.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 19, "cobbled_deepslate", 3.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 20, "deepslate_bricks", 3.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 21, "deepslate_tiles", 3.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 22, "sand", 0.5f, 0.5f, false, 0, false, true, false, false, true, BlockUse::None, 4, 0 },
    
    { 23, "red_sand", 0.5f, 0.5f, false, 0, false, true, false, false, true, BlockUse::None, 4, 0 },
    
    { 24, "sandstone", 0.8f, 0.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 25, "red_sandstone", 0.8f, 0.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 26, "gravel", 0.6f, 0.6f, false, 0, false, true, false, false, true, BlockUse::None, 4, 0 },
    
    { 27, "clay", 0.6f, 0.6f, false, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 28, "mud", 0.5f, 0.5f, false, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 29, "packed_mud", 1.0f, 3.0f, false, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 30, "mud_bricks", 1.5f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 31, "obsidian", 50.0f, 1200.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 3 },
    
    { 32, "bedrock", -1.0f, 3600000.0f, false, 0, false, false, false, false, false, BlockUse::None, 0, 0 },
    
    { 33, "netherrack", 0.4f, 0.4f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 34, "nether_bricks", 2.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 35, "red_nether_bricks", 2.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 36, "blackstone", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 37, "basalt", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 38, "end_stone", 3.0f, 9.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 39, "end_stone_bricks", 3.0f, 9.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 40, "purpur_block", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 41, "quartz_block", 0.8f, 0.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 42, "prismarine", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 43, "dark_prismarine", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 44, "copper_block", 3.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 1 },
    
    { 45, "coal_block", 5.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 46, "iron_block", 5.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 1 },
    
    { 47, "gold_block", 3.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 48, "diamond_block", 5.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 49, "emerald_block", 5.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 50, "lapis_block", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 1 },
    
    { 51, "redstone_block", 5.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 52, "coal_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 53, "iron_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 1 },
    
    { 54, "copper_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 1 },
    
    { 55, "gold_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 56, "redstone_ore", 3.0f, 3.0f, true, 9, true, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 57, "lapis_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 1 },
    
    { 58, "diamond_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 59, "emerald_ore", 3.0f, 3.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 2 },
    
    { 60, "tuff", 1.5f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 61, "calcite", 0.75f, 0.75f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 62, "dripstone_block", 1.5f, 1.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 63, "smooth_stone", 2.0f, 6.0f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 64, "moss_block", 0.1f, 0.1f, false, 0, false, false, false, false, true, BlockUse::None, 8, 0 },
    
    { 65, "hay_block", 0.5f, 0.5f, false, 0, false, false, false, false, true, BlockUse::None, 8, 0 },
    
    { 66, "melon", 1.0f, 1.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 67, "pumpkin", 1.0f, 1.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 68, "snow_block", 0.2f, 0.2f, true, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 69, "blue_ice", 2.8f, 2.8f, false, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 70, "packed_ice", 0.5f, 0.5f, false, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 71, "magma_block", 0.5f, 0.5f, true, 3, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 72, "glowstone", 0.3f, 0.3f, false, 15, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 73, "sea_lantern", 0.3f, 0.3f, false, 15, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 74, "shroomlight", 1.0f, 1.0f, false, 15, false, false, false, false, true, BlockUse::None, 8, 0 },
    
    { 75, "white_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 76, "orange_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 77, "magenta_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 78, "light_blue_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 79, "yellow_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 80, "lime_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 81, "pink_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 82, "gray_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 83, "light_gray_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 84, "cyan_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 85, "purple_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 86, "blue_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 87, "brown_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 88, "green_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 89, "red_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 90, "black_wool", 0.8f, 0.8f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 91, "white_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 92, "orange_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 93, "magenta_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 94, "light_blue_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 95, "yellow_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 96, "lime_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 97, "pink_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 98, "gray_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 99, "light_gray_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 100, "cyan_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 101, "purple_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 102, "blue_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 103, "brown_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 104, "green_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 105, "red_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 106, "black_concrete", 1.8f, 1.8f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 107, "white_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 108, "orange_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 109, "magenta_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 110, "light_blue_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 111, "yellow_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 112, "lime_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 113, "pink_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 114, "gray_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 115, "light_gray_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 116, "cyan_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 117, "purple_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 118, "blue_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 119, "brown_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 120, "green_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 121, "red_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 122, "black_terracotta", 1.25f, 4.2f, true, 0, false, false, false, false, true, BlockUse::None, 1, 0 },
    
    { 123, "crafting_table", 2.5f, 2.5f, false, 0, false, false, false, false, true, BlockUse::CraftingTable, 2, 0 },
    
    { 124, "furnace", 3.5f, 3.5f, true, 13, true, false, false, false, true, BlockUse::Furnace, 1, 0 },
    
    { 125, "bookshelf", 1.5f, 1.5f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 126, "tnt", 0.0f, 0.0f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 127, "farmland", 0.6f, 0.6f, false, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 128, "dirt_path", 0.65f, 0.65f, false, 0, false, false, false, false, true, BlockUse::None, 4, 0 },
    
    { 129, "oak_log", 2.0f, 2.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 130, "stripped_oak_log", 2.0f, 2.0f, false, 0, false, false, false, false, true, BlockUse::None, 2, 0 },
    
    { 131, "red_bed", 0.2f, 0.2f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 132, "red_bed", 0.2f, 0.2f, false, 0, false, false, false, false, true, BlockUse::None, 0, 0 },
    
    { 133, "torch", 0.0f, 0.0f, false, 14, false, false, false, true, true, BlockUse::None, 0, 0 },
};
inline constexpr int kBlockCount = 134;

inline const mc::ItemProps kItems[] = {
    
    { 0, "grass_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1, "stone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2, "dirt", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 3, "cobblestone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 4, "oak_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 5, "spruce_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 6, "birch_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 7, "jungle_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 8, "acacia_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 9, "dark_oak_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 10, "mangrove_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 11, "cherry_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 12, "bamboo_planks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 13, "bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 14, "stone_bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 15, "granite", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 16, "diorite", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 17, "andesite", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 18, "deepslate", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 19, "cobbled_deepslate", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 20, "deepslate_bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 21, "deepslate_tiles", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 22, "sand", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 23, "red_sand", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 24, "sandstone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 25, "red_sandstone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 26, "gravel", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 27, "clay", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 28, "mud", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 29, "packed_mud", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 30, "mud_bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 31, "obsidian", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 32, "bedrock", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 33, "netherrack", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 34, "nether_bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 35, "red_nether_bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 36, "blackstone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 37, "basalt", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 38, "end_stone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 39, "end_stone_bricks", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 40, "purpur_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 41, "quartz_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 42, "prismarine", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 43, "dark_prismarine", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 44, "copper_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 45, "coal_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 16000 },
    
    { 46, "iron_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 47, "gold_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 48, "diamond_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 49, "emerald_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 50, "lapis_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 51, "redstone_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 52, "coal_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 53, "iron_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 54, "copper_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 55, "gold_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 56, "redstone_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 57, "lapis_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 58, "diamond_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 59, "emerald_ore", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 60, "tuff", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 61, "calcite", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 62, "dripstone_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 63, "smooth_stone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 64, "moss_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 65, "hay_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 66, "melon", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 67, "pumpkin", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 68, "snow_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 69, "blue_ice", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 70, "packed_ice", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 71, "magma_block", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 72, "glowstone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 73, "sea_lantern", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 74, "shroomlight", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 75, "white_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 76, "orange_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 77, "magenta_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 78, "light_blue_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 79, "yellow_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 80, "lime_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 81, "pink_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 82, "gray_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 83, "light_gray_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 84, "cyan_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 85, "purple_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 86, "blue_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 87, "brown_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 88, "green_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 89, "red_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 90, "black_wool", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 91, "white_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 92, "orange_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 93, "magenta_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 94, "light_blue_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 95, "yellow_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 96, "lime_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 97, "pink_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 98, "gray_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 99, "light_gray_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 100, "cyan_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 101, "purple_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 102, "blue_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 103, "brown_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 104, "green_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 105, "red_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 106, "black_concrete", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 107, "white_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 108, "orange_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 109, "magenta_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 110, "light_blue_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 111, "yellow_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 112, "lime_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 113, "pink_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 114, "gray_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 115, "light_gray_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 116, "cyan_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 117, "purple_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 118, "blue_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 119, "brown_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 120, "green_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 121, "red_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 122, "black_terracotta", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 123, "crafting_table", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 124, "furnace", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 125, "bookshelf", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 126, "tnt", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 127, "farmland", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 128, "dirt_path", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 129, "oak_log", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 130, "stripped_oak_log", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 131, "red_bed", 1, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 133, "torch", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1000, "wooden_shovel", 1, 59, ToolClass::Shovel, 0, 2.0f, 1.5f, 0, 0.0f, false, 32, 200 },
    
    { 1001, "wooden_pickaxe", 1, 59, ToolClass::Pickaxe, 0, 2.0f, 1.0f, 0, 0.0f, false, 32, 200 },
    
    { 1002, "wooden_axe", 1, 59, ToolClass::Axe, 0, 2.0f, 6.0f, 0, 0.0f, false, 32, 200 },
    
    { 1003, "wooden_hoe", 1, 59, ToolClass::Hoe, 0, 2.0f, 0.0f, 0, 0.0f, false, 32, 200 },
    
    { 1004, "stone_shovel", 1, 131, ToolClass::Shovel, 1, 4.0f, 2.5f, 0, 0.0f, false, 32, 0 },
    
    { 1005, "stone_pickaxe", 1, 131, ToolClass::Pickaxe, 1, 4.0f, 2.0f, 0, 0.0f, false, 32, 0 },
    
    { 1006, "stone_axe", 1, 131, ToolClass::Axe, 1, 4.0f, 8.0f, 0, 0.0f, false, 32, 0 },
    
    { 1007, "stone_hoe", 1, 131, ToolClass::Hoe, 1, 4.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1008, "copper_shovel", 1, 190, ToolClass::Shovel, 1, 5.0f, 2.5f, 0, 0.0f, false, 32, 0 },
    
    { 1009, "copper_pickaxe", 1, 190, ToolClass::Pickaxe, 1, 5.0f, 2.0f, 0, 0.0f, false, 32, 0 },
    
    { 1010, "copper_axe", 1, 190, ToolClass::Axe, 1, 5.0f, 8.0f, 0, 0.0f, false, 32, 0 },
    
    { 1011, "copper_hoe", 1, 190, ToolClass::Hoe, 1, 5.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1012, "iron_shovel", 1, 250, ToolClass::Shovel, 2, 6.0f, 3.5f, 0, 0.0f, false, 32, 0 },
    
    { 1013, "iron_pickaxe", 1, 250, ToolClass::Pickaxe, 2, 6.0f, 3.0f, 0, 0.0f, false, 32, 0 },
    
    { 1014, "iron_axe", 1, 250, ToolClass::Axe, 2, 6.0f, 8.0f, 0, 0.0f, false, 32, 0 },
    
    { 1015, "iron_hoe", 1, 250, ToolClass::Hoe, 2, 6.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1016, "golden_shovel", 1, 32, ToolClass::Shovel, 0, 12.0f, 1.5f, 0, 0.0f, false, 32, 0 },
    
    { 1017, "golden_pickaxe", 1, 32, ToolClass::Pickaxe, 0, 12.0f, 1.0f, 0, 0.0f, false, 32, 0 },
    
    { 1018, "golden_axe", 1, 32, ToolClass::Axe, 0, 12.0f, 6.0f, 0, 0.0f, false, 32, 0 },
    
    { 1019, "golden_hoe", 1, 32, ToolClass::Hoe, 0, 12.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1020, "diamond_shovel", 1, 1561, ToolClass::Shovel, 3, 8.0f, 4.5f, 0, 0.0f, false, 32, 0 },
    
    { 1021, "diamond_pickaxe", 1, 1561, ToolClass::Pickaxe, 3, 8.0f, 4.0f, 0, 0.0f, false, 32, 0 },
    
    { 1022, "diamond_axe", 1, 1561, ToolClass::Axe, 3, 8.0f, 8.0f, 0, 0.0f, false, 32, 0 },
    
    { 1023, "diamond_hoe", 1, 1561, ToolClass::Hoe, 3, 8.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1024, "netherite_shovel", 1, 2031, ToolClass::Shovel, 3, 9.0f, 5.5f, 0, 0.0f, false, 32, 0 },
    
    { 1025, "netherite_pickaxe", 1, 2031, ToolClass::Pickaxe, 3, 9.0f, 5.0f, 0, 0.0f, false, 32, 0 },
    
    { 1026, "netherite_axe", 1, 2031, ToolClass::Axe, 3, 9.0f, 9.0f, 0, 0.0f, false, 32, 0 },
    
    { 1027, "netherite_hoe", 1, 2031, ToolClass::Hoe, 3, 9.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1028, "wooden_sword", 1, 59, ToolClass::Sword, 0, 0.0f, 3.0f, 0, 0.0f, false, 32, 200 },
    
    { 1029, "stone_sword", 1, 131, ToolClass::Sword, 1, 0.0f, 4.0f, 0, 0.0f, false, 32, 0 },
    
    { 1030, "copper_sword", 1, 190, ToolClass::Sword, 1, 0.0f, 4.0f, 0, 0.0f, false, 32, 0 },
    
    { 1031, "iron_sword", 1, 250, ToolClass::Sword, 2, 0.0f, 5.0f, 0, 0.0f, false, 32, 0 },
    
    { 1032, "golden_sword", 1, 32, ToolClass::Sword, 0, 0.0f, 3.0f, 0, 0.0f, false, 32, 0 },
    
    { 1033, "diamond_sword", 1, 1561, ToolClass::Sword, 3, 0.0f, 6.0f, 0, 0.0f, false, 32, 0 },
    
    { 1034, "netherite_sword", 1, 2031, ToolClass::Sword, 3, 0.0f, 7.0f, 0, 0.0f, false, 32, 0 },
    
    { 1035, "wooden_spear", 1, 59, ToolClass::Spear, 0, 0.0f, 0.65f, 0, 0.0f, false, 32, 200 },
    
    { 1036, "stone_spear", 1, 131, ToolClass::Spear, 1, 0.0f, 1.75f, 0, 0.0f, false, 32, 0 },
    
    { 1037, "copper_spear", 1, 190, ToolClass::Spear, 1, 0.0f, 1.85f, 0, 0.0f, false, 32, 0 },
    
    { 1038, "iron_spear", 1, 250, ToolClass::Spear, 2, 0.0f, 2.95f, 0, 0.0f, false, 32, 0 },
    
    { 1039, "golden_spear", 1, 32, ToolClass::Spear, 0, 0.0f, 0.95f, 0, 0.0f, false, 32, 0 },
    
    { 1040, "diamond_spear", 1, 1561, ToolClass::Spear, 3, 0.0f, 4.05f, 0, 0.0f, false, 32, 0 },
    
    { 1041, "netherite_spear", 1, 2031, ToolClass::Spear, 3, 0.0f, 5.15f, 0, 0.0f, false, 32, 0 },
    
    { 1042, "mace", 1, 500, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1043, "trident", 1, 250, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1044, "bow", 1, 384, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 300 },
    
    { 1045, "arrow", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1046, "pig_spawn_egg", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1047, "cow_spawn_egg", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1048, "chicken_spawn_egg", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1049, "creeper_spawn_egg", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 1050, "zombie_spawn_egg", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2000, "stick", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 100 },
    
    { 2001, "coal", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 1600 },
    
    { 2002, "charcoal", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 1600 },
    
    { 2003, "iron_ingot", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2004, "gold_ingot", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2005, "copper_ingot", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2006, "diamond", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2007, "emerald", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2008, "lapis_lazuli", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2009, "redstone", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2010, "quartz", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2011, "raw_iron", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2012, "raw_copper", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2013, "raw_gold", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2014, "flint", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2015, "clay_ball", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2016, "brick", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2017, "book", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2018, "glowstone_dust", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2019, "snowball", 16, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2020, "melon_slice", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 2, 0.3f, false, 32, 0 },
    
    { 2021, "wheat", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2022, "bread", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 5, 0.6f, false, 32, 0 },
    
    { 2023, "apple", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 4, 0.3f, false, 32, 0 },
    
    { 2024, "beef", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 3, 0.3f, false, 32, 0 },
    
    { 2025, "cooked_beef", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 8, 0.8f, false, 32, 0 },
    
    { 2026, "porkchop", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 3, 0.3f, false, 32, 0 },
    
    { 2027, "cooked_porkchop", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 8, 0.8f, false, 32, 0 },
    
    { 2028, "chicken", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 2, 0.3f, false, 32, 0 },
    
    { 2029, "cooked_chicken", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 6, 0.6f, false, 32, 0 },
    
    { 2030, "rotten_flesh", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 4, 0.1f, false, 32, 0 },
    
    { 2031, "prismarine_shard", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2032, "prismarine_crystals", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    
    { 2033, "feather", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2034, "leather", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2035, "gunpowder", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 0, 0.0f, false, 32, 0 },
    
    { 2036, "carrot", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 3, 0.6f, false, 32, 0 },
    
    { 2037, "potato", 64, 0, ToolClass::None, 0, 0.0f, 0.0f, 1, 0.3f, false, 32, 0 },
};
inline constexpr int kItemCount = 222;

}   
