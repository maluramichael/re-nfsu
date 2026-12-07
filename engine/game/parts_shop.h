#pragma once
// Regeln der Garage für Optikteile: was angeboten wird, was es kostet, was gesperrt ist, Kauf und Einbau.
// Ohne Grafik; die Bildschirme stehen in frontend/garage_screens.h. Belege (docs/module-garage.md):
// Teileliste GaragePartsBrowser 0x507540, Preisart 0x5a03d0, Preis 0x5a08f0, Sperre 0x5a1550, Kauf 0x5a2620,
// Einbau 0x5044b0.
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
};

uint8_t category_slot(PartCategory category);
// Zeile der Preisliste (FrontB 0x34a01) und der Belohnungen zu einem Slot, -1 = kostenlos und nie gesperrt
// (Sprung in 0x5a03d0).
int visual_price_row(int slot);

// Die drei Lackarten der Grundfarbe (Markenhash der Lackteile): GLOSS, METAL, PEARL.
constexpr int kPaintFinishes = 3;
uint32_t paint_finish(int index);

struct ShopItem {
    const CarPart* part = nullptr;
    uint32_t choice = 0;  // Wert für den Slot, 0 = Serienteil
    int level = 0;
    int price = 0;  // Kaufpreis; 0 = kostenlos, Serie, schon gekauft oder CUSTOMIZE RIDE
    bool locked = false;
};

// Ein Besuch der Garage. career_mode wie [0x745e40] == 1: CUSTOMIZE der Karriere mit Preisen am Karriereauto,
// sonst CUSTOMIZE RIDE aus dem Hauptmenü: kostenlos, Stufen über 1 nur nach gewonnenem Finale oder gekauft.
class PartsShop {
public:
    PartsShop(const CarPartDatabase& db, const CarTypeInfo& car, Career& career, bool career_mode)
        : db_(db), car_(car), career_(career), career_mode_(career_mode) {}

    bool career_mode() const { return career_mode_; }
    const CarTypeInfo& car() const { return car_; }

    // Angebot einer Kategorie in der Reihenfolge der Teile-Datenbank. brand: bei Felgen die Marke (Hash eines Teils
    // aus Slot 118), bei Lack die Lackart (paint_finish).
    std::vector<ShopItem> items(PartCategory category, uint32_t brand = 0) const;
    // Die Felgenmarken (Slot 118).
    std::vector<const CarPart*> rim_brands() const;

    // Eingebaute Teile dieses Autos.
    const CarPartChoices& installed() const;
    bool is_installed(const ShopItem& item) const;
    // Dieselbe Liste mit dem Teil an seinem Platz (Vorschau, PreviewPart 0x504450): ändert nichts.
    CarPartChoices preview(const ShopItem& item) const;
    // Kaufen (nur Karriere, einmal je Teil) und einbauen.
    Purchase install(const ShopItem& item);

private:
    ShopItem item(const CarPart& part) const;
    CarPartChoices& choices();

    const CarPartDatabase& db_;
    const CarTypeInfo& car_;
    Career& career_;
    bool career_mode_;
};

}  // namespace nfsu
