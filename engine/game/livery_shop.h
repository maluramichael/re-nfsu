#pragma once
// Regeln der Garage für Vinyls und Aufkleber: Angebot, Freischaltung, Einbau. Ohne Grafik, belegt in
// docs/module-garage.md. Vinylmenü 0x4e2a00..0x4e6390, Aufklebermenü 0x50fb00..0x512900. Beides kostet nichts.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/style_rewards.h"
#include "game/parts_shop.h"

namespace nfsu {

// Menüebene 0..3 (angezeigt 1..4): Ebene 0 ist Slot 34, Ebene 3 Slot 31 (0x4e3320).
constexpr int kVinylMenuLayers = 4;
uint8_t vinyl_layer_slot(int layer);
uint8_t vinyl_colour_slot(int layer, int colour);

// Arten in MU_GarageVinylType (0x4e40d0).
enum class VinylType { Side, Hood, Manufacturer, Body, Unique };
constexpr int kVinylTypes = 5;
// Gruppen (Unterindex der Vinylteile) einer Art; Side und Hood haben mehrere (0x4e4c40).
std::vector<int> vinyl_groups(VinylType type);
// The colours a new vinyl starts with (GetDefaultVinylColors 0x4d9fa0).
void set_default_vinyl_colours(const CarPartDatabase& parts, CarPartChoices& choices, int layer);
int vinyl_remap_colours(const CarPart& vinyl);  // Attribut NUMREMAPCOLOURS, 0 = nicht färbbar

// Zonen in MU_GarageDecals_Zone (0x50fb00).
enum class DecalZone { Windshield, RearWindow, LeftDoor, RightDoor, LeftPanel, RightPanel, Hood };
constexpr int kDecalZoneCount = 7;
uint8_t decal_zone_slot(DecalZone zone);
uint8_t decal_texture_slot(DecalZone zone, int place);
// Plätze eines Layouts (0x510f50): Scheiben 1, Türen 6, Seitenteile 1 oder 2, Haube 4 oder 8.
int decal_places(DecalZone zone, int layout);

// Einzelstück, das die Vinylliste nie anbietet, auch nicht mit Freischaltung oder Besitz: Namensliste in
// IsHiddenUnique (Speed.exe 1.4, 0x4e2680), gefragt vom Listenfilter 0x4e28d0. Nur Preset-Autos tragen sie.
bool vinyl_hidden(const CarPart& vinyl);

struct DecalBrand {
    uint32_t brand = 0;
    const CarPart* white = nullptr;
    const CarPart* black = nullptr;
    std::string icon;  // Texturname "DECAL_ICON_<Marke>"
};

class LiveryShop {
public:
    LiveryShop(PartsShop& shop, const std::vector<StyleReward>& rewards) : shop_(shop), rewards_(rewards) {}

    // Vinyls
    bool vinyl_unlocked(const CarPart& vinyl) const;
    // Unlocked by the last race. A vinyl from Samantha keeps the mark for good (0x4e5c1b).
    bool vinyl_new(const CarPart& vinyl) const;
    bool group_new(int group) const;
    bool type_new(VinylType type) const;
    bool any_vinyl_new() const;
    // Liste einer Gruppe: Gruppen 0..14 und 17 zeigen in der Karriere alles mit Schloss, Marken und Einzelstücke nur
    // Freies; CUSTOMIZE RIDE nur Freies (0x4e5700).
    std::vector<ShopItem> vinyls(int group, int layer) const;
    bool group_unlocked(int group) const;
    // Art oder Gruppe, die die Liste zeigt: in der Karriere alle, sonst nur mit freiem Vinyl (0x4e40d0).
    bool type_listed(VinylType type) const;
    bool group_listed(int group) const;
    bool any_vinyl_listed() const;
    const CarPart* layer_vinyl(int layer) const;
    // Vorschau eines Vinyls in der Ebene, mit den Farben der Ebene oder den Vorgabefarben.
    CarPartChoices preview_vinyl(const ShopItem& item, int layer) const;
    // Einbauen: Vorgabefarben setzen, dasselbe Vinyl aus anderen Ebenen nehmen (0x4e56b0, 0x4e6390).
    bool install_vinyl(const ShopItem& item, int layer);
    void remove_vinyl(int layer);
    void swap_layers(int a, int b);  // samt Farben

    // Aufkleber
    bool zone_unlocked(DecalZone zone) const;  // Türen und Seitenteile Stufe 2, Haube Stufe 3 (0x5101f0)
    bool custom_hood() const;                  // Haubenaufkleber brauchen die Serienhaube
    void remove_hood();
    // Zonenteile dieses Autos, Layout 1 zuerst.
    std::vector<const CarPart*> layouts(DecalZone zone) const;
    int installed_layout(DecalZone zone) const;  // -1 = Zone leer
    // Hat die Zone Aufkleber in einem anderen Layout? Dann fragt das Spiel vor dem Wechsel (0x510980).
    bool layout_conflicts(DecalZone zone, int layout) const;
    void clear_zone(DecalZone zone);
    // The brands on offer in the order of the part database (0x511bf0, 0x511ff0): the free ones, the maker of the car
    // and the bought ones (Garage::brands), all of them after the finale.
    std::vector<DecalBrand> decal_brands() const;
    CarPartChoices preview_decal(DecalZone zone, int layout, int place, const CarPart* decal) const;
    void install_decal(DecalZone zone, int layout, int place, const CarPart* decal);  // nullptr = entfernen

private:
    // Where the style points of a vinyl stand in the table of rewards.
    struct RewardKey {
        StyleRewardKind kind = StyleRewardKind::Vinyl;
        uint32_t value = 0;
    };
    std::optional<RewardKey> reward_key(const CarPart& vinyl) const;
    // The row is reached with this many points, but was not with more_than.
    bool reached(const std::optional<RewardKey>& key, int points, int more_than = -1) const;
    bool style_new(const CarPart& vinyl) const;
    const CarPart* vinyl(uint32_t hash) const;
    void set_decal(CarPartChoices& choices, DecalZone zone, int layout, int place, const CarPart* decal) const;

    PartsShop& shop_;
    const std::vector<StyleReward>& rewards_;
};

}  // namespace nfsu
