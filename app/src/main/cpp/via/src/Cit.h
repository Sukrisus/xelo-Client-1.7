
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <utility>
#include <vector>

namespace Ts::cit {

struct Range {
    long lo = 0, hi = 0;
    bool percent = false; 
};

struct NameMatch {
    enum class Kind : uint8_t { Exact, Pattern, Regex } kind = Kind::Exact;
    bool        ignoreCase = false;
    std::string text;
    
    
    std::shared_ptr<std::regex const> compiled;
    void compile();
    bool matches(std::string const& name) const;
};

struct Rule {
    std::string              file;
    std::vector<std::string> items;
    bool                     itemsExplicit = false;
    std::string              texture;
    std::string              model;
    
    std::map<std::string, std::string> layeredTextures;
    std::vector<Range>       damage, stackSize, enchantmentLevels;
    std::vector<std::string> enchantmentIds;
    std::optional<NameMatch> name;
    std::optional<NameMatch> lore;       
    std::vector<Range>       customModelData;  
    std::vector<std::string> potions;
    int                      weight = 0;
    std::vector<std::string> warnings;
    std::string              atlasKey;  
};

std::optional<Rule> parse(std::string const& path, std::string const& text, std::string& error);

struct Facts {
    std::string                                   id; 
    
    
    std::string                                   idAlt;
    long                                          damage = 0, maxDamage = 0, count = 1;
    std::optional<std::string>                    name;
    std::optional<std::vector<std::string>>      lore;
    std::optional<long>                          customModelData;
    
    
    std::vector<std::pair<std::string, int>>      enchantments;
    std::function<int(std::string const&)>        enchantLevel; 
    std::function<std::optional<std::string>()>   potion;
    std::optional<std::string>                   stewEffect;
};

bool matches(Rule const& rule, Facts const& facts);

} 
