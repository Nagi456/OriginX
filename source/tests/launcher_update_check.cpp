// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/launcher_update_check.cpp -o /tmp/uc && /tmp/uc
#include "launcher/UpdateCheck.h"
#include <cassert>

using MyClientLauncher::UpdateCheck;
using View = UpdateCheck::View;

int main()
{
    // Nothing asked yet: no bar.
    UpdateCheck check;
    assert(!check.Running(0) && check.Show(0, false) == View::None);

    // Author, 2026-12-22: the bar went empty between the first answer (the list) and the last one (the account's test
    // list), and the update then popped up. It says "checking" until every answer is in.
    check.Begin(1000);
    check.Start(UpdateCheck::List);
    check.Start(UpdateCheck::Account);
    check.Start(UpdateCheck::Launcher);
    assert(check.Running(1000) && check.Show(1000, false) == View::Checking);
    check.Done(UpdateCheck::List, true, 1300);
    check.Done(UpdateCheck::Launcher, true, 1400);
    assert(check.Running(2500) && check.Show(2500, false) == View::Checking);
    check.Done(UpdateCheck::Account, true, 2600);
    // Up to date: said for a moment, then the bar goes.
    assert(!check.Running(2600) && check.Show(2600, false) == View::UpToDate);
    assert(check.Show(2600 + UpdateCheck::UpToDateMs - 1, false) == View::UpToDate);
    assert(check.Show(2600 + UpdateCheck::UpToDateMs, false) == View::None);

    // An update found: the offer takes the bar, also while the other answers are still out.
    check.Begin(10000);
    check.Start(UpdateCheck::List);
    check.Start(UpdateCheck::Account);
    check.Done(UpdateCheck::List, true, 10100);
    assert(check.Show(10100, true) == View::None && check.Running(10100));
    check.Done(UpdateCheck::Account, true, 10200);
    assert(check.Show(10200, true) == View::None);

    // One answer failed: said once all are in, and it stays until the next check.
    check.Begin(20000);
    check.Start(UpdateCheck::List);
    check.Start(UpdateCheck::Account);
    check.Done(UpdateCheck::List, false, 20100);
    assert(check.Show(20100, false) == View::Checking);
    check.Done(UpdateCheck::Account, true, 20200);
    assert(check.Show(99000, false) == View::Failed);
    check.Begin(100000);
    check.Start(UpdateCheck::List);
    assert(check.Show(100000, false) == View::Checking);
    check.Done(UpdateCheck::List, true, 100100);
    assert(check.Show(100100, false) == View::UpToDate);

    // A server that does not answer does not hold Launch: after LimitMs it counts as failed; a late answer still counts.
    check.Begin(200000);
    check.Start(UpdateCheck::Account);
    assert(check.Running(200000 + UpdateCheck::LimitMs - 1));
    assert(!check.Running(200000 + UpdateCheck::LimitMs) && check.Show(200000 + UpdateCheck::LimitMs, false) == View::Failed);
    check.Done(UpdateCheck::Account, true, 200000 + UpdateCheck::LimitMs + 500);
    assert(check.Show(200000 + UpdateCheck::LimitMs + 500, false) == View::UpToDate);

    // An answer nobody asked for here (Launch fetches the list by itself, a login) changes nothing.
    check.Done(UpdateCheck::List, false, 300000);
    assert(check.Show(300000, false) == View::None);
    // The launcher was found but its download failed later.
    check.Fail(UpdateCheck::Launcher);
    assert(check.Show(300000, false) == View::Failed && !check.Running(300000));
    return 0;
}
