// The shop on the phone. There is one shopping cart, one list of orders and one stock for everybody: the host's. What a
// client's player does there is sent to the host, the lists come back, and the shop's own events refresh the screens.
// Delivered goods are put into the world by the host alone and reach the others like every other object.
#include "progress_int.h"

namespace coop::progress {
struct Item { FGuid id; i32 count; };                                             // FMarketProductOrder
struct Order { i32 no; u8 status; i64 made, due; TArr<Item> items; i32 cost; };   // FMarketOrder
static_assert(sizeof(Item) == 0x14 && sizeof(Order) == 0x30);
enum : u8 { O_Cart, O_Pending, O_Cancelled, O_Delivered };

static TArr<Order>& orders(UObject* m) { return ref<TArr<Order>>(m, "Orders"); }
static Order* find(TArr<Order>& l, i32 no) { for (i32 i = 0; i < l.num; i++) if (l[i].no == no) return &l[i]; return nullptr; }
static bool same(const Order& a, const Order& b) { return a.cost == b.cost && a.made == b.made && a.due == b.due && a.items.num == b.items.num && (!a.items.num || !memcmp(a.items.data, b.items.data, size_t(a.items.num) * sizeof(Item))); }

static const Order* g_tell = nullptr;
static void tell(UObject* m, const char* event, const Order* o) { g_tell = o; if (o) fire(m, event, [](Call& c) { c.setCopy("order", g_tell); }); }
static void takeOrders(UObject* m, const void* was, FProperty*) {
    auto& old = *static_cast<TArr<Order>*>(const_cast<void*>(was)); struct Change { i32 no; bool content, status, arrived; }; std::vector<Change> v; auto& now = orders(m);
    for (i32 i = 0; i < now.num; i++) {
        const Order &o = now[i], *a = find(old, o.no); bool st = a ? a->status != o.status : o.status != O_Cart; if (a && !st && same(*a, o)) continue;
        v.push_back({o.no, !a || !same(*a, o), st, a && st && o.status == O_Delivered});
    }
    for (i32 i = 0; i < old.num; i++) if (!find(now, old[i].no)) tell(m, "OnOrderChangedEvent", &old[i]);
    for (auto& c : v) {                                                            // the listeners may touch the list, so every order is looked up again
        if (c.content || c.status) tell(m, "OnOrderChangedEvent", find(orders(m), c.no));
        if (c.status) tell(m, "OnOrderStatusChangedEvent", find(orders(m), c.no));
        if (const Order* o = c.arrived ? find(orders(m), c.no) : nullptr) { Call f(m, "OnOrderDeliveryReady"); f.setCopy("order", o); f.run(); }       // the sound; OnOrderDeliveryReadyEvent would count for tutorials and achievements
    }
}
static void takeStock(UObject* m, const void*, FProperty*) { fire(m, "OnStockChangedEvent"); }

// ---- what the player of a client gets to hear before the host has answered
static i32 cartNo(UObject* m) { Call c(m, "GetCartOrderNumber"); c.run(); return c.fn ? c.ret<i32>() : -1; }
static i32 price(UObject* m, const FGuid& id) {
    Call c(m, "FindProduct"); c.set("ProductId", id); c.run(); FProperty* p = c.p("product"); FProperty* q = p && ptype(p) == PT::Struct ? prop(p->strct, "Price") : nullptr; return q ? q->at<i32>(c.buf + p->offset) : 0;
}
static bool afford(i64 cost) { UObject* s = sub(SPlayerState); return s && ref<i32>(s, "CryptoCurrency") >= cost; }
static void result(HookCall& c, bool yes, i32 no) { if (auto* r = static_cast<u8*>(c.ret())) *r = yes; if (auto* n = static_cast<i32*>(c.arg("orderNumber"))) *n = no; }
static void confirmed(HookCall& c) {
    Call k(c.self, "CalculateCartOrderCost"); k.run(); i32 cost = k.get<i32>("cost"), no = cartNo(c.self); Order* o = find(orders(c.self), no); result(c, o && o->items.num && afford(cost), no);
}
static void bought(HookCall& c) {                                                 // the screen shows the order at once, so it gets a provisional one until the host's list arrives
    auto* it = static_cast<Item*>(c.arg("productOrder")); if (!it || it->count <= 0) { result(c, false, -1); return; } i64 cost = i64(price(c.self, it->id)) * it->count; if (!afford(cost)) { result(c, false, -1); return; }
    auto& l = orders(c.self); i32 no = 0; for (i32 i = 0; i < l.num; i++) no = std::max(no, l[i].no + 1);
    FProperty* p = prop(c.self->cls, "Orders"); arrayResize(*reinterpret_cast<RawArray*>(&l), p->c, l.num + 1); Order& o = l[l.num - 1]; UObject* t = sub(STime); o.no = no; o.status = O_Pending; o.made = o.due = t ? ref<i64>(t, "CurrentGameTime") : 0; o.cost = i32(cost);
    arrayResize(*reinterpret_cast<RawArray*>(&o.items), prop(p->c->strct, "Products")->c, 1); o.items[0] = *it; result(c, true, no);
}
static bool mayBuy(Peer&, Call& c) { mirrorAgain("Orders"); auto* it = static_cast<Item*>(c.ptr("productOrder")); return it && it->count > 0 && it->count <= 1000; }    // again: whatever comes of it, the provisional order goes
static bool mayChange(Peer&, Call& c) { auto* it = static_cast<Item*>(c.ptr("productOrder")); return it && it->count > -1000 && it->count <= 1000; }
static bool mayCancel(Peer&, Call& c) { UObject* m = sub(SMarket); Order* o = m ? find(orders(m), c.get<i32>("orderNumber")) : nullptr; return o && o->status == O_Pending; }

static const GateDef g_gate[] = {
    {SMarket, "AddProductOrderToCart", Ask, nullptr, mayChange}, {SMarket, "RemoveProductFromCart", Ask}, {SMarket, "ConfirmCartOrder", Ask, confirmed}, {SMarket, "InstantBuy", Ask, bought, mayBuy},
    {SMarket, "CancelOrder", Ask, nullptr, mayCancel}, {SMarket, "AddToFavourites", Ask}, {SMarket, "RemoveFromFavourites", Ask},
    {SMarket, "OnDeliveryEnded", Never}, {SMarket, "MarkDeliveryHandled", Never}, {SMarket, "OnRestockEnded", Never}, {SMarket, "HandleRestock", Never}, {SMarket, "Restock", Never}, {SMarket, "RestockAll", Never}, {SMarket, "BulkRestock", Never},
};
static const MirrorDef g_mirrored[] = {{SMarket, "PurchasedProducts"}, {SMarket, "DeliveredOrders"}, {SMarket, "Favourites"}, {SMarket, "stock", takeStock}, {SMarket, "Orders", takeOrders}};
static void mInit() { gates(g_gate, int(std::size(g_gate))); mirrors(g_mirrored, int(std::size(g_mirrored))); }
const Part market = {mInit, nullptr, nullptr, nullptr, nullptr, nullptr};
}
