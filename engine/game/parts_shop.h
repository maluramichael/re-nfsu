#pragma once
// Regeln der Garage für Optikteile: was angeboten wird, was es kostet, was gesperrt ist, Kauf und Einbau. Dazu die
// Farben (Karosserie, Teile, Vinyls). Vinyls und Aufkleber stehen in game/livery_shop.h.
// Ohne Grafik; die Bildschirme stehen in frontend/garage_screens.h. Belege (docs/module-garage.md):
// Teileliste GaragePartsBrowser 0x507540, Preisart 0x5a03d0, Preis 0x5a08f0, Sperre 0x5a1550, Kauf 0x5a2620,
// Einbau 0x5044b0, Lackwahl 0x4da1a0..0x4dafa0.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "game/car_customization.h"
#include "game/career.h"

namespace nfsu {

enum class PartCategory {
    FrontBumper,
    RearBumper,
    Skirt,
    Spoiler,
    Hood,
    Roof,
    Neon,
    Headlight,
    Brakelight,
    MufflerTip,
    WindowTint,
    Rims,
    Paint,
    WideBody,
};

uint8_t category_slot(PartCategory category);
// Wagen ohne Platz für die großen Spoiler (Heckklappe): CarTypeInfo-Index 0, 1 und 5 (0x507540, "NOHATCHBACK").
bool is_hatchback(int car_index);
// Zeile der Preisliste (FrontB 0x34a01) und der Belohnungen zu einem Slot, -1 = kostenlos und nie gesperrt
// (Sprung in 0x5a03d0).
int visual_price_row(int slot);

// Die drei Lackarten der Grundfarbe (Markenhash der Lackteile): GLOSS, METAL, PEARL.
constexpr int kPaintFinishes = 3;
uint32_t paint_finish(int index);

// Was sich färben lässt, in der Reihenfolge von MU_GaragePaintMod (0x50c0f0).
enum class PaintArea { Body, Rims, Spoiler, Engine, Calipers, Muffler };
constexpr int kPaintAreas = 6;
uint8_t paint_slot(PaintArea area);  // 30, 41, 38, 37, 39, 40
// Marke der Lackteile für Vinylfarben.
uint32_t vinyl_colour_brand();

// The large spoilers (brand "NOHATCHBACK") are not offered for hatchbacks (0x507540).
bool spoiler_fits(const CarTypeInfo& car, const CarPart& part);
// A custom hood takes the decals of the hood away.
void clear_hood_decals(CarPartChoices& choices);

struct ShopItem {
    const CarPart* part = nullptr;
    uint32_t choice = 0;  // Wert für den Slot, 0 = Serienteil
    uint8_t slot = 0;     // Ziel in CarPartChoices (bei Farben und Vinyls nicht der Typ des Teils)
    int level = 0;
    int price = 0;  // wird beim Einbau bezahlt; 0 = kostenlos, Serie, schon gekauft oder CUSTOMIZE RIDE
    int tag = 0;    // angezeigter Preis; bei Farben und Vinyls zieht das Spiel ihn nicht ab
    bool locked = false;
    bool buy_level = false;  // Farbstufe 2 oder 3 muss erst "gekauft" werden
};

// Ein Besuch der Garage. career_mode wie [0x745e40] == 1: CUSTOMIZE der Karriere mit Preisen am Karriereauto,
// sonst CUSTOMIZE RIDE aus dem Hauptmenü: kostenlos, Stufen über 1 nur nach gewonnenem Finale oder gekauft.
class PartsShop {
public:
    PartsShop(const CarPartDatabase& db, const CarTypeInfo& car, Career& career, bool career_mode)
        : db_(db), car_(car), career_(career), career_mode_(career_mode) {}

    bool career_mode() const { return career_mode_; }
    const CarTypeInfo& car() const { return car_; }
    const CarPartDatabase& database() const { return db_; }
    Career& career() const { return career_; }

    // Angebot einer Kategorie in der Reihenfolge der Teile-Datenbank. brand: bei Felgen die Marke (Hash eines Teils
    // aus Slot 118), bei Lack die Lackart (paint_finish).
    std::vector<ShopItem> items(PartCategory category, uint32_t brand = 0) const;
    // Die Felgenmarken (Slot 118).
    std::vector<const CarPart*> rim_brands() const;

    // A wide body replaces bumpers and skirts: with one installed those pages stay closed (0x506db0). The list of wide
    // bodies exists as soon as one is owned (0x5056c0).
    bool wide_body_owned() const;
    bool wide_body_installed() const;

    // Farben: Bereich angeboten (Motor, Bremse und Endrohr erst mit freiem Tuning), und lässt er sich färben
    // (Serienteile nicht).
    bool area_offered(PaintArea area) const;
    bool area_paintable(PaintArea area) const;
    // Farbgruppen eines Bereichs: Karosserie und Spoiler GLOSS, dazu METAL und PEARL, wenn ihre Stufe offen ist.
    std::vector<uint32_t> paint_groups(PaintArea area) const;
    // Alle Farben einer Gruppe für den Zielslot, mit Sperre je Stufe.
    std::vector<ShopItem> colours(uint32_t group, uint8_t slot) const;
    bool colour_level_open(int level) const;
    bool colour_level_bought(int level) const;
    // "Buy Level N Paints ?": setzt den Merker, kein Geld (0x4dafa0, 0x4d8420).
    void buy_colour_level(int level) { career_.garage().buy_paint_level(level); }

    // Eingebaute Teile dieses Autos.
    const CarPartChoices& installed() const;
    CarPartChoices& choices();
    bool is_installed(const ShopItem& item) const;
    // Dieselbe Liste mit dem Teil an seinem Platz (Vorschau, PreviewPart 0x504450): ändert nichts. Farben einer nicht
    // gekauften Stufe zeigt das Spiel nicht (0x4daf10).
    CarPartChoices preview(const ShopItem& item) const;
    // Kaufen (nur Karriere, einmal je Teil) und einbauen. Eine Haube nimmt die Haubenaufkleber mit.
    Purchase install(const ShopItem& item);

private:
    ShopItem item(const CarPart& part) const;
    int fitted_level(int path) const;

    const CarPartDatabase& db_;
    const CarTypeInfo& car_;
    Career& career_;
    bool career_mode_;
};

}  // namespace nfsu
