#include <catch2/catch_test_macros.hpp>

#include <dsp/LoganEngine.h>

#include <vector>

TEST_CASE ("engine renders silence without notes at all sample rates")
{
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        logan::LoganEngine engine;
        engine.prepare (sr, 512);
        std::vector<float> l (512, 1.0f), r (512, 1.0f);
        engine.process (l.data(), r.data(), 512);
        for (size_t i = 0; i < l.size(); ++i)
        {
            REQUIRE (l[i] == 0.0f);
            REQUIRE (r[i] == 0.0f);
        }
    }
}

TEST_CASE ("keyboard maps MIDI notes to 49 keys and ignores notes outside")
{
    logan::LoganEngine engine;
    engine.prepare (48000.0, 256);

    engine.noteOn (logan::kDefaultLowestNote);
    engine.noteOn (logan::kDefaultLowestNote + logan::kNumKeys - 1);
    engine.noteOn (logan::kDefaultLowestNote - 1);               // below the keyboard
    engine.noteOn (logan::kDefaultLowestNote + logan::kNumKeys); // above the keyboard

    REQUIRE (engine.isKeyDown (0));
    REQUIRE (engine.isKeyDown (logan::kNumKeys - 1));
    int down = 0;
    for (int k = 0; k < logan::kNumKeys; ++k)
        down += engine.isKeyDown (k) ? 1 : 0;
    REQUIRE (down == 2);

    engine.noteOff (logan::kDefaultLowestNote);
    REQUIRE_FALSE (engine.isKeyDown (0));
    engine.allNotesOff();
    REQUIRE_FALSE (engine.isKeyDown (logan::kNumKeys - 1));
}

TEST_CASE ("split key decides bass or treble section")
{
    logan::LoganEngine engine;
    logan::EngineParams p;
    p.splitKey = 12;
    engine.setParams (p);
    REQUIRE (engine.isBassKey (11));
    REQUIRE_FALSE (engine.isBassKey (12));

    p.splitKey = 0; // split moved fully left: no bass keys
    engine.setParams (p);
    REQUIRE_FALSE (engine.isBassKey (0));
}
