#include "unc_rank_award.h"
#include <cassert>

int main()
{
    using namespace UNCRankAward;
    Cursor cursor;
    const Stamp donor = {{13, 1}, {21, 6}, 1};
    const Stamp donorNext = {donor.match, donor.authority, 2};
    const Stamp successor = {donor.match, {21, 7}, 1};
    const Stamp laterMatch = {{14, 1}, donor.authority, 1};

    assert(cursor.Accepts(donor));
    assert(cursor.Accepts(donor)); // The DDL write has not committed yet.
    cursor.Commit(donor);
    assert(!cursor.Accepts(donor));
    assert(cursor.Accepts(donorNext));
    cursor.Commit(donorNext);
    assert(!cursor.Accepts(donor));
    assert(!cursor.Accepts(donorNext));
    assert(cursor.Accepts(successor));
    cursor.Commit(successor);
    assert(!cursor.Accepts(successor));
    assert(!cursor.Accepts(donorNext));
    assert(cursor.Accepts(laterMatch));
    assert(!cursor.Accepts({{}, donor.authority, 1}));
    assert(!cursor.Accepts({donor.match, {}, 1}));
    assert(!cursor.Accepts({donor.match, donor.authority, 0}));

    unsigned parsed = 0;
    assert(ParseWord("4294967295", parsed) && parsed == ~0u);
    assert(!ParseWord("4294967296", parsed));
    assert(!ParseWord("-1", parsed));
    assert(!ParseWord(" 1", parsed));
    assert(!ParseWord("1x", parsed));
    assert(!ParseWord("", parsed));
}
