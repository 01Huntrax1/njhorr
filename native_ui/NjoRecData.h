// the factory recorded samples (native_ui/recdata/, tools/samples/build_recdata.py): CC0 one shots as 16 bit mono WAV files
#pragma once
namespace njo::recdata
{
    struct Rec { const char* folder; const char* name; const unsigned char* data; unsigned size; };
    extern const Rec kRecs[];
    extern const int kRecCount;
}
