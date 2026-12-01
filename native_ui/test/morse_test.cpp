// Text -> Morse -> steps: code table, timing (exact / compact), pitches, truncation, umlauts.   g++ -std=c++17 native_ui/test/morse_test.cpp -o /tmp/morse_test && /tmp/morse_test
#include "../NjoMorse.h"
#include <cstdio>
static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
using namespace njo::morse;
static std::string pattern (const Result& r)   // . dit  - dah (first step of it)  _ rest
{
    std::string s; for (auto& st : r.steps) s += st.gate ? (st.vel == 127 ? '-' : '.') : '_'; return s;
}
int main()
{
    CHECK (toMorse ("SOS") == "... --- ...");
    CHECK (toMorse ("sos  now") == "... --- ... / -. --- .--");
    CHECK (toMorse ("  Hi! ") == ".... .. -.-.--");
    CHECK (toMorse ("a?b#c") == ".- ..--.. -... -.-.");            // # has no code: skipped
    CHECK (toMorse ("\xC3\xA4\xC3\xB6\xC3\xBC\xC3\x9F") == ".-.- ---. ..-- ...--..");
    CHECK (toMorse ("1 2") == ".---- / ..---");
    // exact timing: E = dit; T = dah + 2 rests (+ the unit after the last signal)
    auto e = toSteps ("E");  CHECK (pattern (e) == "._" && e.steps[0].note == 0);
    auto t = toSteps ("T");  CHECK (pattern (t) == "-___");       // dah = 3 units, then 1 unit of gap
    // "ET": E (1) + gap (1) + letter gap (2) + T: letter gap 3 units in total
    CHECK (pattern (toSteps ("ET")) == "._" "__" "-___");
    // "I": dit gap dit gap; "A": dit gap dah gap
    CHECK (pattern (toSteps ("I")) == "._._");
    CHECK (pattern (toSteps ("A")) == "._-___");
    // word gap: 7 units between the words (the last unit of a letter + 2 + 4)
    CHECK (pattern (toSteps ("E E")) == "._" "______" "._");
    // compact: one step per signal, letter gap 1 rest, word gap 2 rests
    Options c; c.compact = true;
    CHECK (pattern (toSteps ("SOS", c)) == "..._---_...");
    CHECK (pattern (toSteps ("E T", c)) == ".__-");
    // pitches
    Options p; p.compact = true; p.dahPitch = 1; auto s1 = toSteps ("A", p); CHECK (s1.steps[0].note == 0 && s1.steps[1].note == 7 && s1.steps[1].vel == 127);
    p.dahPitch = 2; p.ditNote = 3; auto s2 = toSteps ("A", p); CHECK (s2.steps[0].note == 3 && s2.steps[1].note == 15);
    p.dahPitch = 3; auto s3 = toSteps ("A", p); CHECK (s3.steps[1].note == -2);
    p.dahPitch = 0; auto s4 = toSteps ("A", p); CHECK (s4.steps[1].note == 3);
    // 64 step limit
    auto big = toSteps ("THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG"); CHECK ((int) big.steps.size() == 64 && big.truncated);
    auto bigc = toSteps ("THE QUICK BROWN", c); CHECK ((int) bigc.steps.size() <= 64 && ! bigc.truncated);
    // empty / unknown text still gives a pattern of one rest
    auto z = toSteps ("###"); CHECK (z.steps.size() == 1 && ! z.steps[0].gate && z.morse.empty());
    // every step is inside the ranges of the melodic mode
    for (auto& st : big.steps) CHECK (st.note >= -24 && st.note <= 24 && st.vel >= 1 && st.vel <= 127 && st.length >= 10 && st.length <= 400);
    std::printf ("%s\n", fails ? "FAILED" : "ALL OK");
    return fails ? 1 : 0;
}
