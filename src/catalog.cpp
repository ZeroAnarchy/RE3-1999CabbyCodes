#include "catalog.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <utility>

#include "game.h"
#include "itemtext.h"
#include "log.h"

namespace re3cc::catalog {

namespace {

constexpr int kIds = 256;  // a slot keeps an item as one byte

struct Entry {
  char name[48];
  uint8_t kind;
  uint8_t max;
  uint8_t bank;
  bool listed;
  bool from_mod;
};

struct Catalog {
  Entry e[kIds];
  int order[kIds];
  int n;
  int mods;
};

using itemtext::placeholder;
using itemtext::same_item;

void build(Catalog* c, bool live) {
  std::memset(c, 0, sizeof(*c));
  const bool table = live && game::item_rules_known();
  const int last = table ? game::item_table_last() : 0;
  for (int id = 0; id < kIds; ++id) {
    Entry& x = c->e[id];
    const items::Def* d = items::find(id);
    const bool rec = table && id >= 1 && id <= last;  // the game has a record for it
    const int kind = rec ? game::item_kind(id) : d ? d->kind : items::kNone;
    const int max = rec ? game::item_max(id) : d ? d->maximum : 0;
    x.kind = static_cast<uint8_t>(kind);
    x.max = static_cast<uint8_t>(max);
    x.bank = static_cast<uint8_t>(items::bank_of(kind, id));

    char game_name[sizeof(x.name)];
    const bool named = rec && game::item_name_live(id, game_name, sizeof(game_name));
    const bool ours = d && items::listable(id);
    const char* use = nullptr;
    if (ours && (!named || same_item(d->name, game_name))) {
      use = d->name;
      x.listed = true;
    } else if (named && !placeholder(game_name)) {
      use = game_name;  // renamed, or new: another mod's
      x.listed = x.from_mod = true;
    } else if (ours) {
      use = d->name;
      x.listed = true;
    } else if (rec && id > items::kLastId && !named) {
      x.listed = x.from_mod = true;  // a record past the game's own, with no name the lookup's tables give
    } else {
      use = named ? game_name : d ? d->name : nullptr;
    }
    if (use)
      std::snprintf(x.name, sizeof(x.name), "%s", use);
    else
      std::snprintf(x.name, sizeof(x.name), "item 0x%02X", id);
    if (x.listed) {
      c->order[c->n++] = id;
      if (x.from_mod) ++c->mods;
    }
  }
  const auto before = [c](int a, int b) {
    const Entry &x = c->e[a], &y = c->e[b];
    if (x.bank != y.bank) return x.bank < y.bank;
    const int k = items::compare_names(x.name, y.name);
    return k ? k < 0 : a < b;
  };
  for (int i = 1; i < c->n; ++i)
    for (int j = i; j > 0 && before(c->order[j], c->order[j - 1]); --j) std::swap(c->order[j], c->order[j - 1]);
}

std::atomic<const Catalog*> g_cur{nullptr};

// Until the game's tables have been read: items.h alone.
const Catalog& fallback() {
  static const Catalog* c = [] {
    auto* f = new Catalog;
    build(f, false);
    return f;
  }();
  return *c;
}

const Catalog& cur() {
  const Catalog* c = g_cur.load(std::memory_order_acquire);
  return c ? *c : fallback();
}

const Entry* entry(int id) { return id >= 0 && id < kIds ? &cur().e[id] : nullptr; }

}  // namespace

const char* name(int id) {
  const Entry* e = entry(id);
  return e ? e->name : "(unknown item)";
}
int bank(int id) {
  const Entry* e = entry(id);
  return e ? static_cast<int>(e->bank) : static_cast<int>(items::kBankOther);
}
bool counts(int id) {
  const Entry* e = entry(id);
  return e && e->max > 1;
}
items::Quantity quantity(int id, int count) {
  items::Quantity q;
  if (counts(id)) std::snprintf(q.text, sizeof(q.text), " x%d", count);
  else q.text[0] = '\0';
  return q;
}
bool listed(int id) {
  const Entry* e = entry(id);
  return e && e->listed;
}
bool from_mod(int id) {
  const Entry* e = entry(id);
  return e && e->from_mod;
}
bool listed_before(int a, int b) {
  const Entry* x = entry(a);
  const Entry* y = entry(b);
  if (!x || !y) return x ? true : y ? false : a < b;
  if (x->bank != y->bank) return x->bank < y->bank;
  const int k = items::compare_names(x->name, y->name);
  return k ? k < 0 : a < b;
}
const int* order(int* n) {
  const Catalog& c = cur();
  *n = c.n;
  return c.order;
}

void tick() {
  static DWORD last = 0;
  static bool first = true;
  const DWORD now = GetTickCount();
  if (!first && now - last < 1000) return;
  last = now;
  game::refresh_item_tables();

  static Catalog next;
  build(&next, true);
  const Catalog& was = cur();
  if (!first && std::memcmp(next.e, was.e, sizeof(next.e)) == 0) return;

  // A change: published whole, and the old one kept, since a reader on another
  // thread may still be looking at it. A list that keeps changing (a mod that
  // rewrites its names all the time) stops being followed after a while.
  static int published = 0;
  if (published >= 64) {
    if (published++ == 64) logf("items: the game's item list keeps changing - no longer followed");
    return;
  }
  ++published;
  for (int id = 0; id < kIds; ++id) {
    const Entry& x = next.e[id];
    if (x.from_mod && (first || std::memcmp(&x, &was.e[id], sizeof(x)) != 0))
      logf("items: 0x%02X \"%s\" (kind %d, a slot holds %d) - from the game's own tables, not this mod's list", id,
           x.name, x.kind, x.max);
  }
  if (first || next.mods != was.mods || next.n != was.n)
    logf("items: %d offered, %d of them from another mod", next.n, next.mods);
  first = false;
  g_cur.store(new Catalog(next), std::memory_order_release);
}

}  // namespace re3cc::catalog
