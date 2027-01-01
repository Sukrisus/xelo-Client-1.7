#include "CitPack.h"
#include "CitRuntime.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

bool atlasShouldFail = false;
std::string atlasInput = R"({"resource_pack_name":"vanilla","texture_name":"atlas.items","texture_data":{}})";

bool fakeResourceRead(void*, const std::string_view* path, std::string* out) {
    if (*path == "textures/item_texture.json" && !atlasShouldFail) {
        *out = atlasInput;
        return true;
    }
    return false;
}

bool testTextureReader(void* context, std::string_view path, std::string& output) {
    auto* pack = static_cast<citpack::LoadResult*>(context);
    const auto bytes = citpack::findTexture(pack->textures, path);
    if (!bytes) return false;
    output = *bytes;
    return true;
}

void testParserAndNames() {
    std::string error;
    const auto rule = Ts::cit::parse(
        "assets/minecraft/optifine/cit/items/ember.properties",
        "type=item\nitems=minecraft:diamond_sword\ntexture=./ember.png\n"
        "nbt.display.Name=pattern:Ember*\nweight=5\n", error);
    assert(rule.has_value());
    assert(rule->texture == "assets/minecraft/optifine/cit/items/ember.png");
    assert(rule->items.size() == 1 && rule->items[0] == "diamond_sword");
    Ts::cit::Facts facts;
    facts.id = "diamond_sword";
    facts.name = "Ember Brand";
    assert(Ts::cit::matches(*rule, facts));
    facts.name = "Another Name";
    assert(!Ts::cit::matches(*rule, facts));
    facts.name = "Ember Brand";
    facts.id = "stick";
    assert(!Ts::cit::matches(*rule, facts));
    Ts::cit::Facts unknownItem;
    unknownItem.name = "Ember Brand";
    assert(!Ts::cit::matches(*rule, unknownItem));

    const auto implicit = Ts::cit::parse(
        "assets/minecraft/optifine/cit/items/ember.properties",
        "type=item\ntexture=./ember.png\n", error);
    assert(implicit.has_value());
    assert(!Ts::cit::matches(*implicit, unknownItem));

    const auto exact = Ts::cit::parse(
        "assets/minecraft/optifine/cit/items/exact.properties",
        "type=item\nitems=diamond_sword\ntexture=./ember.png\n"
        "components.custom_name=Ember Brand\n", error);
    assert(exact.has_value());
    facts.id = "diamond_sword";
    facts.name = "Ember Brand";
    assert(Ts::cit::matches(*exact, facts));
    facts.name = "ember brand";
    assert(!Ts::cit::matches(*exact, facts));
}

void testFolderPack(const std::string& root) {
    const std::string game = root + "/game";
    auto result = citpack::loadActivePacks(game);
    assert(result.ok);
    assert(result.error.empty());
    assert(result.rules.size() == 1);
    assert(result.textures.size() == 1);
    assert(!result.rules[0].atlasKey.empty());
    const std::string virtualPath = "textures/items/" + result.rules[0].atlasKey;
    const auto texture = citpack::findTexture(result.textures, virtualPath + ".png");
    assert(texture.has_value());
    assert(texture->find("active-texture") != std::string::npos);
    assert(!citpack::findTexture(result.textures, "textures/items/not-present"));

    const std::string before = citpack::fingerprint(game);
    std::ofstream(game + "/minecraftpe/global_resource_packs.json", std::ios::app) << " ";
    const std::string after = citpack::fingerprint(game);
    assert(before != after);
}

void testZipPack(const std::string& root) {
    auto result = citpack::loadActivePacks(root + "/zipgame");
    assert(result.ok);
    assert(result.rules.size() == 1);
    assert(result.textures.size() == 1);
    const std::string path = "textures/items/" + result.rules[0].atlasKey;
    const auto texture = citpack::findTexture(result.textures, path);
    assert(texture.has_value());
    assert(texture->find("zip-texture") != std::string::npos);
}

void testRuntime(const citpack::LoadResult& pack) {
    jc::runtime::EngineFns fns;
    fns.origResourceRead = &fakeResourceRead;
    jc::runtime::configureCitFunctions(fns);
    jc::runtime::configureCitTextureReader(&testTextureReader,
        const_cast<citpack::LoadResult*>(&pack));
    jc::runtime::loadCitRules(pack.rules);

    std::string_view atlasPath = "textures/item_texture.json";
    std::string output;
    assert(jc::runtime::hkResourceRead(nullptr, &atlasPath, &output));
    assert(output.find(pack.rules[0].atlasKey) != std::string::npos);
    assert(jc::runtime::citAtlasReady());

    jc::runtime::setCitEnabled(false);
    output = "original-disabled-output";
    assert(jc::runtime::hkResourceRead(nullptr, &atlasPath, &output));
    assert(output == atlasInput);
    assert(!jc::runtime::citAtlasReady());
    jc::runtime::setCitEnabled(true);
    jc::runtime::loadCitRules(pack.rules);

    const std::string virtualPath = "textures/items/" + pack.rules[0].atlasKey + ".png";
    std::string_view texturePath(virtualPath);
    output.clear();
    assert(jc::runtime::hkResourceRead(nullptr, &texturePath, &output));
    assert(output.find("active-texture") != std::string::npos);

    atlasShouldFail = true;
    jc::runtime::loadCitRules(pack.rules);
    output = "original-failure-output";
    assert(!jc::runtime::hkResourceRead(nullptr, &atlasPath, &output));
    assert(output == "original-failure-output");
    assert(!jc::runtime::citAtlasReady());
    atlasShouldFail = false;
    jc::runtime::loadCitRules({});
    jc::runtime::configureCitTextureReader(nullptr, nullptr);
    jc::runtime::configureCitFunctions({});
}

}  // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string root = argv[1];
    testParserAndNames();
    testFolderPack(root);
    testZipPack(root);
    auto pack = citpack::loadActivePacks(root + "/game");
    assert(pack.ok && pack.rules.size() == 1);
    testRuntime(pack);
    std::cout << "CIT host tests passed\n";
    return 0;
}
