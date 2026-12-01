// Text -> Morse code -> arpeggiator steps (Melodic mode, up to 64 steps).  No JUCE here, so it can be tested with a plain compiler (native_ui/test/morse_test.cpp).
// Morse timing: dit = 1 unit, dah = 3, gap inside a letter = 1, between letters = 3, between words = 7.
//   Exact   : one step per unit. A dah is one step with a long gate (290 %) followed by two rests, so the rhythm is the real Morse rhythm.
//   Compact : one step per signal (dit = short note, dah = long note), a rest for a letter gap, two for a word gap - about three times more text in 64 steps.
// The Dah note can sit on another pitch than the Dit (same note / fifth / octave / fourth below), so the code can be heard as a melody.
#pragma once
#include <cctype>
#include <string>
#include <vector>

namespace njo::morse
{
    struct Step { bool gate = false; int note = 0, vel = 100, length = 80; };
    struct Options { bool compact = false; int dahPitch = 1; /* 0 same, 1 +7, 2 +12, 3 -5 */ int ditNote = 0; };
    struct Result { std::string morse; std::vector<Step> steps; int letters = 0, used = 0; bool truncated = false; };

    inline const char* code (unsigned char c)
    {
        switch (std::toupper (c))
        {
            case 'A': return ".-";    case 'B': return "-..."; case 'C': return "-.-.";  case 'D': return "-..";   case 'E': return ".";     case 'F': return "..-.";
            case 'G': return "--.";   case 'H': return "...."; case 'I': return "..";    case 'J': return ".---";  case 'K': return "-.-";   case 'L': return ".-..";
            case 'M': return "--";    case 'N': return "-.";   case 'O': return "---";   case 'P': return ".--.";  case 'Q': return "--.-";  case 'R': return ".-.";
            case 'S': return "...";   case 'T': return "-";    case 'U': return "..-";   case 'V': return "...-";  case 'W': return ".--";   case 'X': return "-..-";
            case 'Y': return "-.--";  case 'Z': return "--..";
            case '0': return "-----"; case '1': return ".----"; case '2': return "..---"; case '3': return "...--"; case '4': return "....-";
            case '5': return "....."; case '6': return "-...."; case '7': return "--..."; case '8': return "---.."; case '9': return "----.";
            case '.': return ".-.-.-"; case ',': return "--..--"; case '?': return "..--.."; case '!': return "-.-.--"; case '/': return "-..-.";
            case '-': return "-....-"; case '=': return "-...-";  case '(': return "-.--.";  case ')': return "-.--.-"; case '&': return ".-...";
            case ':': return "---..."; case ';': return "-.-.-."; case '"': return ".-..-."; case '\'': return ".----."; case '@': return ".--.-.";
            case '+': return ".-.-.";  case '_': return "..--.-";
            default: return nullptr;
        }
    }

    // UTF-8 umlauts of the German alphabet (the usual extensions): ä .-.-  ö ---.  ü ..--  ß ...--..
    inline const char* codeUtf8 (const std::string& s, size_t& i)
    {
        auto c = (unsigned char) s[i];
        if (c == 0xC3 && i + 1 < s.size())
        {
            auto d = (unsigned char) s[i + 1];
            const char* r = (d == 0xA4 || d == 0x84) ? ".-.-" : (d == 0xB6 || d == 0x96) ? "---." : (d == 0xBC || d == 0x9C) ? "..--" : d == 0x9F ? "...--.." : nullptr;
            if (r) { i += 2; return r; }
        }
        ++i; return code (c);
    }

    // the Morse text of a string: letters separated by one space, words by " / "; characters without a code are skipped
    inline std::string toMorse (const std::string& text, int* letters = nullptr)
    {
        std::string out; int n = 0; bool word = false, pendingWord = false;
        for (size_t i = 0; i < text.size();)
        {
            if (std::isspace ((unsigned char) text[i])) { ++i; if (word) pendingWord = true; continue; }
            const char* c = codeUtf8 (text, i);
            if (! c) continue;
            if (! out.empty()) out += pendingWord ? " / " : " ";
            out += c; ++n; word = true; pendingWord = false;
        }
        if (letters) *letters = n;
        return out;
    }

    inline Result toSteps (const std::string& text, const Options& o = {}, int maxSteps = 64)
    {
        Result r; r.morse = toMorse (text, &r.letters);
        const int dahNote = o.ditNote + (o.dahPitch == 1 ? 7 : o.dahPitch == 2 ? 12 : o.dahPitch == 3 ? -5 : 0);
        bool full = false;
        auto push = [&] (bool gate, int note, int vel, int length)
        {
            if ((int) r.steps.size() >= maxSteps) { full = true; return; }
            Step s; s.gate = gate; s.note = gate ? note : 0; s.vel = vel; s.length = length; r.steps.push_back (s);
        };
        auto rest = [&] (int n) { for (int k = 0; k < n; ++k) push (false, 0, 100, 80); };
        auto dit = [&] { push (true, o.ditNote, 90, o.compact ? 55 : 80); };
        auto dah = [&] { push (true, dahNote, 127, o.compact ? 95 : 290); if (! o.compact) rest (2); };   // exact: the long gate covers the next two units
        // walk the morse text: ".-" signals, ' ' letter gap, '/' word gap
        for (size_t i = 0; i < r.morse.size() && ! full; ++i)
        {
            const char c = r.morse[i];
            if (c == '.' || c == '-')
            {
                if (c == '.') dit(); else dah();
                if (! o.compact) rest (1);                                                // the gap after every signal (1 unit); the letter gap adds 2, the word gap 2 + 4
            }
            else if (c == ' ') { if (i > 0 && r.morse[i - 1] != '/') { if (o.compact) rest (1); else rest (2); } }   // letter gap: 3 units in total (1 + 2)
            else if (c == '/') { if (o.compact) rest (1); else rest (4); }               // word gap: 7 units in total (3 + 4); compact: 2 steps in total
        }
        r.truncated = full;
        r.used = (int) r.steps.size();
        if (r.steps.empty()) { r.steps.push_back (Step{}); r.used = 1; }
        return r;
    }
}
