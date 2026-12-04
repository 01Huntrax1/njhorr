// the factory SoundFonts (native_ui/sfdata/, tools/soundfonts/build_sfdata.py): presets of GeneralUser GS as small .sf2 files
#pragma once
namespace njo::sfdata
{
    struct Font { const char* folder; const char* name; const unsigned char* data; unsigned size; };
    extern const Font kFonts[];
    extern const int kFontCount;
}
