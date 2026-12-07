#pragma once
// Die Garage auf den Originalpaketen: MU_Garage (Knoten), Visual, Karosserie, Zubehör, Felgenmarken, Teileliste und
// Lackwahl (PC_ColorPicker). Füllt die Pakete aus game/parts_shop.h und wertet die Tasten aus; welches Paket läuft,
// steht in package(). Ohne Grafik, belegt in docs/module-garage.md.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "game/parts_shop.h"

namespace nfsu::frontend {

// Blick der Kamera auf das Auto; das Spiel hat je Kategorie eigene Kameras (nicht gelesen, eigene Wahl).
enum class GarageView { Orbit, Front, Rear, Side };

class GarageScreens {
public:
    enum class Result {
        Stay,         // neu zeichnen
        Changed,      // anderes Paket (package())
        Leave,        // Garage verlassen
        Performance,  // Leistungsteile (nur Karriere)
    };
    // Meldungsfenster: Rückfrage vor dem Kauf (Pakettext "Install this part now?") oder zu wenig Geld.
    struct Dialog {
        uint32_t message = 0;  // Sprachtext, 0 = Text des Pakets
        bool question = false;
    };

    void set_data(std::shared_ptr<const CarPartDatabase> parts, std::vector<CarTypeInfo> cars);
    // false ohne Teiledaten oder bei unbekanntem Auto.
    bool open(Career& career, const std::string& car, bool career_mode);
    void close();
    bool is_open() const { return shop_ != nullptr; }
    bool career_mode() const { return shop_ && shop_->career_mode(); }

    const char* package() const;
    // Paket der Seite füllen; bar = MU_HorizontalBrowserBack.fng, back = GarageMain.fng.
    void show(PackagePlayer& page, PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language);

    void move(int dx, int dy);
    // Taste "C": in der Lackwahl die Lackart wechseln, in CUSTOMIZE RIDE am Knoten "Change to stock".
    void extra();
    Result accept();
    Result back();
    std::optional<Dialog> take_dialog();
    void answer(bool yes);
    bool take_save_request();

    const std::string& car() const;
    // Teile des gezeigten Autos mit der Vorschau des markierten Teils.
    CarPartChoices preview() const;
    GarageView view() const;
    // Markiertes Teil der Liste oder Lackwahl, sonst nullptr.
    const ShopItem* selected() const;
    size_t index() const { return pages_.empty() ? 0 : pages_.back().index; }

private:
    enum class Kind { Hub, Visual, Body, Accessories, RimBrands, Parts, Paint };
    struct Page {
        Kind kind = Kind::Hub;
        size_t index = 0;
        PartCategory category = PartCategory::FrontBumper;
        uint32_t brand = 0;  // Felgenmarke
        int finish = 0;      // Lackart
        std::string icon;    // Symbol der Teileliste (Eintrag der Seite davor)
    };
    // Eintrag einer Auswahlseite.
    struct Entry {
        uint32_t label = 0;  // Sprachtext, 0 = name
        std::string name;
        std::string icon;
        Page next;
        bool performance = false;
    };

    std::vector<Entry> entries() const;
    const std::vector<ShopItem>& items() const;
    size_t count() const;
    void enter(Page page);
    void select_installed();
    void show_list(PackagePlayer& page, const LanguageTable& language);
    void show_parts(PackagePlayer& page);
    void show_paint(PackagePlayer& page);
    void install();

    std::shared_ptr<const CarPartDatabase> parts_;
    std::vector<CarTypeInfo> cars_;
    Career* career_ = nullptr;
    std::unique_ptr<PartsShop> shop_;
    std::vector<Page> pages_;
    mutable std::vector<ShopItem> items_;
    mutable bool items_valid_ = false;
    std::optional<Dialog> dialog_;
    bool asking_ = false;
    bool save_ = false;
};

}  // namespace nfsu::frontend
