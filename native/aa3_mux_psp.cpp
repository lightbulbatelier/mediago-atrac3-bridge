// native/aa3_mux_psp.cpp
// Standalone native Windows CLI tool (zero Python needed).
// Invokes psp_at3tool.exe (-e -br <kbps>) when given a WAV, or remuxes an existing
// RIFF/WAVE .at3 file directly into an unencrypted PSP-ready OpenMG EA3 (.aa3 / .oma).

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

struct TrackTagsA {
    const char* title;
    const char* artist;
    const char* album;
    const char* year;
    const char* track;
    const char* genre;
    const char* coverPath;
};

extern "C" {
    int __cdecl MediaGoAA3_RemuxAt3ToAa3W(const wchar_t*, const wchar_t*, int, int, const TrackTagsA*);
    int __cdecl MediaGoAA3_EncodeWavToAa3W(const wchar_t*, const wchar_t*, const wchar_t*, int, int, const TrackTagsA*);
}

static std::wstring to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

int main(int argc, char** argv) {
    std::string input, output, container = "aa3", codec = "atrac3plus", at3tool;
    std::string title, artist, album, year, track = "01", genre, cover;
    int bitrate = 128;

    for (int i = 1; i + 1 < argc; i++) {
        std::string k = argv[i];
        std::string v = argv[i + 1];
        if (k == "--input") { input = v; i++; }
        else if (k == "--output") { output = v; i++; }
        else if (k == "--container") { container = v; i++; }
        else if (k == "--codec") { codec = v; i++; }
        else if (k == "--bitrate") { bitrate = std::atoi(v.c_str()); i++; }
        else if (k == "--at3tool") { at3tool = v; i++; }
        else if (k == "--title") { title = v; i++; }
        else if (k == "--artist") { artist = v; i++; }
        else if (k == "--album") { album = v; i++; }
        else if (k == "--year") { year = v; i++; }
        else if (k == "--track") { track = v; i++; }
        else if (k == "--genre") { genre = v; i++; }
        else if (k == "--cover") { cover = v; i++; }
    }

    if (input.empty() || output.empty()) {
        std::printf("Usage: aa3_mux_psp.exe --input <in.at3|in.wav> --output <out.aa3> [--at3tool psp_at3tool.exe] [--codec atrac3plus|atrac3] [--bitrate 128] [--title ...] [--artist ...]\n");
        return 1;
    }

    int isAt3Plus = (codec == "atrac3plus") ? 1 : 0;
    TrackTagsA tags{
        title.c_str(), artist.c_str(), album.c_str(),
        year.c_str(), track.c_str(), genre.c_str(), cover.c_str()
    };

    int rc = 0;
    if (!at3tool.empty()) {
        rc = MediaGoAA3_EncodeWavToAa3W(
            to_wide(at3tool).c_str(),
            to_wide(input).c_str(),
            to_wide(output).c_str(),
            isAt3Plus, bitrate, &tags
        );
    } else {
        rc = MediaGoAA3_RemuxAt3ToAa3W(
            to_wide(input).c_str(),
            to_wide(output).c_str(),
            isAt3Plus, bitrate, &tags
        );
    }

    if (rc == 0) {
        std::printf("[OK] Wrote PSP-compatible .%s -> %s\n", container.c_str(), output.c_str());
    } else {
        std::fprintf(stderr, "[ERROR] Native AA3 mux/encode failed (code %d)\n", rc);
    }
    return rc;
}
