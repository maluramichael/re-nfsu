// Trading the career car: the list of cars (UndergroundTradeCarScreen 0x4c2ed0, keys 0x4c3480), the performance of both
// cars (MU_PerformanceStats in the modes 1 and 2 of [0x745e4c], keys 0x509450) and the question
// (UndergroundTradeConfirmScreen 0x4c3670, keys 0x4c3860). Described in docs/module-garage.md.
#include <algorithm>
#include <cstdlib>

#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_text.h"
#include "frontend/garage_screens.h"
#include "frontend/tuning_rows.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kTradeCost = 0x2f5eb93d;      // "Trade In Cost: %d"
constexpr uint32_t kTradeRebate = 0xa430d0b7;    // "Trade In Rebate: %d"
constexpr uint32_t kTradeNoMoney = 0x444ad5e4;   // "You do not have enough in your bank to do this trade."
constexpr uint32_t kTradeFrom = 0x8bc92e99;      // "Performance of car you are trading from"
constexpr uint32_t kTradeTo = 0x6bd4fb68;        // "Performance of car you are trading to.."
constexpr uint32_t kTradeQuestion = 0x14012d64;  // "Do you really want to trade your car?"
constexpr uint32_t kTradeOk = 0x00000639;

}  // namespace

const TradeOffer* GarageScreens::offer() const {
    for (const Page& p : pages_)
        if (p.kind == Kind::Trade) return p.index < offers_.size() ? &offers_[p.index] : nullptr;
    return nullptr;
}

void GarageScreens::trade_move(int dx) {
    if (dx == 0) return;
    Page& p = pages_.back();
    // The list stops at both ends (0x4c3390).
    if (p.kind == Kind::Trade)
        p.index = size_t(std::clamp(long(p.index) + dx, 0L, long(offers_.size()) - 1));
    else if (p.kind == Kind::TradeConfirm)
        p.index = dx < 0 ? 0 : 1;
}

GarageScreens::Result GarageScreens::accept_trade() {
    const TradeOffer* o = offer();
    if (!o) return Result::Stay;
    Page& p = pages_.back();
    Page next;
    if (p.kind == Kind::Trade) {
        if (float(o->cost) > career_->cash()) {
            notice(kTradeNoMoney);
            return Result::Stay;
        }
        next.kind = Kind::TradeStats;
        enter(next);
        return Result::Changed;
    }
    if (p.kind == Kind::TradeStats) {
        if (p.index == 0) {
            p.index = 1;
            return Result::Stay;
        }
        next.kind = Kind::TradeConfirm;
        next.index = 1;  // on Cancel like the other questions of the game (assumption)
        enter(next);
        return Result::Changed;
    }
    if (p.index != 0) return pop_to(Kind::Trade);
    const TradeOffer taken = *o;
    const std::string old = career_->car();
    if (!trade_career_car(*career_, *parts_, cars_, taken)) return pop_to(Kind::Trade);
    log_line("Garage: traded %s for %s, cost %d, cash %.0f", old.c_str(), taken.car.name.c_str(), taken.cost,
             career_->cash());
    // The shop belongs to one car: open the garage again with the new one, on the entry the player came from.
    const size_t entry = pages_.front().index;
    Career& career = *career_;
    open(career, taken.car.name, shop_->career_mode());
    pages_.front().index = entry;
    changed();
    return Result::Changed;
}

void GarageScreens::show_trade(PackagePlayer& page, const LanguageTable& language) {
    const TradeOffer* o = offer();
    const Page& p = pages_.back();
    if (p.kind == Kind::TradeConfirm) {
        const int ok = find_named(page, "button1"), cancel = find_named(page, "button2");
        page.set_label(find_named(page, "message_blurb"), kTradeQuestion);
        page.set_label(ok, kTradeOk);
        page.set_label(cancel, kCancelLabel);
        page.set_focus(p.index == 0 ? ok : cancel);
        return;
    }
    if (p.kind == Kind::TradeStats) {
        page.set_label(find_named(page, "PerfStatsTitle"), p.index == 0 ? kTradeFrom : kTradeTo);
        // The bars for acceleration, top speed and handling (0x509af0) are not computed yet, so they stay away here.
        for (const char* n : {"Bar1_", "Bar2_", "Bar3_", "AccelTitle", "TopSpeedTitle", "HandlingTitle", "INSTALLED",
                              "OWNED", "NOT_OWNED", "Colour_"})
            hide_prefixed(page, n);
        // The new car takes over the performance parts, so both pages show the same levels.
        for (int row = 0; row < 9; ++row)
            for (int level = 0; level <= 4; ++level)
                show_named(page, "Upgrade_" + std::to_string(level) + "_" + std::to_string(row + 1),
                           level == career_->levels()[size_t(kTuningPath[row])] ||
                               (level == 4 && career_->junkman()[size_t(kTuningPath[row])]));
        return;
    }
    std::vector<std::string> icons;
    icons.reserve(offers_.size());
    for (const TradeOffer& t : offers_) icons.push_back("CARSELECT_MANUFACTURER_" + t.car.maker);
    show_event_thumbs(page, icons, p.index);
    for (const char* n : {"CarName", "TradeInCost", "SecondaryCarLogo"}) show_named(page, n, o != nullptr);
    if (!o) return;
    set_named_text(page, "CarName", language_label(language, "BRAND_NAME_" + o->car.maker));
    const int logo = find_named(page, "SecondaryCarLogo");
    if (logo >= 0) page.set_texture(logo, feng_hash("SECONDARY_LOGO_" + o->car.name));
    std::u16string line = o->cost > 0 ? language_text(language, kTradeCost, u"Trade In Cost: %d")
                                      : language_text(language, kTradeRebate, u"Trade In Rebate: %d");
    if (const size_t at = line.find(u"%d"); at != std::u16string::npos)
        line.replace(at, 2, widen(std::to_string(std::abs(o->cost))));
    set_named_text(page, "TradeInCost", line);
}

}  // namespace nfsu::frontend
