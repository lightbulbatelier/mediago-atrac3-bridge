// native/aa3_psp_plug.cpp
// Win32 (x86) native DLL & OpenMG EA3 (.aa3/.oma) remuxer for Sony Media Go + psp_at3tool.exe
//
// Targets 32-bit x86 to match MediaGo.exe's process architecture.
// Implements:
//   1. Pure C++ RIFF/WAVE (.at3) parser -> unencrypted OpenMG EA3 (.aa3 / .oma) muxer
//      with UTF-8 ID3v2.3 metadata (TIT2, TPE1, TALB, TYER, TRCK, TCON, TENC) + JPEG APIC cover art.
//   2. Native CreateProcessW launcher for user-supplied psp_at3tool.exe (-e -br <kbps>).
//   3. Clean C ABI exports usable by aa3_mux_psp.exe, Media Go companion hosts,
//      or a local FileIO shim once matched against probe_mediago_fileio.ps1 output.
//
// NOTE: Sony never published SfFileIO.h / private vtable headers for Media Go 3.2's
// FileIO Plug-Ins interface. Run probe_mediago_fileio.ps1 on your PC first to inspect
// Media Go's installed .fio2007-config manifests and existing plugin exports before
// binding a FileIO wrapper.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>

struct TrackTagsA {
    const char* title;
    const char* artist;
    const char* album;
    const char* year;
    const char* track;
    const char* genre;
    const char* coverPath;
};

static uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_u16_le(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void push_u32_be(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back((uint8_t)((v >> 24) & 0xFF));
    out.push_back((uint8_t)((v >> 16) & 0xFF));
    out.push_back((uint8_t)((v >> 8) & 0xFF));
    out.push_back((uint8_t)(v & 0xFF));
}

static void push_synchsafe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back((uint8_t)((v >> 21) & 0x7F));
    out.push_back((uint8_t)((v >> 14) & 0x7F));
    out.push_back((uint8_t)((v >> 7) & 0x7F));
    out.push_back((uint8_t)(v & 0x7F));
}

static void push_id3_text(std::vector<uint8_t>& out, const char* id, const char* text) {
    if (!text || !text[0]) return;
    size_t len = std::strlen(text);
    out.insert(out.end(), id, id + 4);
    push_u32_be(out, (uint32_t)(len + 1));
    out.push_back(0x00);
    out.push_back(0x00);
    out.push_back(0x03); // UTF-8
    out.insert(out.end(), (const uint8_t*)text, (const uint8_t*)text + len);
}

static void push_id3_apic(std::vector<uint8_t>& out, const char* coverPath) {
    if (!coverPath || !coverPath[0]) return;
    std::ifstream ifs(coverPath, std::ios::binary);
    if (!ifs) return;
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (img.empty()) return;

    const char* mime = "image/jpeg";
    std::string p(coverPath);
    if (p.size() >= 4 && (p.substr(p.size() - 4) == ".png" || p.substr(p.size() - 4) == ".PNG")) {
        mime = "image/png";
    }

    std::vector<uint8_t> payload;
    payload.push_back(0x00); // ISO-8859-1 mime
    payload.insert(payload.end(), mime, mime + std::strlen(mime));
    payload.push_back(0x00);
    payload.push_back(0x03); // Front cover
    const char* desc = "Cover";
    payload.insert(payload.end(), desc, desc + std::strlen(desc));
    payload.push_back(0x00);
    payload.insert(payload.end(), img.begin(), img.end());

    const char* fid = "APIC";
    out.insert(out.end(), fid, fid + 4);
    push_u32_be(out, (uint32_t)payload.size());
    out.push_back(0x00);
    out.push_back(0x00);
    out.insert(out.end(), payload.begin(), payload.end());
}

struct AtracDescriptor {
    uint32_t frameBytes;
    uint32_t samplesPerFrame;
    uint8_t flags[4];
};

static AtracDescriptor lookup_codec(int isAt3Plus, int bitrateKbps) {
    if (isAt3Plus) {
        switch (bitrateKbps) {
            case 48:  return { 280, 2048, { 0x01, 0x00, 0x20, 0x23 } };
            case 64:  return { 372, 2048, { 0x01, 0x00, 0x20, 0x2E } };
            case 128: return { 744, 2048, { 0x01, 0x00, 0x20, 0x5D } };
            case 192: return { 1116, 2048, { 0x01, 0x00, 0x20, 0x8B } };
            case 256: return { 1488, 2048, { 0x01, 0x00, 0x20, 0xBA } };
            case 352: return { 2048, 2048, { 0x01, 0x00, 0x20, 0xFF } };
            default:  return { 744, 2048, { 0x01, 0x00, 0x20, 0x5D } };
        }
    }
    switch (bitrateKbps) {
        case 66:  return { 192, 1024, { 0x00, 0x00, 0x20, 0x18 } };
        case 105: return { 304, 1024, { 0x00, 0x00, 0x20, 0x26 } };
        default:  return { 384, 1024, { 0x00, 0x00, 0x20, 0x30 } };
    }
}

static bool extract_riff_data_chunk(const std::vector<uint8_t>& file, std::vector<uint8_t>& rawOut, int* outIsAt3Plus) {
    if (file.size() >= 12 && std::memcmp(file.data(), "RIFF", 4) == 0 && std::memcmp(file.data() + 8, "WAVE", 4) == 0) {
        size_t pos = 12;
        while (pos + 8 <= file.size()) {
            const uint8_t* id = file.data() + pos;
            uint32_t sz = read_u32_le(file.data() + pos + 4);
            if (pos + 8 + sz > file.size()) break;
            if (std::memcmp(id, "fmt ", 4) == 0 && sz >= 2 && outIsAt3Plus) {
                uint16_t tag = read_u16_le(file.data() + pos + 8);
                *outIsAt3Plus = (tag == 0xFFFE) ? 1 : 0;
            }
            if (std::memcmp(id, "data", 4) == 0) {
                rawOut.assign(file.begin() + pos + 8, file.begin() + pos + 8 + sz);
                return true;
            }
            pos += 8 + sz + (sz & 1);
        }
        return false;
    }
    rawOut = file;
    return !rawOut.empty();
}

extern "C" {

__declspec(dllexport) int __cdecl MediaGoAA3_GetApiVersion(void) {
    return 100;
}

__declspec(dllexport) int __cdecl MediaGoAA3_RemuxAt3ToAa3W(
    const wchar_t* inputAt3Path,
    const wchar_t* outputAa3Path,
    int isAt3Plus,
    int bitrateKbps,
    const TrackTagsA* tags
) {
    if (!inputAt3Path || !outputAa3Path) return -1;

    FILE* fp = nullptr;
    if (_wfopen_s(&fp, inputAt3Path, L"rb") != 0 || !fp) return -2;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0) { fclose(fp); return -3; }

    std::vector<uint8_t> buf((size_t)sz);
    fread(buf.data(), 1, (size_t)sz, fp);
    fclose(fp);

    int detectedAt3Plus = isAt3Plus;
    std::vector<uint8_t> rawFrames;
    if (!extract_riff_data_chunk(buf, rawFrames, &detectedAt3Plus)) return -4;

    AtracDescriptor desc = lookup_codec(detectedAt3Plus, bitrateKbps);
    std::vector<uint8_t> id3Body;
    if (tags) {
        push_id3_text(id3Body, "TIT2", tags->title);
        push_id3_text(id3Body, "TPE1", tags->artist);
        push_id3_text(id3Body, "TALB", tags->album);
        push_id3_text(id3Body, "TYER", tags->year);
        push_id3_text(id3Body, "TRCK", tags->track);
        push_id3_text(id3Body, "TCON", tags->genre);
        push_id3_text(id3Body, "TENC", "ATRAC Bridge Native (.aa3)");
        push_id3_apic(id3Body, tags->coverPath);
    }

    size_t pad = (16 - ((id3Body.size() + 10) % 16)) % 16;
    id3Body.insert(id3Body.end(), pad, 0x00);

    std::vector<uint8_t> out;
    out.push_back('e'); out.push_back('a'); out.push_back('3');
    out.push_back(0x03); out.push_back(0x00); out.push_back(0x00);
    push_synchsafe32(out, (uint32_t)id3Body.size());
    out.insert(out.end(), id3Body.begin(), id3Body.end());

    // Fixed 96-byte EA3 audio descriptor
    uint8_t ea3[96] = {};
    ea3[0] = 'E'; ea3[1] = 'A'; ea3[2] = '3';
    ea3[3] = 0x01; ea3[4] = 0x00; ea3[5] = 0x60;
    ea3[6] = 0xFF; ea3[7] = 0xFF; // Unencrypted (PSP XMB Music compatible)
    std::memcpy(ea3 + 32, desc.flags, 4);

    uint32_t frameCount = (desc.frameBytes > 0) ? (uint32_t)(rawFrames.size() / desc.frameBytes) : 0;
    if (frameCount == 0) frameCount = 1;
    uint32_t durMs = (uint32_t)(((double)frameCount * (double)desc.samplesPerFrame / 44100.0) * 1000.0);

    ea3[36] = (uint8_t)((durMs >> 24) & 0xFF);
    ea3[37] = (uint8_t)((durMs >> 16) & 0xFF);
    ea3[38] = (uint8_t)((durMs >> 8) & 0xFF);
    ea3[39] = (uint8_t)(durMs & 0xFF);
    ea3[40] = (uint8_t)((frameCount >> 24) & 0xFF);
    ea3[41] = (uint8_t)((frameCount >> 16) & 0xFF);
    ea3[42] = (uint8_t)((frameCount >> 8) & 0xFF);
    ea3[43] = (uint8_t)(frameCount & 0xFF);

    out.insert(out.end(), ea3, ea3 + 96);
    out.insert(out.end(), rawFrames.begin(), rawFrames.end());

    FILE* ofp = nullptr;
    if (_wfopen_s(&ofp, outputAa3Path, L"wb") != 0 || !ofp) return -5;
    fwrite(out.data(), 1, out.size(), ofp);
    fclose(ofp);
    return 0;
}

__declspec(dllexport) int __cdecl MediaGoAA3_EncodeWavToAa3W(
    const wchar_t* pspAt3ToolExe,
    const wchar_t* inputWavPath,
    const wchar_t* outputAa3Path,
    int isAt3Plus,
    int bitrateKbps,
    const TrackTagsA* tags
) {
    if (!pspAt3ToolExe || !inputWavPath || !outputAa3Path) return -1;

    wchar_t tempDir[MAX_PATH] = {};
    wchar_t tempAt3[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempDir);
    GetTempFileNameW(tempDir, L"aa3", 0, tempAt3);
    DeleteFileW(tempAt3);
    std::wstring at3Path = std::wstring(tempAt3) + L".at3";

    std::wstring cmd = L"\"" + std::wstring(pspAt3ToolExe) + L"\" -e -br " +
                       std::to_wstring(bitrateKbps) + L" \"" +
                       std::wstring(inputWavPath) + L"\" \"" + at3Path + L"\"";

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};

    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');

    if (!CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return -10;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (exitCode != 0) {
        DeleteFileW(at3Path.c_str());
        return -11;
    }

    int rc = MediaGoAA3_RemuxAt3ToAa3W(at3Path.c_str(), outputAa3Path, isAt3Plus, bitrateKbps, tags);
    DeleteFileW(at3Path.c_str());
    return rc;
}

} // extern "C"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    (void)hModule; (void)ul_reason_for_call; (void)lpReserved;
    return TRUE;
}
