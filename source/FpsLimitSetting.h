#pragma once
#include <algorithm>
#include <istream>
#include <ostream>

// FPS limit (Optimization): off at first. It was on at the screen's rate for everybody since r57 (against stutter), from before
// Optimization could go above that rate; who started with fresh settings stayed at 144 FPS (author 2027-01-02).
struct FpsLimitSetting {
    bool on = false;
    int code = 6;   // 1..6 = 60/120/144/165/240/the screen's rate

    // The line of the settings file and of a preset. The third value says that it is from after that change: an older line that
    // is on at the screen's rate was nobody's choice.
    void Write(std::wostream& out) const { out << on << L' ' << code << L" 1"; }
    void Read(std::wistream& in)
    {
        bool limit = false, chosen = false;
        int value = 6;
        if (!(in >> limit >> value)) return;
        if (!(in >> chosen)) chosen = false;
        on = limit && (chosen || value != 6);
        code = std::clamp(value, 1, 6);
    }
};
