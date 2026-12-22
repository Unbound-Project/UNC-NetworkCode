    // NOT RETAIL (diagnostic, 2026-12-02): the Barracks is open, so every frontend zone (common_mp
    // included) is in the DB. Answers whether "emblemset" exists at all and publishes it if it does.
    if (message != (const char *)0 && strcmp((uchar *)message, (uchar *)"BARRACKS: open -> opened") == 0) {
        EmblemSet_DiagLookup();
    }
