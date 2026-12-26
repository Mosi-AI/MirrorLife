// Portable paper and brush regression. Keep checks active in Release builds.
#include "QilanGouacheField.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

using namespace QWash;

namespace {
void check(bool passed, const char* message) {
    if (!passed) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

bool same(Colour a, Colour b) { return a.R == b.R && a.G == b.G && a.B == b.B; }

void blank(const Artist& paper, int generation) {
    const Fibre expected{};
    for (const auto& row : paper.Cells) for (const auto& f : row)
        check(same(f.Fixed, expected.Fixed) && same(f.Mobile, expected.Mobile) &&
              f.Water == expected.Water, "residue on a fresh sheet");
    for (const auto& row : paper.Damp) for (bool damp : row)
        check(!damp, "damp tile on a fresh sheet");
    const auto& dirty = paper.Pending;
    check(dirty.X0 == 0 && dirty.Y0 == 0 && dirty.X1 == W && dirty.Y1 == H, "incomplete sheet refresh");
    check(paper.Generation == generation && paper.Steps == 0 && paper.Strokes == 0 &&
          paper.Prev == -1 && !paper.Marked && paper.Distance == 0, "stroke state survived replacement");
}

void clean_tools(const Artist& a) {
    check(a.Tips[Round].Water == .49f && a.Tips[Flat].Water == .58f, "brush moisture");
    for (const auto& tip : a.Tips)
        check(tip.Load == 0 && tip.Swatch == -1 && same(tip.Tone, {}), "dirty brush");
    for (const auto& tray : a.Pool) check(tray.Load == 0 && tray.Water == 0, "dirty tray");
    check(a.Waterjar.Load == 0 && a.Waterjar.Water == 1, "dirty rinse water");
}
}

int main() {
    // The full sheet is larger than a typical stack. Pre-fill its storage so
    // zeroed operating-system pages cannot hide missing initialization.
    void* storage = std::malloc(sizeof(Artist));
    check(storage != nullptr, "could not allocate paper");
    std::memset(storage, 0xa5, sizeof(Artist));
    Artist& a = *::new (storage) Artist;
    blank(a, 1);
    clean_tools(a);
    a.Pending = {};
    check(a.Touch(Round, Cake, 2, 0, 0, 1, .08f), "round brush charge");
    check(a.Touch(Round, Well, 1, 0, 0, .8f, .09f), "mix paint");
    check(a.Touch(Flat, Cake, 9, 0, 0, 1, .1f), "flat brush charge");
    for (int pen = Round; pen <= Flat; ++pen)
        for (int i = 0; i < 6; ++i)
            check(a.Touch(pen, Sheet, 0, 21.f + 4.f*i, 18.f + 6.f*pen, .8f, .016f), "lost brush contact");
    check(a.Strokes == 2 && a.Pending.Any() && a.Marked, "missing brush strokes");
    for (int i = 0; i < 6; ++i) a.Advance(.1f);
    const auto& dab = a.Cells[int(18.f*H/Height)][int(21.f*W/Width)];
    check(a.Steps == 6 && dab.Fixed.Weight() > 0 && dab.Mobile.Weight() > 0, "pigment did not settle");
    check(a.Touch(Lead, Sheet, 0, 74, 97, .85f, .02f), "pencil contact");
    check(a.Touch(Round, Rinse, 0, 0, 0, 1, .1f) && a.Waterjar.Load > 0, "rinse");
    const float load = a.Tips[Flat].Load;
    a.ReplaceSheet();
    blank(a, 2);
    check(load > 0 && a.Tips[Flat].Load == load && a.Pool[1].Load > 0, "replacing the sheet emptied the palette");
    for (auto& row : a.Cells) for (auto& f : row) {
        f.Fixed = {.1f,.2f,.3f}; f.Mobile = {.4f,.5f,.6f}; f.Water = .7f;
    }
    for (auto& row : a.Damp) for (auto& tile : row) tile = true;
    a.Reset();
    blank(a, 3);
    clean_tools(a);
    a.~Artist();
    std::free(storage);
    std::printf("Gouache passed for %d fibres and %d tiles\n", W * H, NX * NY);
}
