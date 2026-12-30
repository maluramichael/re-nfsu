#pragma once
// Die Garage auf den Originalpaketen: MU_Garage (Knoten), Visual, Karosserie, Zubehör, Felgenmarken, Teileliste,
// Lackmenü (MU_GaragePaintMod) und Farbwahl (PC_ColorPicker), die Vinylseiten (MU_GarageVinyl*) und die
// Aufkleberseiten (MU_GarageDecals_*). Füllt die Pakete aus game/parts_shop.h und game/livery_shop.h und wertet die
// Tasten aus; welches Paket läuft, steht in package(). Ohne Grafik, belegt in docs/module-garage.md.
// garage_screens.cpp: Teile; garage_paint_screens.cpp: Farben; garage_livery_screens.cpp: Vinyls und Aufkleber;
// garage_trade_screens.cpp:
// trading the career car (MU_UG_TradeCareerCar, MU_PerformanceStats, MU_UG_TradeCarConfirm);
// garage_marks.cpp: mark of what is new and the level icon in the bar;
// garage_sounds.cpp: sounds of single entries.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/style_rewards.h"
#include "core/language.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/menu_bar.h"
#include "frontend/menu_mouse.h"
#include "frontend/menu_requests.h"
#include "game/car_customization.h"
#include "game/car_trade.h"
#include "game/livery_shop.h"
#include "game/parts_shop.h"

namespace nfsu::frontend {

// Blick der Kamera auf das Auto; das Spiel hat je Kategorie eigene Kameras (nicht gelesen, eigene Wahl).
enum class GarageView { Orbit, Front, Rear, Side, Hood, Roof, Spoiler, Wheel, Exhaust, Headlight };

class GarageScreens {
public:
    enum class Result {
        Stay,          // neu zeichnen
        Changed,       // anderes Paket (package())
        Leave,         // Garage verlassen
        Performance,   // the performance parts
        Stock,         // CUSTOMIZE RIDE: the car lost all its parts
        Refused,       // locked entry
        PresetLoaded,  // CUSTOMIZE RIDE: a stored custom car was restored (preset_car())
    };
    // Meldungsfenster: Rückfrage (Rücktaste = nein), Meldung mit OK oder Wahl zwischen zwei Knöpfen.
    struct Dialog {
        uint32_t message = 0;  // Sprachtext, 0 = Text des Pakets ("Install this part now?")
        bool question = false;
        uint32_t first = 0, second = 0;  // Beschriftung beider Knöpfe; Rücktaste bricht ab (cancel)
        bool cancel_focus = false;       // two-button question with Cancel preselected (PresetAction 0x4e7e00)
    };

    void set_data(std::shared_ptr<const CarPartDatabase> parts, std::vector<CarTypeInfo> cars,
                  std::vector<StyleReward> rewards = {});
    void set_language(const GameLanguage& language) { language_ = &language; }
    // Without them the garage has no "Trade In".
    void set_ratings(std::shared_ptr<const CarRatings> ratings) { ratings_ = std::move(ratings); }
    const std::shared_ptr<const CarPartDatabase>& part_database() const { return parts_; }
    // false ohne Teiledaten oder bei unbekanntem Auto.
    bool open(Career& career, const std::string& car, bool career_mode = true);
    // Another car for the open garage, keeping the page stack (a restored preset switches the car in place).
    bool switch_car(const std::string& car);
    void close();
    bool is_open() const { return shop_ != nullptr; }
    bool career_mode() const { return shop_ && shop_->career_mode(); }
    // CUSTOMIZE RIDE: the pages of the performance parts have stock and the levels bought in the career, after the
    // finale all (Speed.exe 1.4, 0x50a77e, 0x50ab00). Without an open garage every level.
    bool offers_upgrade(int path, int level) const;

    const char* package() const;
    // Seiten mit eigener unterer Leiste (Farbwahl, Vinylebenen).
    bool own_bar() const;
    // Paket der Seite füllen; bar = MU_HorizontalBrowserBack.fng, back = GarageMain.fng.
    void show(PackagePlayer& page, PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language);
    // Bank of GarageMain and the empty bar over it, also for the reward screens.
    void show_frame(PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language) const;
    // The level icon in the bar: 0 = stock, 1 to 3, 4 = unique (0x4f9b70).
    void show_level_icon(PackagePlayer& bar, int level) const;
    // The five stars of GarageMain.fng and the way to the next one, for a car with these parts.
    void show_reputation(PackagePlayer& back, const CarPartChoices& choices,
                         const std::vector<UpgradePrice>& prices) const;

    void move(int dx, int dy);
    // Mouse: what a click on the page does. changed: something was selected without a key, show the page again.
    struct Click {
        std::optional<MenuKey> key;
        bool changed = false;
        std::optional<UiSound> sound;
    };
    Click point(const MenuMouse& mouse, const PackagePlayer& page);
    // The key "C" does something on this page.
    bool has_extra() const;
    // The colour that the key "C" changes to on the page of the decal brands.
    DecalColour other_decal_colour() const;
    // Taste "C": Farbgruppe wechseln, Vinyl färben, Aufkleber schwarz oder weiß, in CUSTOMIZE RIDE am Knoten
    // "Change to stock".
    Result extra();
    Result accept();
    // Sounds of Accept and of the key "C" on the open page, to be asked before accept() and extra(). Empty: nothing
    // special (accept) or silent (extra).
    std::optional<UiSound> accept_sound() const;
    std::optional<UiSound> extra_sound() const;
    Result back();
    std::optional<Dialog> take_dialog();
    Result answer(bool yes);
    void cancel();  // Meldungsfenster mit zwei Knöpfen ohne Wahl geschlossen
    bool take_save_request();

    // The shop for a car, nullptr without data.
    std::unique_ptr<PartsShop> make_shop(Career& career, const std::string& car, bool career_mode = true) const;

    const std::string& car() const;
    // The car of the preset restored last (valid after Result::PresetLoaded).
    const std::string& preset_car() const { return preset_car_; }
    // The performance levels stored for a car of CUSTOMIZE RIDE (all zero without an entry).
    std::array<uint8_t, 11> ride_levels(const std::string& car) const;
    void set_ride_levels(const std::string& car, const std::array<uint8_t, 11>& levels);
    // True while the open page is the preset list (Store/Restore Custom Car).
    bool presets_open() const { return kind() == Kind::Presets; }
    bool presets_saving() const { return presets_saving_; }
    // The car the bars stand for: car(), on the first page of the trade the car given away.
    const std::string& rated_car() const;
    // Teile des gezeigten Autos mit der Vorschau des markierten Teils.
    CarPartChoices preview() const;
    GarageView view() const;
    // The open page chooses rims: their brands, the rims of a brand or their paint. The paint of other areas does not
    // count (Speed.exe 1.4, 0x50cd34 and 0x4dabc3). The road behind the car almost stands still meanwhile.
    bool choosing_rims() const;
    // The highlighted car while trading, else nullptr.
    const TradeOffer* offer() const;
    // Markiertes Teil der Liste, Farbwahl oder Vinylliste, sonst nullptr.
    const ShopItem* selected() const;
    size_t index() const { return pages_.empty() ? 0 : pages_.back().index; }

private:
    enum class Kind {
        Hub,
        Visual,
        Body,
        Accessories,
        RimBrands,
        Parts,
        PaintMod,
        Paint,
        VinylLayers,
        VinylType,
        VinylGroup,
        VinylList,
        DecalZones,
        DecalLayout,
        DecalPlace,
        DecalBrands,
        Presets,
        Trade,
        TradeStats,    // index 0: the car traded in, 1: the new one
        TradeConfirm,  // index 0: OK, 1: Cancel
    };
    struct Page {
        Kind kind = Kind::Hub;
        size_t index = 0;
        PartCategory category = PartCategory::FrontBumper;
        uint32_t brand = 0;  // Felgenmarke
        std::string icon;    // Symbol der Teileliste (Eintrag der Seite davor)
        // Farbwahl
        PaintArea area = PaintArea::Body;
        int finish = 0;                    // Nummer der Farbgruppe
        int vinyl_layer = -1;              // >= 0: Vinylfarben dieser Menüebene (auch für die Vinylseiten)
        int colour = 0, colour_count = 1;  // Vinyls: welche Farbe gerade gewählt wird
        std::array<uint32_t, 4> picked{};
        // Vinyls
        VinylType type = VinylType::Side;
        int group = 0;
        // Aufkleber
        DecalZone zone = DecalZone::Windshield;
        int layout = 0, place = 0;
        bool preset_save = false;         // the preset list stores (not restores) a slot
        std::set<uint32_t> black_brands;  // switched to black while the page is open (0x512900)
    };
    // Eintrag einer Auswahlseite.
    struct Entry {
        uint32_t label = 0;  // Sprachtext, 0 = name
        std::string name;
        std::string icon;
        Page next;
        bool performance = false;
        bool locked = false;
    };
    // Was eine Rückfrage bei "ja" tut.
    enum class Ask {
        None,
        BuyPart,
        CustomHood,
        BuyColours,
        ApplyColours,
        ReplaceVinyl,
        InstallVinyl,
        RemoveHood,
        ClearZone,
        Decal,
        SavePreset,
        LoadPreset,
    };

    Kind kind() const { return pages_.empty() ? Kind::Hub : pages_.back().kind; }
    bool is_list(Kind kind) const;
    std::vector<Entry> entries() const;
    std::vector<Entry> livery_entries() const;
    const std::vector<ShopItem>& items() const;
    size_t count() const;
    LiveryShop livery() const { return LiveryShop(*shop_, rewards_); }
    void enter(Page page);
    void select_installed();
    void ask(Ask what, Dialog dialog);
    void notice(uint32_t message);
    void changed();  // gespeichert werden muss, Listen neu
    // Teile und Farben
    Result accept_part();
    Result accept_colour();
    void install();
    void apply_colours();
    int colour_level_to_buy() const;
    uint32_t colour_group() const;
    // Vinyls und Aufkleber
    Result accept_entry(const Entry& entry);
    Result accept_layer();
    Result accept_vinyl();
    Result accept_decal();
    Result open_zone(Page page);
    Result open_layout(const Page& page);
    Result pop_to(Kind kind);
    void livery_move(int dx, int dy);
    void step_finish(int step);
    static constexpr int kColourFields = 60;  // ColorElement_1..60 in PC_ColorPicker
    std::array<const ShopItem*, kColourFields + 1> colour_fields() const;
    void move_colour(int dx, int dy);
    Click point_paint(const MenuMouse& mouse, const PackagePlayer& page);
    CarPartChoices livery_preview() const;
    const std::vector<DecalBrand>& brands() const;
    const CarPart* decal_at(size_t index) const;     // nullptr = "Remove Decal"
    const DecalBrand* brand_at(size_t index) const;  // nullptr = "Remove Decal"
    void select_brand(Page& page) const;

    // Trading the career car
    bool trading() const { return offer() != nullptr; }
    Result accept_trade();
    void trade_move(int dx);
    void show_trade(PackagePlayer& page, const LanguageTable& language);

    // Saved custom cars (MU_GaragePresets.fng, 0x4e7a40 to 0x4e8110)
    Result accept_preset();
    void save_preset();
    Result load_preset();
    void show_presets(PackagePlayer& page, const LanguageTable& language);

    // Mark of what the last race has unlocked and the level icon (garage_marks.cpp)
    bool is_new(const Entry& entry) const;
    bool zone_new(DecalZone zone) const;
    bool selection_new() const;
    std::optional<int> level_shown() const;
    void show_marks(PackagePlayer& bar) const;

    void show_list(PackagePlayer& page, const LanguageTable& language);
    void show_parts(PackagePlayer& page, const LanguageTable& language);
    void show_paint(PackagePlayer& page, const LanguageTable& language);
    void show_colour_fields(PackagePlayer& page) const;
    void show_colour_levels(PackagePlayer& page) const;
    void show_layers(PackagePlayer& page, const LanguageTable& language);
    void show_vinyls(PackagePlayer& page);
    void show_decals(PackagePlayer& page, const LanguageTable& language);

    std::shared_ptr<const CarPartDatabase> parts_;
    std::vector<CarTypeInfo> cars_;
    std::vector<StyleReward> rewards_;
    const GameLanguage* language_ = nullptr;  // nullptr: English
    std::shared_ptr<const CarRatings> ratings_;
    std::vector<TradeOffer> offers_;
    Career* career_ = nullptr;
    std::unique_ptr<PartsShop> shop_;
    std::vector<Page> pages_;
    mutable std::vector<ShopItem> items_;
    mutable bool items_valid_ = false;
    mutable std::vector<DecalBrand> brands_;
    uint32_t last_decal_brand_ = 0;  // 0x73574c
    std::optional<Dialog> dialog_;
    Ask asking_ = Ask::None;
    Page asked_;  // Seite, die nach "ja" geöffnet wird
    bool hood_confirmed_ = false;
    bool save_ = false;
    bool presets_saving_ = true;
    std::string preset_car_;
};

}  // namespace nfsu::frontend
