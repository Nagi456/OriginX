#pragma once
// The menu page shown when the menu was last closed (2026-12-22 author request: opening it again goes back there,
// not to the module list). The HUD editor and Replays have their own ways in and are not remembered.
namespace MenuPlace {
template <class Category, class Detail = Category>
struct Last {
    Category category;
    Detail detail;
    void Note(bool open, bool editingHud, bool replays, Category nowCategory, Detail nowDetail) {
        if (!open || editingHud || replays) return;
        category = nowCategory;
        detail = nowDetail;
    }
};
}   // namespace MenuPlace
